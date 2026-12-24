// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "core/Project.hpp"

#include "core/Log.hpp"
#include "core/Platform.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace fs = std::filesystem;

namespace engine
{

    namespace
    {

        using Json = nlohmann::ordered_json;

        /// The sides of a direction and their names in the file.
        constexpr std::pair< const char *, std::vector< Binding > Input_Action::* > sides[]
        {
            { "up",     &Input_Action::up     },
            { "down",   &Input_Action::down   },
            { "left",   &Input_Action::left   },
            { "right",  &Input_Action::right  },
            { "sticks", &Input_Action::sticks },
        };

        Json to_json (const std::vector< Binding > & bindings)
        {
            Json list = Json::array ();
            for (const Binding & binding : bindings) list.push_back (binding.to_text ());
            return list;
        }

        std::vector< Binding > to_bindings (const Json & list, const std::string & action)
        {
            std::vector< Binding > bindings;

            for (const Json & item : list)
            {
                const std::string text = item.get< std::string > ();

                // One that is wrong does not leave the game without the others.
                if (const auto binding = Binding::from_text (text)) bindings.push_back (*binding);
                else log_warning ("Project: %s, in the action %s, is not a key or a button", text.c_str (), action.c_str ());
            }

            return bindings;
        }

        std::string read_file (const fs::path & path)
        {
            std::ifstream file (path, std::ios::binary);
            if (!file) throw std::runtime_error ("Project: cannot open " + platform::to_utf8 (path));

            return { std::istreambuf_iterator< char >(file), {} };
        }

        void write_file (const fs::path & path, std::string_view text)
        {
            std::ofstream file (path, std::ios::binary);
            file << text;

            if (!file.flush ()) throw std::runtime_error ("Project: cannot write " + platform::to_utf8 (path));
        }

        bool is_inside (const fs::path & path, const fs::path & folder)
        {
            const fs::path whole = fs::weakly_canonical (path), parent = fs::weakly_canonical (folder);

            return std::mismatch (parent.begin (), parent.end (), whole.begin (), whole.end ()).first == parent.end ();
        }

        /// A game that was written before by export_project.
        bool is_exported_game (const fs::path & folder)
        {
            try         { return fs::exists (folder / Project::file_name) && Project::load (folder).is_exported; }
            catch (...) { return false; }
        }

    }

