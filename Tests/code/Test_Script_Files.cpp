// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Test_Framework.hpp"

#include <components.hpp>
#include <core/Code_Place.hpp>
#include <core/Platform.hpp>
#include <core/Project.hpp>
#include <editor/Asset_List.hpp>
#include <editor/Preferences.hpp>
#include <events/Collision_Events.hpp>
#include <resources/Asset_Paths.hpp>
#include <scene/Scene.hpp>
#include <scene/Type_Registry.hpp>
#include <scripting/Script_Component.hpp>

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>

using namespace engine;

namespace fs = std::filesystem;

namespace
{

    /// A script that says it comes from a file, like the ones of a language will.
    class Fake_Script final : public Script
    {
    public:

        std::string file;
        float       speed = 1.f;
        Entity      door  = null_entity;
        std::string noise = "sounds/knock.wav";
        std::string paint = "wood";

        explicit Fake_Script (std::string given_file) : file(std::move(given_file)) {}

        const std::string & get_file () const override { return file; }

        void reflect (Archive & archive)
        {
            archive.range ("speed", speed, 0.f, 10.f);
            archive.link  ("door",  door);
            archive.asset ("noise", noise, Asset_Type::sound);
            archive.asset ("paint", paint, Asset_Type::material);
        }
    };

    struct World
    {
        Registry      registry;
        Event_Bus     events;
        Type_Registry types;
        Scene         scene { registry, events, types };

        std::map< std::string, std::string > moved;             // old path to the present one

        explicit World (bool knows_files = true)
        {
            register_engine_types (types);

            if (!knows_files) return;

            types.set_script_files
            (
                ".lua",
                [] (const std::string & file) -> std::unique_ptr< Script > { return std::make_unique< Fake_Script >(file); },
                [] (Script & script, Archive & archive) { static_cast< Fake_Script & >(script).reflect (archive); },
                [this] (const std::string & file) { const auto found = moved.find (file); return found != moved.end () ? found->second : file; }
            );
        }

        Entity named (const std::string & name, Entity parent = null_entity)
        {
            const Entity entity = registry.create ();
            registry.add< Name      >(entity, name);
            registry.add< Transform >(entity).parent = parent;
            return entity;
        }

        Fake_Script & add_script (Entity entity, const std::string & file)
        {
            if (!registry.has< Script_Component >(entity)) registry.add< Script_Component >(entity);

            return registry.get< Script_Component >(entity).bind< Fake_Script >(file);
        }

        Fake_Script & script (Entity entity) { return static_cast< Fake_Script & >(*registry.get< Script_Component >(entity).scripts.front ()); }
    };

    struct Temporary_Folder
    {
        fs::path path = fs::temp_directory_path () / ("genesis_scripts_" + std::to_string (std::chrono::steady_clock::now ().time_since_epoch ().count ()));

        Temporary_Folder () { fs::create_directories (path); }
       ~Temporary_Folder () { std::error_code error; fs::remove_all (path, error); }

        void write (const std::string & file, const std::string & text) const
        {
            fs::create_directories ((path / file).parent_path ());
            std::ofstream (path / file, std::ios::binary) << text;
        }

        std::string read (const std::string & file) const
        {
            std::ifstream      input (path / file, std::ios::binary);
            std::ostringstream content;
            content << input.rdbuf ();
            return content.str ();
        }
    };

    bool has (const std::string & text, const std::string & part) { return text.find (part) != std::string::npos; }

}

TEST (a_script_of_a_file_is_saved_by_its_path)
{
    World world;

    const Entity gate = world.named ("Gate");
    const Entity door = world.named ("Door");

    Fake_Script & script = world.add_script (gate, "scripts/door.lua");
    script.speed = 3.f;
    script.door  = door;

    const std::string text = world.scene.to_text ();

    CHECK (has (text, "\"scripts/door.lua\""));
    CHECK (has (text, "\"entity\""));
    CHECK (has (text, "\"material\": \"wood\""));

    World copy;
    copy.scene.from_text (text);

    const Fake_Script & loaded = copy.script (copy.scene.find ("Gate"));

    CHECK (loaded.file == "scripts/door.lua" && loaded.speed == 3.f && loaded.paint == "wood" && loaded.noise == "sounds/knock.wav");
    CHECK (loaded.door == copy.scene.find ("Door"));
    CHECK (copy.scene.to_text () == text);
}

