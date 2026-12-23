// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Test_Framework.hpp"

#include <renderer/Material.hpp>
#include <resources/Asset_Paths.hpp>
#include <resources/Resource_Manager.hpp>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>

using namespace engine;

namespace fs = std::filesystem;

namespace
{

    /// A small project in the folder of temporary files.
    struct Assets_Folder
    {
        fs::path    folder = fs::temp_directory_path () / "genesis_engine_test_assets";
        std::string root   = (folder / "assets").generic_string () + "/";

        Assets_Folder ()
        {
            fs::remove_all (folder);
            write ("textures/wood.png",      "wood");
            write ("textures/old/stone.png", "stone");
            write ("models/box.obj",         "box");
            write ("prefabs/crate.json",     R"({ "mesh": "models/box.obj", "material": "wood", "name": "wood" })");
            write ("scenes/one.json",        R"({ "prefab": "prefabs/crate.json",  "image": "textures/wood.png", "note": "textures" })");
            write ("materials.json",         R"({ "wood": { "albedo": "textures/wood.png" }, "stone": { "albedo": "textures/old/stone.png" } })");
            write ("../project.json",        R"({ "first_scene": "scenes/one.json" })");
        }

        ~Assets_Folder () { std::error_code error; fs::remove_all (folder, error); }

        void write (const std::string & path, const std::string & text) const
        {
            fs::create_directories (fs::path(root + path).parent_path ());
            std::ofstream (root + path, std::ios::binary) << text;
        }

        std::string read (const std::string & path) const
        {
            std::ifstream      file (root + path, std::ios::binary);
            std::ostringstream text;
            text << file.rdbuf ();
            return text.str ();
        }

        bool has (const std::string & path) const { return fs::exists (root + path); }
    };

    bool is_refused (Asset_Paths & paths, const std::string & from, const std::string & to)
    {
        try { paths.move (from, to); } catch (const std::runtime_error & ) { return true; }
        return false;
    }

    bool contains (const std::string & text, const std::string & part) { return text.find (part) != std::string::npos; }

}

TEST (asset_that_is_renamed_is_found_by_everything_that_uses_it)
{
    const Assets_Folder folder;
    Asset_Paths paths (folder.root);

    paths.move ("textures/wood.png", "textures/floor/oak.png");

    CHECK (folder.has ("textures/floor/oak.png") && !folder.has ("textures/wood.png"));
    CHECK (folder.read ("scenes/one.json") == R"({ "prefab": "prefabs/crate.json",  "image": "textures/floor/oak.png", "note": "textures" })");
    CHECK (contains (folder.read ("materials.json"), R"("wood": { "albedo": "textures/floor/oak.png" })"));

    // The code still asks for the old one. Also the next time that the program starts.

    CHECK (paths.find ("textures/wood.png") == "textures/floor/oak.png");
    CHECK (Asset_Paths(folder.root).find ("textures/wood.png") == "textures/floor/oak.png");

    paths.move ("textures/floor/oak.png", "textures/pine.png");
    CHECK (paths.find ("textures/wood.png") == "textures/pine.png");

    // A new file with the old name is that file.

    folder.write ("textures/wood.png", "another");
    CHECK (paths.find ("textures/wood.png") == "textures/wood.png");
}

TEST (asset_folder_is_renamed_with_everything_inside)
{
    const Assets_Folder folder;
    Asset_Paths paths (folder.root);

    paths.move ("textures", "images");

    CHECK (folder.has ("images/old/stone.png"));
    CHECK (contains (folder.read ("materials.json"),  "\"images/old/stone.png\""));
    CHECK (contains (folder.read ("scenes/one.json"), "\"note\": \"textures\""));      // it is not a path
    CHECK (paths.find ("textures/old/stone.png") == "images/old/stone.png");
}

TEST (asset_moves_that_would_break_something_are_refused)
{
    const Assets_Folder folder;
    Asset_Paths paths (folder.root);

    CHECK (is_refused (paths, "textures/wood.png",  "textures/old/stone.png"));          // there is one
    CHECK (is_refused (paths, "textures/wood.png",  "textures/wood.jpg"));
    CHECK (is_refused (paths, "textures/wood.png",  "../wood.png"));
    CHECK (is_refused (paths, "textures/none.png",  "textures/some.png"));
    CHECK (is_refused (paths, "textures",           "textures/old/more"));
    CHECK (is_refused (paths, "prefabs/crate.json", "scenes/crate.json"));
    CHECK (is_refused (paths, "scenes",             "levels"));
    CHECK (is_refused (paths, "materials.json",     "library.json"));

    folder.write ("models/house.gltf", R"({ "buffers": [ { "uri": "house.bin" } ] })");
    CHECK (is_refused (paths, "models/house.gltf", "models/home.gltf"));

    CHECK (folder.has ("textures/wood.png") && folder.has ("prefabs/crate.json"));
    CHECK (!folder.has (Asset_Paths::file_name));
}

