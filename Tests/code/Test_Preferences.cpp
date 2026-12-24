// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Test_Framework.hpp"

// Private parts of the editor.
#include "../../Engine/code/sources/editor/Layout_Text.hpp"
#include "../../Engine/code/sources/editor/Notices.hpp"
#include "../../Engine/code/sources/editor/Theme_Library.hpp"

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

    CHECK (read.theme == "Reef");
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

TEST (a_layout_of_the_editor_is_valid)
{
    const char * const text =
        "[Window][Debug##Default]\nPos=60,60\nSize=400,400\n\n"
        "[Docking][Data]\r\n"
        "DockSpace       ID=0xD8CFC0F3 Window=0x1BBC0F80 Pos=0,116 Size=1920,878 Split=X\r\n"
        "  DockNode      ID=0x00000005 Parent=0xD8CFC0F3 SizeRef=322,878 Selected=0xBABDAE5E\r\n"
        "  DockNode      ID=0x00000006 Parent=0xD8CFC0F3 SizeRef=1592,878 Split=X\r\n"
        "    DockNode    ID=0x00000001 Parent=0x00000006 SizeRef=1218,900 CentralNode=1\r\n"
        "    DockNode    ID=0x00000002 Parent=0x00000006 SizeRef=367,900 Selected=0x36DC96AB\r\n"
        "DockNode        ID=0x00000009 Pos=200,200 Size=400,300 Selected=0x42C24103\r\n\r\n"
        "[Editor][Window]\nScreen=1.25\nScene=1\n";

    CHECK (find_layout_problem (text).empty ());
}

TEST (a_broken_layout_is_not_loaded)
{
    const std::string start = "[Docking][Data]\nDockSpace ID=0x00000001 Split=X\n";
    const std::string end   = "[Editor][Window]\nScene=1\n";
    const std::string two   = "  DockNode ID=0x00000002 Parent=0x00000001\n  DockNode ID=0x00000003 Parent=0x00000001\n";

    CHECK (find_layout_problem (start + two + end).empty ());

    CHECK (!find_layout_problem ("").empty ());
    CHECK (!find_layout_problem ("not a layout").empty ());
    CHECK (!find_layout_problem (end).empty ());                                        // no docked windows
    CHECK (!find_layout_problem (start + two).empty ());                                // not of this editor
    CHECK (!find_layout_problem (start + "  DockNode ID=0x00000002 Parent=0x00000001\n" + end).empty ());     // one child
    CHECK (!find_layout_problem (start + two + "  DockNode ID=0x00000004 Parent=0x00000001\n" + end).empty ()); // three
    CHECK (!find_layout_problem (start + two + "  DockNode ID=0x00000002\n" + end).empty ());                   // repeated
    CHECK (!find_layout_problem (start + "  DockNode ID=0x00000002 Parent=0x00000009\n" + end).empty ());       // no parent
    CHECK (!find_layout_problem (start + "  DockNode ID=0x00000000 Parent=0x00000001\n" + end).empty ());       // zero
    CHECK (!find_layout_problem (start + "  DockNo" + end).empty ());                                           // cut
}

TEST (themes_of_the_user_are_saved_and_read_again)
{
    const std::filesystem::path folder = std::filesystem::temp_directory_path () / "genesis_engine_test_themes";

    std::filesystem::remove_all (folder);

    {
        const User_Files files (folder);
        Theme_Library    library (files);

        library.load ();

        const std::size_t built_in = get_themes ().size ();

        CHECK (library.get_all ().size () == built_in);
        CHECK (library.find ("Nothing").name == "Reef");
        CHECK (library.find_free_name ("genesis") == "genesis 2");                       // case does not count
        CHECK (library.find_free_name ("Sea") == "Sea");

        Theme sea = make_theme ("Sea", { 0.1f, 0.6f, 0.9f }, false);

        CHECK (!library.save (get_themes ()[0]));                                        // the ones of the editor stay
        CHECK (library.save (sea));
        CHECK (library.save (sea));                                                      // again is the same one
        CHECK (library.is_own ("Sea"));
        CHECK (!library.is_own ("Genesis"));

        sea.name = "A/b";   CHECK (library.save (sea));
        sea.name = "A:b";   CHECK (library.save (sea));                                  // the same name of file

        files.write ("themes/broken.json", "{");

        Theme_Library again (files);
        again.load ();

        CHECK (again.get_all ().size () == built_in + 3);
        CHECK (again.is_own ("Sea") && again.is_own ("A/b") && again.is_own ("A:b"));
        CHECK (to_text (again.find ("Sea")) == to_text (library.find ("Sea")));
    }

    std::filesystem::remove_all (folder);
}