TEST (an_unknown_script_keeps_its_values)
{
    const std::string text = R"({ "entities": [
        { "id": 0, "components": { "Name": { "value": "Door" } } },
        { "id": 1, "components": { "Name": { "value": "Gate" }, "Scripts": [
            { "type": "Ghost", "seconds": 0.8, "words": [ "a", "b" ], "deep": { "on": true, "who": { "entity": 0 } } },
            { "type": "scripts/door.lua", "door": { "entity": 0 }, "opening": [ 0, 3, 0 ] } ] } } ] })";

    World world (false);
    world.scene.from_text (text);

    CHECK (world.registry.get< Script_Component >(world.scene.find ("Gate")).scripts.size () == 2);

    const std::string saved = world.scene.to_text ();

    CHECK (has (saved, "\"Ghost\"") && has (saved, "\"seconds\": 0.8") && has (saved, "\"scripts/door.lua\"") && has (saved, "\"opening\""));

    World copy (false);
    copy.scene.from_text (saved);

    CHECK (copy.scene.to_text () == saved);

    // Who knows the script again receives the values.
    World known;
    known.scene.from_text (saved);

    const Script_Component & component = known.registry.get< Script_Component >(known.scene.find ("Gate"));

    CHECK (static_cast< const Fake_Script & >(*component.scripts[1]).door == known.scene.find ("Door"));
}

TEST (the_links_of_a_broken_script_survive_saving)
{
    World world (false);

    world.scene.from_text (R"({ "entities": [
        { "id": 7, "components": { "Name": { "value": "Gate" }, "Scripts": [ { "type": "scripts/door.lua", "door": { "entity": 9 }, "gone": { "entity": null } } ] } },
        { "id": 9, "components": { "Name": { "value": "Door" } } } ] })");

    // The numbers of the file are not the same after saving: the links have to follow.
    const Entity gate = world.scene.find ("Gate");
    const Entity door = world.scene.find ("Door");

    world.registry.create ();
    const Entity second = world.scene.duplicate (gate);

    World copy;
    copy.scene.from_text (world.scene.to_text ());

    CHECK (world.registry.valid (door) && world.registry.valid (second));

    int scripts = 0;

    copy.registry.view< Script_Component >().each ([&] (Entity, const Script_Component & component)
    {
        CHECK (static_cast< const Fake_Script & >(*component.scripts.front ()).door == copy.scene.find ("Door"));
        ++scripts;
    });

    CHECK (scripts == 2);
    CHECK (has (world.scene.to_text (), "\"entity\": null"));
}

TEST (a_moved_script_is_the_same_in_a_copy_of_a_prefab)
{
    const Temporary_Folder folder;
    const std::string      prefab = platform::to_utf8 (folder.path / "lift.json");

    World world;

    const Entity source = world.named ("Lift");
    world.add_script (source, "scripts/lift.lua").speed = 4.f;
    world.scene.save_prefab (source, prefab);

    const Entity instance = world.scene.instantiate (prefab);
    const std::string before = world.scene.to_text ();

    world.moved["scripts/lift.lua"] = "scripts/old/lift.lua";

    World copy;
    copy.moved = world.moved;
    copy.scene.from_text (before);

    int copies = 0;

    copy.registry.view< Prefab_Instance >().each ([&] (Entity entity, const Prefab_Instance & )
    {
        CHECK (copy.registry.get< Script_Component >(entity).scripts.size () == 1);
        CHECK (copy.script (entity).speed == 4.f);
        CHECK (copy.scene.differences_of (entity).empty ());
        ++copies;
    });

    CHECK (copies == 1 && world.registry.valid (instance));
}