TEST (asset_scene_that_moves_is_still_the_first_one)
{
    const Assets_Folder folder;
    Asset_Paths paths (folder.root);

    paths.move ("scenes/one.json", "scenes/world/first.json");

    CHECK (contains (folder.read ("../project.json"), "scenes/world/first.json"));
}

TEST (asset_moved_outside_the_editor_is_found_by_its_name)
{
    const Assets_Folder folder;
    Asset_Paths paths (folder.root);

    fs::rename (folder.root + "models/box.obj", folder.root + "textures/box.obj");
    CHECK (paths.find ("models/box.obj") == "textures/box.obj");

    // With two it would be a guess.

    folder.write ("prefabs/wood.png", "other");
    fs::rename (folder.root + "textures/wood.png", folder.root + "textures/old/wood.png");
    CHECK (paths.find ("textures/wood.png") == "textures/wood.png");
}

TEST (asset_material_changes_its_name_only_where_it_is_a_material)
{
    const Assets_Folder folder;
    Asset_Paths paths (folder.root);

    paths.rename_material ("wood", "oak");

    CHECK (folder.read ("prefabs/crate.json") == R"({ "mesh": "models/box.obj", "material": "oak", "name": "wood" })");
    CHECK (paths.find_material ("wood") == "oak");
    CHECK (paths.find_material ("stone").empty ());
}

TEST (asset_users_are_listed)
{
    const Assets_Folder folder;
    const Asset_Paths   paths (folder.root);

    CHECK (paths.find_users ("textures/wood.png").size () == 2);
    CHECK (paths.find_users ("textures").size () == 2);
    CHECK (paths.find_users ("models/box.obj").size () == 1);
}

TEST (the_files_with_a_material_are_found)
{
    const Assets_Folder folder;
    const Asset_Paths   paths (folder.root);

    CHECK (paths.find_material_users ("wood") == std::vector< std::string >{ "prefabs/crate.json" });    // not its name in the library
    CHECK (paths.find_material_users ("stone").empty ());
}

TEST (what_had_a_deleted_material_has_the_other_one)
{
    const Assets_Folder folder;
    Resource_Manager    resources (folder.root);

    resources.materials_from_text (R"({ "wood": {}, "stone": {} })");
    resources.remove_material ("wood", "stone");

    CHECK (folder.read ("prefabs/crate.json") == R"({ "mesh": "models/box.obj", "material": "stone", "name": "wood" })");
    CHECK (resources.material_names () == std::vector< std::string >{ "stone" });
    CHECK (resources.material ("wood") == resources.material ("stone"));          // the code that asks for the old name
    CHECK (!contains (folder.read ("materials.json"), "wood"));

    bool refused = false;
    try { resources.remove_material ("stone", "stone"); } catch (const std::runtime_error & ) { refused = true; }

    CHECK (refused && resources.material_names ().size () == 1);                  // one is always left
}

TEST (an_old_step_receives_the_material_that_replaces_another)
{
    const std::string now = R"({ "stone": {}, "marble": { "roughness": 0.25 } })";

    const std::string step = remove_from_library (R"({ "wood": {}, "stone": {} })", "wood", "marble", now);      // from before marble

    CHECK (!contains (step, "wood") && contains (step, "stone") && contains (step, "marble") && contains (step, "0.25"));
}

TEST (a_material_goes_back_to_its_default_values_with_undo)
{
    Resource_Manager resources ("nowhere");

    resources.materials_from_text (R"({ "wood": { "roughness": 0.1, "metallic": 1.0 } })");

    const auto material = resources.material ("wood");

    resources.materials_from_text (R"({ "wood": { "metallic": 1.0 } })");

    CHECK (resources.material ("wood") == material);                              // whoever holds it sees it
    CHECK (material->roughness == Material{}.roughness && material->metallic == 1.f);
}