    const char * get_default_scene ()
    {
        return R"({ "entities": [
    { "id": 0, "components": { "Name": { "value": "Environment" }, "Environment": { "physical_sky": true, "sky_brightness": 1.6 } } },
    { "id": 1, "components": { "Name": { "value": "Sun" },    "Transform": { "position": [0, 8, 0], "rotation": [-0.40, 0.29, 0.13, 0.86] }, "Directional_Light": { "color": [1, 0.95, 0.86], "intensity": 3 } } },
    { "id": 2, "components": { "Name": { "value": "Camera" }, "Transform": { "position": [0, 3, 9], "rotation": [-0.13, 0, 0, 0.991] }, "Camera": { "active": true } } },
    { "id": 3, "components": { "Name": { "value": "Floor" },  "Transform": { "scale": [30, 1, 30] }, "Mesh_Renderer": { "mesh": "plane", "material": "plain", "visible": true },
                               "Box_Collider": { "half_extents": [0.5, 0.5, 0.5], "offset": [0, -0.5, 0], "is_static": true } } } ] }
)";
    }

    std::string Project::to_text () const
    {
        Json json;

        json["name"]        = name;
        json["first_scene"] = first_scene;
        json["window"]      = { { "width", width }, { "height", height }, { "maximized", maximized }, { "vsync", vsync } };

        if (is_exported) json["exported"] = true;

        Json & actions = json["actions"] = Json::object ();

        for (const Input_Action & action : input.get_actions ())
        {
            if (!action.is_direction) { actions[action.name] = to_json (action.press); continue; }

            Json & object = actions[action.name] = Json::object ();
            for (const auto & [side, list] : sides) object[side] = to_json (action.*list);
        }

        // Each one with the others it goes through.

        Json & list = json["layers"] = Json::array ();

        for (int i = 0; i < Collision_Layers::count; ++i)
        {
            if (layers.names[std::size_t(i)].empty ()) continue;

            Json layer = { { "number", i }, { "name", layers.names[std::size_t(i)] } };

            for (int other = i; other < Collision_Layers::count; ++other) if (!layers.names[std::size_t(other)].empty () && !layers.collide (i, other)) layer["ignores"].push_back (other);

            list.push_back (std::move(layer));
        }

        return json.dump (2) + "\n";
    }

    Project Project::from_text (const std::string & text)
    {
        const Json json = Json::parse (text);
        if (!json.is_object ()) throw std::runtime_error ("Project: the file is not a project");

        Project project;

        project.name        = json.value ("name",        project.name);
        project.first_scene = json.value ("first_scene", project.first_scene);
        project.is_exported = json.value ("exported",    false);

        if (const auto window = json.find ("window"); window != json.end ())
        {
            // A window of no size cannot be opened.
            project.width     = unsigned(std::clamp (window->value ("width",  int(project.width)),  320, 16384));
            project.height    = unsigned(std::clamp (window->value ("height", int(project.height)), 240, 16384));
            project.maximized = window->value ("maximized", project.maximized);
            project.vsync     = window->value ("vsync",     project.vsync);
        }

        if (const auto actions = json.find ("actions"); actions != json.end ())
        {
            for (const auto & [action_name, value] : actions->items ())
            {
                Input_Action & action = project.input.add (action_name, value.is_object ());

                if (!action.is_direction) { action.press = to_bindings (value, action_name); continue; }

                for (const auto & [side, list] : sides)
                {
                    if (value.contains (side)) action.*list = to_bindings (value[side], action_name);
                }
            }
        }

        if (const auto list = json.find ("layers"); list != json.end ())
        {
            for (const Json & layer : *list)
            {
                const int number = layer.value ("number", -1);
                if (number < 0 || number >= Collision_Layers::count) continue;

                project.layers.names[std::size_t(number)] = layer.value ("name", "Layer");

                if (const auto ignored = layer.find ("ignores"); ignored != layer.end ()) for (const Json & other : *ignored) project.layers.set_collide (number, other.get< int >(), false);
            }
        }

        return project;
    }

    Project Project::load (const fs::path & folder)
    {
        const fs::path file = folder / file_name;

        if (!fs::exists (file))
        {
            Project project;
            project.name = platform::to_utf8 (fs::weakly_canonical (folder).filename ());
            return project;
        }

        return from_text (read_file (file));
    }

    void Project::save (const fs::path & folder) const { write_file (folder / file_name, to_text ()); }

    std::string to_file_name (const std::string & name)
    {
        std::string result;

        for (const char letter : name)
        {
            const bool forbidden = std::uint8_t(letter) < 32 || std::string_view("<>:\"/\\|?*").find (letter) != std::string_view::npos;
            result += forbidden ? '_' : letter;
        }

        // Windows drops them from the end of a name.
        while (!result.empty () && (result.back () == ' ' || result.back () == '.')) result.pop_back ();

        return result.empty () ? "Game" : result;
    }

    void create_project (const fs::path & folder, const std::string & name, const fs::path & engine_assets)
    {
        if (fs::exists (folder) && !fs::is_empty (folder)) throw std::runtime_error ("Project: the folder " + platform::to_utf8 (folder) + " is not empty");

        const fs::path assets = folder / "assets";

        for (const char * inside : { "animations", "models", "prefabs", "scenes", "scripts", "sounds", "textures" }) fs::create_directories (assets / inside);

        fs::copy (engine_assets / "shaders", assets / "shaders", fs::copy_options::recursive);

        write_file (assets / "materials.json",   "{\n  \"plain\": { \"shader\": \"lit\", \"color\": [0.82, 0.82, 0.82], \"roughness\": 0.6 }\n}\n");
        write_file (assets / "scenes/main.json", get_default_scene ());

        Project project;

        project.name        = name;
        project.first_scene = "scenes/main.json";

        // What almost every game has.

        const auto bind = [] (std::vector< Binding > & list, std::initializer_list< const char * > texts)
        {
            for (const char * text : texts) list.push_back (Binding::from_text (text).value ());
        };

        Input_Action & move = project.input.add ("move", true);
        bind (move.up,     { "key:W", "key:Up"    });
        bind (move.down,   { "key:S", "key:Down"  });
        bind (move.left,   { "key:A", "key:Left"  });
        bind (move.right,  { "key:D", "key:Right" });
        bind (move.sticks, { "stick:left" });

        bind (project.input.add ("jump").press, { "key:Space",      "pad:a" });
        bind (project.input.add ("run") .press, { "key:Left Shift", "trigger:right" });
        bind (project.input.add ("leave").press, { "key:Escape" });

        project.save (folder);
    }

    void export_project (const Project & project, const fs::path & folder, const fs::path & executable, const fs::path & destination)
    {
        const std::string shown = platform::to_utf8 (destination);

        if (is_inside (destination, folder / "assets")) throw std::runtime_error ("Project: the game cannot be written inside its own assets");
        if (is_inside (folder, destination)) throw std::runtime_error ("Project: the game cannot be written over the project");
        if (project.first_scene.empty () || !fs::exists (folder / "assets" / platform::from_utf8 (project.first_scene))) throw std::runtime_error ("Project: choose the first scene of the game");

        if (fs::exists (destination) && !fs::is_empty (destination))
        {
            if (!is_exported_game (destination)) throw std::runtime_error ("Project: " + shown + " has other files. Choose an empty folder");

            // The same game again: what is no longer in the project must not stay.
            fs::remove_all (destination / "assets");
        }

        fs::create_directories (destination);

        // First of all: if something fails later, the next try can write over this one.
        Project finished = project;
        finished.is_exported = true;
        finished.save (destination);

        constexpr auto replace = fs::copy_options::overwrite_existing | fs::copy_options::recursive;

        fs::copy (folder / "assets", destination / "assets", replace);
        fs::copy (executable, destination / platform::from_utf8 (to_file_name (project.name) + ".exe"), replace);

        for (const fs::directory_entry & entry : fs::directory_iterator (executable.parent_path ()))
        {
            if (entry.path ().extension () == ".dll") fs::copy (entry.path (), destination / entry.path ().filename (), replace);
        }

        // The libraries ask for their licenses to go with the program.
        if (const fs::path licenses = executable.parent_path () / "licenses"; fs::exists (licenses)) fs::copy (licenses, destination / "licenses", replace);
    }

}
