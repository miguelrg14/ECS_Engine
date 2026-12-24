// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "core/Engine_Commands.hpp"

#include "components.hpp"
#include "core/Application.hpp"
#include "core/Log.hpp"
#include "core/Platform.hpp"
#include "core/Profiler.hpp"
#include "core/Project.hpp"
#include "editor/Asset_List.hpp"

#include <algorithm>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace engine
{

    namespace
    {

        using Arguments = Console::Arguments;

        /// By name, or by index: "#12".
        Entity find_entity (Application & application, const std::string & text)
        {
            Entity found = null_entity;

            if (text.starts_with ("#"))
            {
                unsigned index = 0;
                std::from_chars (text.data () + 1, text.data () + text.size (), index);

                application.get_registry ().each ([&] (Entity entity) { if (entity::index_of (entity) == index) found = entity; });
            }
            else found = application.get_scene ().find (text);

            if (found == null_entity) throw std::runtime_error ("there is no entity '" + text + "'");

            return found;
        }

        std::vector< std::string > entity_names (Application & application)
        {
            std::vector< std::string > names;

            application.get_registry ().view< Name >().each ([&] (Entity entity, const Name & name)
            {
                if (!application.get_registry ().has< Scene_Folder >(entity)) names.push_back (name.value);
            });

            std::ranges::sort (names);
            names.erase (std::unique (names.begin (), names.end ()), names.end ());
            return names;
        }

        std::vector< std::string > asset_paths (Application & application, std::initializer_list< Asset_Type > types)
        {
            std::vector< std::string > paths;

            for (const Asset & asset : list_assets (application.get_resources ().get_root ()))
            {
                if (std::ranges::find (types, asset.type) != types.end ()) paths.push_back (asset.path);
            }

            return paths;
        }

        /// The words from `first` on, together again.
        std::string rest_of (const Arguments & arguments, std::size_t first)
        {
            std::string text = arguments.at (first);
            for (std::size_t i = first + 1; i < arguments.size (); ++i) text += ' ' + arguments[i];
            return text;
        }

        void add_scene_commands (Application & application, Console & console)
        {
            const auto names  = [&application] { return entity_names (application); };
            const auto scenes = [&application] { return asset_paths  (application, { Asset_Type::scene }); };

            console.add ({ "list", "[text]", "Lists the entities whose name has that text", [&application] (const Arguments & arguments)
            {
                std::size_t count = 0;

                application.get_registry ().each ([&] (Entity entity)
                {
                    if (application.get_registry ().has< Scene_Folder >(entity)) return;

                    const Name      * name = application.get_registry ().try_get< Name >(entity);
                    const std::string text = name ? name->value : "";

                    if (!arguments.empty () && text.find (arguments[0]) == std::string::npos) return;

                    if (++count <= 100) log_info ("#%-5u %s", entity::index_of (entity), text.c_str ());
                });

                log_info ("%zu entities%s", count, count > 100 ? ", the first 100 shown" : "");
            }, {} });

            console.add ({ "get", "<entity> [Component[.field]]", "Shows the components of an entity, or one of its values", [&application] (const Arguments & arguments)
            {
                const Entity entity = find_entity (application, arguments.at (0));

                if (arguments.size () > 1) { log_info ("%s", application.get_scene ().get_property (entity, arguments[1]).c_str ()); return; }

                for (const auto & type : application.get_types ().components ())
                {
                    if (type.has (application.get_registry (), entity)) log_info ("%-20s %s", type.name.c_str (), application.get_scene ().get_property (entity, type.name).c_str ());
                }
            }, names });

            console.add ({ "set", "<entity> <Component.field> <value>", "Changes a value of an entity", [&application] (const Arguments & arguments)
            {
                application.get_scene ().set_property (find_entity (application, arguments.at (0)), arguments.at (1), rest_of (arguments, 2));
            }, names });

            console.add ({ "select", "<entity>", "Shows an entity in the inspector", [&application] (const Arguments & arguments)
            {
                application.get_debug_ui ().set_selected (find_entity (application, arguments.at (0)));
            }, names });

            console.add ({ "destroy", "<entity>", "Destroys an entity and its children", [&application] (const Arguments & arguments)
            {
                destroy_branch (application.get_registry (), find_entity (application, arguments.at (0)));
            }, names });

            console.add ({ "spawn", "<prefab or model> [x y z]", "Adds a prefab or a model, in front of the camera if no place is given", [&application] (const Arguments & arguments)
            {
                const Asset asset { arguments.at (0), asset_type_of (arguments[0]) };

                Editor & editor = application.get_editor ();

                if (arguments.size () > 1) editor.place (asset, { Console::to_float (arguments[1]), Console::to_float (arguments.at (2)), Console::to_float (arguments.at (3)) });
                else                       editor.place (asset);
            },
            [&application] { return asset_paths (application, { Asset_Type::prefab, Asset_Type::model }); } });

            console.add ({ "scene.load", "<path> [force]", "Opens a scene. With force, also if there are changes to save", [&application] (const Arguments & arguments)
            {
                const std::string & path = arguments.at (0);

                if (application.get_editor ().has_unsaved_changes () && (arguments.size () < 2 || arguments[1] != "force"))
                {
                    throw std::runtime_error ("there are changes that are not saved. Add force to lose them");
                }

                application.get_editor ().open (path);
            }, scenes });

            console.add ({ "scene.save", "", "Saves the scene and the materials", [&application] (const Arguments & ) { application.get_editor ().save (); }, {} });
        }

        void add_program_commands (Application & application, Console & console)
        {
            const auto on_off = [] { return std::vector< std::string >{ "on", "off" }; };

            console.add ({ "clear", "",       "Empties the console",                 [&application] (const Arguments & ) { application.get_log ().clear ();       }, {} });
            console.add ({ "build", "<folder>", "Writes the finished game in a folder", [&application] (const Arguments & arguments)
            {
                export_project (application.get_project (), std::filesystem::current_path (), platform::get_executable (), platform::from_utf8 (arguments.at (0)));
                log_info       ("The game is in %s", arguments[0].c_str ());
            }, {} });

            console.add ({ "quit",  "",       "Ends the program, or asks to save",   [&application] (const Arguments & ) { application.get_workspace ().quit ();   }, {} });
            console.add ({ "play",  "",       "Starts the game, or goes on",         [&application] (const Arguments & ) { application.get_editor ().play  ();     }, {} });
            console.add ({ "pause", "",       "Stops the time",                      [&application] (const Arguments & ) { application.get_editor ().pause ();     }, {} });
            console.add ({ "stop",  "",       "Goes back to the editor",             [&application] (const Arguments & ) { application.get_editor ().stop  ();     }, {} });

            console.add ({ "vsync", "on|off", "Waits for the screen after a frame", [&application] (const Arguments & arguments)
            {
                application.get_window ().set_vsync (Console::to_bool (arguments.at (0)));
            }, on_off });

            console.add ({ "wireframe", "on|off", "Draws only the edges", [&application] (const Arguments & arguments)
            {
                application.get_render_system ().set_wireframe (Console::to_bool (arguments.at (0)));
            }, on_off });

            console.add ({ "volume", "<0..1>", "Volume of the sound", [&application] (const Arguments & arguments)
            {
                application.get_audio ().set_volume (std::clamp (Console::to_float (arguments.at (0)), 0.f, 1.f));
            }, {} });

            console.add ({ "scripts", "", "Objects, time of the last frame and memory of the scripts that are files", [&application] (const Arguments & )
            {
                const Lua_Runtime & lua = application.get_lua ();

                std::size_t objects = 0;
                float       total   = 0.f;

                for (const Lua_Runtime::Cost & cost : lua.get_costs ())
                {
                    log_info ("%-32s %5zu objects  %7.3f ms", cost.file.c_str (), cost.objects, double(cost.milliseconds));

                    objects += cost.objects;
                    total   += cost.milliseconds;
                }

                log_info ("%zu running, %.3f ms, %zu KB of memory in all", objects, double(total), lua.get_memory () / 1024);
            }, {} });

            console.add ({ "profile", "on|off|save [file]", "Records what each thread does, or saves it for ui.perfetto.dev", [] (const Arguments & arguments)
            {
                Profiler & profiler = Profiler::get ();

                if (arguments.at (0) != "save") { profiler.set_recording (Console::to_bool (arguments[0])); return; }

                const std::string path = arguments.size () > 1 ? arguments[1] : "profile.json";

                std::ofstream file (path, std::ios::binary);
                file << profiler.to_trace ();

                if (!file) throw std::runtime_error ("cannot write '" + path + "'");

                log_info ("Profiler: %zu frames in %s", profiler.get_frames ().size (), path.c_str ());
            },
            [] { return std::vector< std::string >{ "on", "off", "save" }; } });
        }

    }

    void add_engine_commands (Application & application)
    {
        add_scene_commands   (application, application.get_console ());
        add_program_commands (application, application.get_console ());
    }

}
