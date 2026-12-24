// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Test_Framework.hpp"

#include <core/Platform.hpp>
#include <editor/Asset_Files.hpp>
#include <resources/Asset_Paths.hpp>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace engine;

namespace fs = std::filesystem;

namespace
{

    /// The assets of a small project, and a folder outside it with what is added to them.
    struct Files_Folder
    {
        fs::path    folder  = fs::temp_directory_path () / "genesis_engine_test_files";
        std::string root    = (folder / "assets").generic_string () + "/";
        fs::path    outside = folder / "outside";
        fs::path    bin     = folder / "bin";                  // instead of the one of Windows

        std::vector< std::string > recycled;

        Files_Folder ()
        {
            fs::remove_all (folder);
            fs::create_directories (outside);
            fs::create_directories (bin);
            write (root + "textures/wood.png", "old wood");
        }

        ~Files_Folder () { std::error_code error; fs::remove_all (folder, error); }

        static void write (const fs::path & path, const std::string & text)
        {
            fs::create_directories (path.parent_path ());
            std::ofstream (path, std::ios::binary) << text;
        }

        static std::string read (const fs::path & path)
        {
            std::ifstream      file (path, std::ios::binary);
            std::ostringstream text;
            text << file.rdbuf ();
            return text.str ();
        }

        fs::path make (const std::string & name, const std::string & text) const
        {
            write (outside / name, text);
            return outside / name;
        }

        bool has (const std::string & path) const { return fs::exists (root + path); }

        std::function< bool (const fs::path &) > recycle ()
        {
            return [this] (const fs::path & file)
            {
                recycled.push_back (read (file));
                fs::rename (file, bin / std::to_string (recycled.size ()));
                return true;
            };
        }
    };

    using Texts = std::vector< std::string >;

    bool mentions (const Texts & texts, const std::string & part)
    {
        for (const std::string & text : texts) if (text.find (part) != std::string::npos) return true;
        return false;
    }

    constexpr const char * gltf = R"({ "buffers": [ { "uri": "fox.bin" } ], "images": [ { "uri": "images/red%20fur.png" }, { "uri": "data:image/png;base64,AA" } ] })";

}

TEST (names_that_windows_does_not_accept_are_refused)
{
    for (const char * name : { "", "a/b", "a\\b", "c:", "a*", "what?", "<x>", "a|b", "\"q\"", "CON", "con.png", "Lpt3", "end.", "end ", " start", "tab\there" })
    {
        CHECK (!find_name_problem (name).empty ());
    }

    for (const char * name : { "wood", "wood 2", "se\xc3\xb1or", ".hidden", "console", "com10", "a.b" }) CHECK (find_name_problem (name).empty ());
}

TEST (a_free_name_is_found_for_a_copy)
{
    const Files_Folder files;

    CHECK (find_free_path (files.root, "textures/stone.png") == "textures/stone.png");
    CHECK (find_free_path (files.root, "textures/wood.png")  == "textures/wood 2.png");

    files.write (files.root + "textures/wood 2.png", "2");

    CHECK (find_free_path (files.root, "textures/wood.png")   == "textures/wood 3.png");
    CHECK (find_free_path (files.root, "textures/wood 2.png") == "textures/wood 3.png");
    CHECK (find_free_path (files.root, "textures/wood.png", { "textures/wood 3.png" }) == "textures/wood 4.png");

    // A folder has no extension.
    files.write (files.root + "pack v1.0/a.png", "a");

    CHECK (find_free_path (files.root, "pack v1.0") == "pack v1.0 2");
}

