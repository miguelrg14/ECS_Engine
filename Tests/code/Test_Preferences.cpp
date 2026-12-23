// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Test_Framework.hpp"

#include <core/User_Files.hpp>
#include <editor/Preferences.hpp>

#include <cstddef>
#include <exception>
#include <filesystem>
#include <string>
#include <vector>

using namespace engine;

namespace
{

    /// A folder that is not there yet, and is deleted at the end.
    struct Folder
    {
        std::filesystem::path path = std::filesystem::temp_directory_path () / "genesis_engine_test_user";

        Folder () { std::filesystem::remove_all (path); }
       ~Folder () { std::filesystem::remove_all (path); }
    };

    using Texts = std::vector< std::string >;

}

TEST (preferences_go_to_text_and_back)
{
    Preferences preferences;

    preferences.theme           = "Candy";
    preferences.scale           = 1.5f;
    preferences.corners         = 0.5f;
    preferences.spacing         = 1.25f;
    preferences.less_motion     = true;
    preferences.recent_projects = { "C:/Games/One", "C:/Juegos/Caf\xC3\xA9" };
    preferences.recent_choices  = { "action:edit.undo", "asset:models/Fox.glb" };

    const Preferences read = Preferences::from_text (preferences.to_text ());

    CHECK (read.theme           == preferences.theme);
    CHECK (read.scale           == preferences.scale);
    CHECK (read.corners         == preferences.corners);
    CHECK (read.spacing         == preferences.spacing);
    CHECK (read.less_motion     == preferences.less_motion);
    CHECK (read.recent_projects == preferences.recent_projects);
    CHECK (read.recent_choices  == preferences.recent_choices);
}

TEST (favourite_folders_are_kept_by_project)
{
    Preferences preferences;

    preferences.favourite_folders["C:/one"] = { "models/props", "" };
    preferences.favourite_folders["C:/two"] = { "textures" };
    preferences.asset_sort                  = "date";
    preferences.asset_sort_backwards        = true;

    const Preferences read = Preferences::from_text (preferences.to_text ());

    CHECK (read.favourite_folders == preferences.favourite_folders);
    CHECK (read.asset_sort == "date" && read.asset_sort_backwards);
    CHECK (Preferences::from_text ("{ \"favourite_folders\": 3 }").favourite_folders.empty ());
}

TEST (a_wrong_preference_keeps_the_others)
{
    const Preferences read = Preferences::from_text (R"({ "theme": 7, "scale": 9, "corners": "round", "less_motion": true, "recent_choices": [ 1 ] })");

    CHECK (read.theme == "Genesis");
    CHECK (read.scale == 2.f);
    CHECK (read.corners == 1.f);
    CHECK (read.less_motion);
    CHECK (read.recent_choices.empty ());

    for (const char * text : { "[ 1 ]", "nonsense", "" })
    {
        bool thrown = false;
        try { Preferences::from_text (text); }
        catch (const std::exception &) { thrown = true; }
        CHECK (thrown);
    }
}

TEST (recent_things_are_not_repeated)
{
    Texts list;

    for (const char * each : { "a", "b", "c", "a" }) put_first (list, each, 3);

    CHECK (list == Texts{ "a", "c", "b" });

    put_first (list, "d", 3);

    CHECK (list == Texts{ "d", "a", "c" });
}

TEST (user_files_create_their_folder_only_when_writing)
{
    const Folder     folder;
    const User_Files files (folder.path);

    CHECK (!files.read ("preferences.json").has_value ());
    CHECK (files.list ("themes", ".json").empty ());
    CHECK (!std::filesystem::exists (folder.path));

    CHECK (files.write ("themes/Sea.json",  "sea"));
    CHECK (files.write ("themes/Dawn.json", "dawn"));
    CHECK (files.write ("themes/notes.txt", "no"));

    CHECK (files.list ("themes", ".json") == Texts{ "Dawn.json", "Sea.json" });
    CHECK (files.read ("themes/Sea.json") == "sea");
}

TEST (user_files_are_replaced_whole)
{
    const Folder     folder;
    const User_Files files (folder.path);

    CHECK (files.write ("keys.json", "a text that is long"));
    CHECK (files.write ("keys.json", "short"));

    CHECK (files.read ("keys.json") == "short");
    CHECK (!std::filesystem::exists (folder.path / "keys.json.tmp"));
}
