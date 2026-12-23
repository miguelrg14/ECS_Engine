// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Test_Framework.hpp"

#include <core/Input_Map.hpp>
#include <core/Platform.hpp>
#include <core/Project.hpp>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;

using namespace engine;

namespace
{

    /// A folder of its own for each test, which goes away with it.
    struct Temporary_Folder
    {
        fs::path path = fs::temp_directory_path () / ("genesis_test_" + std::to_string (std::chrono::steady_clock::now ().time_since_epoch ().count ()));

        Temporary_Folder () { fs::create_directories (path); }
       ~Temporary_Folder () { std::error_code error; fs::remove_all (path, error); }
    };

    void write (const fs::path & path, const char * text)
    {
        fs::create_directories (path.parent_path ());
        std::ofstream (path) << text;
    }

    /// A project, and a folder with something that looks like the program.
    void make_game (const fs::path & root)
    {
        write (root / "engine/shaders/lit.vert", "shader");
        write (root / "bin/Editor.exe",          "program");
        write (root / "bin/SDL2.dll",            "library");
        write (root / "bin/licenses/sdl.txt",    "license");

        create_project (root / "game", "My: game", root / "engine");
    }

    template< typename Function >
    bool throws (Function && function)
    {
        try { function (); } catch (const std::exception & ) { return true; }
        return false;
    }

}

TEST (bindings_go_to_text_and_back)
{
    for (const char * text : { "key:W", "key:Space", "key:Left Shift", "mouse:left", "mouse:right", "pad:a", "pad:start", "stick:left", "trigger:right" })
    {
        const auto binding = Binding::from_text (text);

        CHECK (binding.has_value ());
        CHECK (binding && binding->to_text () == text);
    }

    for (const char * text : { "", "W", "key:", "key:Nothing", "mouse:fourth", "pad:z", "stick:up", "wheel:left" }) CHECK (!Binding::from_text (text));
}

TEST (an_action_is_found_by_name_and_warns_of_conflicts)
{
    Input_Map map;

    map.add ("jump").press.push_back (*Binding::from_text ("key:Space"));
    map.add ("move", true).up.push_back (*Binding::from_text ("key:W"));

    CHECK (&map.add ("jump") == map.find ("jump"));                 // not twice
    CHECK (map.get_actions ().size () == 2);
    CHECK (map.find ("fly") == nullptr);

    CHECK (map.find_conflicts (*Binding::from_text ("key:W"),     "jump").size () == 1);
    CHECK (map.find_conflicts (*Binding::from_text ("key:Space"), "jump").empty ());
}

TEST (a_project_goes_to_text_and_back)
{
    Project project;
    project.name        = "Ñandú \"3\"";
    project.first_scene = "scenes/one.json";
    project.width       = 1920;
    project.vsync       = false;

    project.input.add ("jump").press        = { *Binding::from_text ("key:Space"), *Binding::from_text ("pad:a") };
    project.input.add ("move", true).sticks = { *Binding::from_text ("stick:left") };

    const Project copy = Project::from_text (project.to_text ());

    CHECK (copy.name        == project.name);
    CHECK (copy.first_scene == project.first_scene);
    CHECK (copy.width       == 1920u);
    CHECK (!copy.vsync && !copy.is_exported);
    CHECK (copy.to_text ()  == project.to_text ());
    CHECK (copy.input.find ("move")->is_direction);
}

TEST (a_project_with_mistakes_keeps_the_rest)
{
    const Project project = Project::from_text (R"({ "window": { "width": -5 }, "actions": { "jump": ["key:Space", "key:Nope"] } })");

    CHECK (project.width >= 320u);
    CHECK (project.input.find ("jump")->press.size () == 1);

    CHECK (throws ([] { Project::from_text ("[]"); }));
    CHECK (throws ([] { Project::from_text ("{ \"name\": "); }));
}

TEST (file_names_have_no_forbidden_characters)
{
    CHECK (to_file_name ("My: game?")  == "My_ game_");
    CHECK (to_file_name ("../outside") == ".._outside");
    CHECK (to_file_name ("dots...  ")  == "dots");
    CHECK (to_file_name ("...")        == "Game");
    CHECK (to_file_name ("")           == "Game");
}

TEST (a_new_project_has_what_it_needs)
{
    Temporary_Folder folder;
    make_game (folder.path);

    const Project project = Project::load (folder.path / "game");

    CHECK (project.name == "My: game");
    CHECK (fs::exists (folder.path / "game/assets" / project.first_scene));
    CHECK (fs::exists (folder.path / "game/assets/shaders/lit.vert"));
    CHECK (fs::exists (folder.path / "game/assets/materials.json"));
    CHECK (project.input.find ("jump") && project.input.find ("move"));

    // Not over something that exists.
    CHECK (throws ([&] { create_project (folder.path / "game", "Other", folder.path / "engine"); }));
}

TEST (a_built_game_is_complete_and_starts_without_the_editor)
{
    Temporary_Folder folder;
    make_game (folder.path);

    const fs::path game = folder.path / "game", built = folder.path / "built", program = folder.path / "bin/Editor.exe";
    const Project  project = Project::load (game);

    export_project (project, game, program, built);

    CHECK (fs::exists (built / "My_ game.exe"));
    CHECK (fs::exists (built / "SDL2.dll"));
    CHECK (fs::exists (built / "licenses/sdl.txt"));
    CHECK (fs::exists (built / "assets/scenes/main.json"));
    CHECK (Project::load (built).is_exported);
    CHECK (!Project::load (game).is_exported);

    // Building again leaves nothing from before.
    write (built / "assets/old.txt", "old");
    export_project (project, game, program, built);
    CHECK (!fs::exists (built / "assets/old.txt"));
}

TEST (building_a_game_never_writes_over_other_files)
{
    Temporary_Folder folder;
    make_game (folder.path);

    const fs::path game = folder.path / "game", program = folder.path / "bin/Editor.exe";
    Project        project = Project::load (game);

    write (folder.path / "photos/one.txt", "mine");

    CHECK (throws ([&] { export_project (project, game, program, folder.path / "photos"); }));
    CHECK (fs::exists (folder.path / "photos/one.txt"));

    CHECK (throws ([&] { export_project (project, game, program, game); }));
    CHECK (throws ([&] { export_project (project, game, program, folder.path); }));
    CHECK (throws ([&] { export_project (project, game, program, game / "assets/built"); }));
    CHECK (fs::exists (game / "assets/scenes/main.json"));

    project.first_scene = "scenes/none.json";
    CHECK (throws ([&] { export_project (project, game, program, folder.path / "built"); }));
    CHECK (!fs::exists (folder.path / "built"));
}