TEST (copying_never_writes_over_a_file)
{
    Files_Folder files;

    const Copy_Plan plan = plan_copy (files.root, { files.make ("wood.png", "new wood") }, "textures");

    CHECK (plan.has_conflicts () && plan.items.size () == 1);

    // Without an answer, or skipping, nothing happens.
    CHECK (run_copy (files.root, plan, On_Conflict::ask,  files.recycle ()).empty ());
    CHECK (run_copy (files.root, plan, On_Conflict::skip, files.recycle ()).empty ());

    CHECK (run_copy (files.root, plan, On_Conflict::keep_both, files.recycle ()) == Texts{ "textures/wood 2.png" });

    CHECK (files.read (files.root + "textures/wood.png")   == "old wood");
    CHECK (files.read (files.root + "textures/wood 2.png") == "new wood");
    CHECK (files.recycled.empty ());

    // A file that appeared after the plan is not touched either.
    const Copy_Plan later = plan_copy (files.root, { files.make ("stone.png", "new stone") }, "textures");

    files.write (files.root + "textures/stone.png", "old stone");

    CHECK (run_copy (files.root, later, On_Conflict::replace, files.recycle ()).empty ());
    CHECK (files.read (files.root + "textures/stone.png") == "old stone");
}

TEST (replacing_sends_the_old_file_to_the_bin_first)
{
    Files_Folder files;

    const Copy_Plan plan = plan_copy (files.root, { files.make ("wood.png", "new wood") }, "textures");

    CHECK (run_copy (files.root, plan, On_Conflict::replace, files.recycle ()) == Texts{ "textures/wood.png" });
    CHECK (files.recycled == Texts{ "old wood" });
    CHECK (files.read (files.root + "textures/wood.png") == "new wood");

    // If it cannot go to the bin, it stays.
    const Copy_Plan again = plan_copy (files.root, { files.make ("wood.png", "newer wood") }, "textures");

    CHECK (run_copy (files.root, again, On_Conflict::replace, [] (const fs::path & ) { return false; }).empty ());
    CHECK (files.read (files.root + "textures/wood.png") == "new wood");

    // What is copied where it is, is a duplicate: it cannot replace itself.
    const Copy_Plan itself = plan_copy (files.root, { files.root + "textures/wood.png" }, "textures");

    CHECK (!itself.has_conflicts ());
    CHECK (run_copy (files.root, itself, On_Conflict::replace, files.recycle ()) == Texts{ "textures/wood 2.png" });
    CHECK (files.recycled.size () == 1);
}

TEST (two_files_with_the_same_name_are_both_copied)
{
    Files_Folder files;

    const Copy_Plan plan = plan_copy (files.root, { files.make ("a/stone.png", "a"), files.make ("b/stone.png", "b") }, "textures");

    CHECK (!plan.has_conflicts ());
    CHECK (run_copy (files.root, plan, On_Conflict::replace, files.recycle ()) == Texts{ "textures/stone.png", "textures/stone 2.png" });
    CHECK (files.read (files.root + "textures/stone.png") == "a" && files.read (files.root + "textures/stone 2.png") == "b");
}

TEST (a_folder_is_copied_with_what_it_has_and_not_inside_itself)
{
    Files_Folder files;

    files.make ("pack/a.png", "a");
    files.make ("pack/more/b.png", "b");
    files.make ("pack/notes.docx", "n");
    fs::create_directories (files.outside / "pack/empty");

    const Copy_Plan plan = plan_copy (files.root, { files.outside / "pack" }, "textures");

    CHECK (run_copy (files.root, plan, On_Conflict::keep_both, files.recycle ()).size () == 2);
    CHECK (files.has ("textures/pack/more/b.png") && files.has ("textures/pack/empty") && !files.has ("textures/pack/notes.docx"));
    CHECK (mentions (plan.problems, "notes.docx"));

    const Copy_Plan inside = plan_copy (files.root, { files.root + "textures" }, "textures/pack");

    CHECK (inside.items.empty () && mentions (inside.problems, "inside itself"));

    // A duplicate takes another name whole.
    const Copy_Plan twice = plan_copy (files.root, { files.root + "textures/pack" }, "textures");

    run_copy (files.root, twice, On_Conflict::keep_both, files.recycle ());

    CHECK (files.has ("textures/pack 2/more/b.png"));
}