TEST (a_field_of_a_script_file_can_be_set_from_the_console)
{
    World world;

    const Entity gate = world.named ("Gate");
    const Entity door = world.named ("Door");
    const Entity wall = world.named ("Wall");

    Fake_Script & script = world.add_script (gate, "scripts/door.lua");
    script.door = door;

    world.scene.set_property (gate, "scripts/door.lua.speed", "2.5");
    world.scene.set_property (gate, "scripts/door.lua.paint", "brick");
    world.scene.set_property (gate, "scripts/door.lua.door",  std::to_string (entity::index_of (wall)));

    CHECK (script.speed == 2.5f && script.paint == "brick" && script.door == wall);
    CHECK (world.scene.get_property (gate, "scripts/door.lua.speed") == "2.5");
    CHECK (has (world.scene.get_property (gate, "scripts/door.lua"), "\"noise\""));
    CHECK (world.scene.get_property (gate, "Transform.position") == "[0.0,0.0,0.0]");

    // Several objects receive a change of one.
    const Entity other = world.named ("Gate 2");
    world.add_script (other, "scripts/door.lua");

    const std::string before = world.scene.values_of (gate);
    script.speed = 7.f;
    world.scene.share_changes (gate, before, { other });

    CHECK (world.script (other).speed == 7.f && world.script (other).paint == "wood");
}

TEST (renaming_a_script_changes_the_scenes_that_have_it)
{
    CHECK (asset_type_of ("scripts/Door.LUA") == Asset_Type::script);

    const Temporary_Folder folder;

    folder.write ("assets/scripts/door.lua", "-- door\n");
    folder.write ("assets/scenes/main.json", "{ \"entities\": [ { \"id\": 0, \"components\": { \"Scripts\": [ { \"type\": \"scripts/door.lua\" } ] } } ] }\n");

    Asset_Paths paths (platform::to_utf8 (folder.path / "assets") + "/");

    CHECK (paths.find_users ("scripts/door.lua").size () == 1);

    paths.move ("scripts/door.lua", "scripts/big gate.lua");

    CHECK (has (folder.read ("assets/scenes/main.json"), "\"scripts/big gate.lua\""));
    CHECK (paths.find ("scripts/door.lua") == "scripts/big gate.lua");
    CHECK (!paths.find_problem ("scripts/big gate.lua", "scripts/big gate.txt").empty ());
}

TEST (a_new_project_has_a_folder_for_scripts)
{
    const Temporary_Folder folder;

    folder.write ("engine/shaders/lit.frag", "void main () {}\n");
    create_project (folder.path / "game", "Game", folder.path / "engine");

    CHECK (fs::is_directory (folder.path / "game" / "assets" / "scripts"));
}

TEST (the_place_of_an_error_is_found_in_a_message)
{
    const auto plain = find_code_place ("scripts/door.lua:12: attempt to call a nil value");
    CHECK (plain && plain->file == "scripts/door.lua" && plain->line == 12);

    const auto spaced = find_code_place ("Script: scripts/my things/big door.lua:3: 'end' expected");
    CHECK (spaced && spaced->file == "scripts/my things/big door.lua" && spaced->line == 3);

    const auto shader = find_code_place ("Shader 'shaders/lit.frag:40' failed");
    CHECK (shader && shader->file == "shaders/lit.frag" && shader->line == 40);

    CHECK (!find_code_place ("Assets: scripts/door.lua is now scripts/gate.lua"));
    CHECK (!find_code_place ("Window: 1600:900"));
    CHECK (!find_code_place ("scripts/door.lua: no line"));
}