TEST (notices_group_the_same_message)
{
    Notices notices;

    notices.add    (Icon::info, Tint::teal, "one");
    notices.update (2.f);
    notices.add    (Icon::info, Tint::teal, "one");

    CHECK (notices.get_all ().size () == 1u);
    CHECK (notices.get_all ()[0].count == 2u);
    CHECK (notices.get_all ()[0].age <= Notices::arrival);                      // it stays longer

    notices.add (Icon::info, Tint::teal, "two");

    CHECK (notices.get_all ().size () == 2u);
}

TEST (notices_come_and_go)
{
    CHECK (Notices::opacity_at (0.f) == 0.f);
    CHECK (Notices::opacity_at (Notices::life * 0.5f) == 1.f);
    CHECK (Notices::opacity_at (Notices::life) == 0.f);
    CHECK (Notices::slide_at (0.f) == 1.f);
    CHECK (Notices::slide_at (Notices::arrival) == 0.f);
    CHECK (Notices::slide_at (Notices::life) == 0.f);

    Notices notices;

    notices.add    (Icon::info, Tint::teal, "one");
    notices.update (Notices::life - 0.1f);

    CHECK (notices.get_all ().size () == 1u);

    notices.update (0.2f);

    CHECK (notices.get_all ().empty ());
}

TEST (notices_are_never_more_than_four)
{
    Notices notices;

    for (int i = 0; i < 9; ++i) notices.add (Icon::info, Tint::teal, std::to_string (i));

    CHECK (notices.get_all ().size () == Notices::most);
    CHECK (notices.get_all ().front ().text == "5" && notices.get_all ().back ().text == "8");
}


TEST (first_steps_are_kept)
{
    Preferences preferences;

    preferences.saw_first_steps = true;
    preferences.first_steps     = { "move_object", "play" };

    const Preferences read = Preferences::from_text (preferences.to_text ());

    CHECK (read.saw_first_steps);
    CHECK (read.first_steps == preferences.first_steps);
}

TEST (old_preferences_have_not_seen_the_first_steps)
{
    const Preferences read = Preferences::from_text (R"({ "theme": "Candy" })");

    CHECK (!read.saw_first_steps);
    CHECK ( read.first_steps.empty ());
}

TEST (old_preferences_with_the_old_default_get_the_new_look)
{
    CHECK (Preferences::from_text (R"({ "theme": "Genesis" })").theme == "Reef");
    CHECK (Preferences::from_text (R"({})").theme == "Reef");
    CHECK (Preferences::from_text (R"({ "theme": "Candy" })").theme == "Candy");            // somebody chose it
}

TEST (a_chosen_theme_is_kept)
{
    Preferences preferences;

    preferences.theme = "Genesis";                                                          // chosen again, with the new look

    CHECK (Preferences::from_text (preferences.to_text ()).theme == "Genesis");
}

TEST (preferences_keep_what_the_column_of_the_assets_shows)
{
    Preferences preferences;

    CHECK (preferences.asset_column == "folders");

    preferences.asset_column = "types";

    CHECK (Preferences::from_text (preferences.to_text ()).asset_column == "types");
    CHECK (Preferences::from_text (R"({ "asset_column": "both" })").asset_column == "folders");
}