TEST (a_gltf_is_copied_with_the_files_that_it_names)
{
    Files_Folder files;

    const fs::path model = files.make ("fox.gltf", gltf);
    const fs::path bin   = files.make ("fox.bin", "bin");

    files.make ("images/red fur.png", "fur");

    // The .bin chosen with it is not a second copy.
    const Copy_Plan plan = plan_copy (files.root, { model, bin }, "models");

    CHECK (plan.problems.empty ());
    CHECK (run_copy (files.root, plan, On_Conflict::keep_both, files.recycle ()) == Texts{ "models/fox/fox.gltf", "models/fox/fox.bin", "models/fox/images/red fur.png" });

    // Again: the whole folder takes another name, so that the names inside are still right.
    const Copy_Plan again = plan_copy (files.root, { model }, "models");

    CHECK (again.has_conflicts ());
    CHECK (run_copy (files.root, again, On_Conflict::skip, files.recycle ()).empty ());
    CHECK (run_copy (files.root, again, On_Conflict::keep_both, files.recycle ()).size () == 3);
    CHECK (files.has ("models/fox 2/fox.gltf") && files.has ("models/fox 2/fox.bin") && files.has ("models/fox 2/images/red fur.png"));
}

TEST (a_gltf_that_names_files_outside_its_folder_is_refused)
{
    const Files_Folder files;

    for (const char * uri : { "../secret.bin", "%2E%2E/secret.bin", "C:/secret.bin", "/secret.bin", "a/../../secret.bin" })
    {
        const fs::path model = files.make ("bad.gltf", std::string(R"({ "buffers": [ { "uri": ")") + uri + R"(" } ] })");

        const Copy_Plan plan = plan_copy (files.root, { model }, "models");

        CHECK (plan.items.empty () && mentions (plan.problems, "outside"));
    }
}

TEST (a_gltf_without_one_of_its_files_is_not_copied)
{
    const Files_Folder files;

    const fs::path model = files.make ("fox.gltf", gltf);

    files.make ("fox.bin", "bin");

    const Copy_Plan plan = plan_copy (files.root, { model }, "models");

    CHECK (plan.items.empty () && mentions (plan.problems, "red fur.png"));
}

TEST (a_type_that_the_engine_does_not_use_is_left_out)
{
    const Files_Folder files;

    const Copy_Plan plan = plan_copy (files.root, { files.make ("notes.docx", "n"), files.make ("box.obj", "box"), files.make ("toon.frag", "f") }, "models");

    CHECK (plan.items.size () == 1 && plan.items.front ().to == "models/box.obj");
    CHECK (mentions (plan.problems, "notes.docx: the engine does not use this type"));
    CHECK (mentions (plan.problems, "toon.frag"));
}

TEST (scenes_only_go_to_their_folder)
{
    const Files_Folder files;

    const fs::path level = files.make ("level.json", "{}"), broken = files.make ("broken.json", "{ no");

    CHECK (plan_copy (files.root, { level }, "textures").items.empty ());
    CHECK (plan_copy (files.root, { level }, "scenes")  .items.size () == 1);
    CHECK (plan_copy (files.root, { level }, "prefabs") .items.size () == 1);
    CHECK (mentions (plan_copy (files.root, { broken }, "scenes").problems, "JSON"));
}

TEST (folders_go_first_in_any_order)
{
    const Files_Folder files;

    files.write (files.root + "b.png", "1");
    files.write (files.root + "A.wav", "123");
    files.write (files.root + "zoo/c.png", "1");
    files.write (files.root + "art/d.png", "1");

    std::vector< Asset_Entry > entries = list_entries (files.root);
    std::erase_if (entries, [] (const Asset_Entry & entry) { return !parent_of (entry.path).empty (); });

    const auto names = [] (const std::vector< Asset_Entry > & list)
    {
        Texts texts;
        for (const Asset_Entry & entry : list) texts.push_back (entry.path);
        return texts;
    };

    sort_entries (entries, Asset_Sort::name, false);
    CHECK (names (entries) == Texts{ "art", "textures", "zoo", "A.wav", "b.png" });

    sort_entries (entries, Asset_Sort::name, true);
    CHECK (names (entries) == Texts{ "zoo", "textures", "art", "b.png", "A.wav" });

    sort_entries (entries, Asset_Sort::size, false);
    CHECK (names (entries) == Texts{ "art", "textures", "zoo", "A.wav", "b.png" });

    sort_entries (entries, Asset_Sort::type, false);
    CHECK (names (entries) == Texts{ "art", "textures", "zoo", "b.png", "A.wav" });
}

TEST (going_back_and_forward_follows_folders_that_move)
{
    Folder_History history;

    history.visit ("models");
    history.visit ("models/props");
    history.visit ("textures");

    CHECK (history.can_go_back () && !history.can_go_forward ());
    CHECK (history.go_back () == "models/props");

    history.follow ("models", "meshes");

    CHECK (history.current () == "meshes/props");
    CHECK (history.go_back ()    == "meshes");
    CHECK (history.go_forward () == "meshes/props");
    CHECK (history.go_forward () == "textures");

    // A deleted one is not stepped on, and the place is kept.
    history.go_back ();
    history.keep ([] (const std::string & folder) { return folder != "meshes/props"; });

    CHECK (history.current () == "meshes");
    CHECK (history.go_forward () == "textures");
}

TEST (a_new_visit_forgets_what_was_forward)
{
    Folder_History history;

    history.visit ("a");
    history.visit ("b");
    history.go_back ();
    history.visit ("c");

    CHECK (!history.can_go_forward ());
    CHECK (history.go_back () == "a");

    history.visit ("a");

    CHECK (history.can_go_forward ());                  // the same folder is not a visit
}

TEST (the_problem_of_a_move_is_known_before_doing_it)
{
    const Files_Folder files;

    files.write (files.root + "scenes/one.json", "{}");
    files.write (files.root + "textures/stone.png", "s");
    files.write (files.root + "models/fox.gltf", gltf);

    const Asset_Paths paths (files.root);

    CHECK (paths.find_problem ("textures/wood.png", "textures/oak.png").empty ());
    CHECK (!paths.find_problem ("textures/wood.png", "textures/stone.png").empty ());
    CHECK (!paths.find_problem ("textures/wood.png", "textures/wood.jpg").empty ());
    CHECK (!paths.find_problem ("textures/none.png", "textures/oak.png").empty ());
    CHECK (!paths.find_problem ("scenes/one.json", "textures/one.json").empty ());
    CHECK (!paths.find_problem ("models/fox.gltf", "models/red.gltf").empty ());
    CHECK (!paths.find_problem ("scenes", "levels").empty ());
    CHECK (paths.find_problem ("models", "meshes").empty ());

    CHECK (files.has ("textures/wood.png") && files.has ("models/fox.gltf") && !files.has ("meshes"));
}
TEST (the_shell_receives_a_path_that_it_understands)
{
    const fs::path here = fs::current_path ();

    // As the file explorer gives them: relative, with '/', and a folder with one at the end.
    CHECK (platform::shell_path ("assets/textures") == (here / "assets" / "textures").wstring ());
    CHECK (platform::shell_path ("assets/")         == (here / "assets").wstring ());
    CHECK (platform::shell_path ("assets/./models/../sounds//") == (here / "assets" / "sounds").wstring ());

    const fs::path spaced = fs::temp_directory_path () / L"My games \u00e1 & co" / L"\u00f1 (1).png";
    CHECK (platform::shell_path (spaced) == fs::path(spaced).make_preferred ().wstring ());
    CHECK (platform::shell_path (spaced).find (L'/') == std::wstring::npos);

    CHECK (platform::shell_path ("C:/") == L"C:\\");
    CHECK (platform::shell_path ({}).empty ());
}