TEST (the_code_editor_receives_each_argument_as_it_is)
{
    const fs::path project = fs::temp_directory_path () / L"My games \u00e1 & co";
    const fs::path file    = project / "assets" / "scripts" / L"puerta & \u00f1 (1).lua";

    const auto taken_apart = [] (const std::wstring & line)
    {
        int                         count = 0;
        LPWSTR * const              parts = CommandLineToArgvW (line.c_str (), &count);
        std::vector< std::wstring > result (parts, parts + count);

        LocalFree (parts);
        return result;
    };

    const platform::Code_Command code = platform::find_code_command ("C:/Program Files/VS Code/Code.exe", file, 12, project);
    const auto                   parts = taken_apart (platform::make_command_line (code.program, code.arguments));

    CHECK (parts.size () == 4);
    CHECK (parts[0] == L"C:/Program Files/VS Code/Code.exe" || parts[0] == L"C:\\Program Files\\VS Code\\Code.exe");
    CHECK (parts[1] == fs::path(project).make_preferred ().wstring ());
    CHECK (parts[2] == L"--goto");
    CHECK (parts[3] == fs::path(file).make_preferred ().wstring () + L":12");

    const platform::Code_Command other = platform::find_code_command ("D:/tools/edit.exe", file, 12, project);

    CHECK (other.arguments.size () == 1 && taken_apart (platform::make_command_line (other.program, other.arguments))[1] == fs::path(file).make_preferred ().wstring ());

    // Neither a script of the shell nor a program that is not there is started.
    CHECK (!platform::open_code ("C:/nowhere/code.cmd", file, 1, project));
    CHECK (!platform::open_code ("C:/nowhere/edit.exe", file, 1, project));

    Preferences preferences;
    preferences.code_editor = "D:/tools/edit.exe";
    CHECK (Preferences::from_text (preferences.to_text ()).code_editor == preferences.code_editor);
}

TEST (events_and_state_are_reached_by_name)
{
    Type_Registry types;
    register_engine_types (types);

    Event_Bus  events;
    const auto event = types.find_event ("trigger_enter");

    CHECK (event != nullptr);

    /// Writes numbers in the entities it visits, or reads them.
    struct Values final : Archive
    {
        std::vector< std::string > names;

        void note (const char * name) { names.emplace_back (name); }

        void field  (const char * n, bool &) override { note (n); }
        void field  (const char * n, int &) override { note (n); }
        void field  (const char * n, float &) override { note (n); }
        void field  (const char * n, std::string &) override { note (n); }
        void field  (const char * n, glm::vec2 &) override { note (n); }
        void field  (const char * n, glm::vec3 &) override { note (n); }
        void field  (const char * n, glm::quat &) override { note (n); }
        void field  (const char * n, std::vector< glm::vec3 > &) override { note (n); }
        void field  (const char * n, Curve &) override { note (n); }
        void field  (const char * n, Gradient &) override { note (n); }
        void field  (const char * n, std::shared_ptr< Mesh     > &) override { note (n); }
        void field  (const char * n, std::shared_ptr< Material > &) override { note (n); }
        void field  (const char * n, std::shared_ptr< Model    > &) override { note (n); }
        void field  (const char * n, std::shared_ptr< Sound    > &) override { note (n); }
        void field  (const char * n, std::shared_ptr< Shader   > &) override { note (n); }
        void field  (const char * n, std::shared_ptr< Font     > &) override { note (n); }
        void field  (const char * n, std::shared_ptr< Texture  > &, Texture_Use) override { note (n); }
        void field  (const char * n, std::shared_ptr< Animation_Graph > &) override { note (n); }
        void entity (const char * n, Entity & value) override { note (n); value = Entity(n[0]); }
    };

    Entity     trigger = null_entity;
    const auto held    = events.subscribe< Trigger_Enter >([&trigger] (const Trigger_Enter & sent) { trigger = sent.trigger; });

    Values     heard;
    const auto listening = event->subscribe (events, [&heard] (const Type_Registry::Event_Visit & visit) { visit (heard); });

    Values filled;
    event->publish (events, filled);
    events.dispatch ();

    CHECK (held.is_valid () && listening.is_valid ());
    CHECK (trigger == Entity('t'));
    CHECK (heard.names == std::vector< std::string >{ "trigger", "other" });

    Registry     registry;
    const Entity walker = registry.create ();
    registry.add< Character >(walker);

    Values state;
    types.find_component ("Character")->state (registry, walker, state);

    CHECK (state.names.size () == 5 && state.names.front () == "velocity");
}
