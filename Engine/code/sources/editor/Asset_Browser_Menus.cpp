// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

// The part of Asset_Browser that has the menus, the dialogs and what they do with the files.

#include "Asset_Browser.hpp"

#include "Widgets.hpp"
#include "core/Log.hpp"
#include "core/Platform.hpp"
#include "core/Project.hpp"
#include "editor/Actions.hpp"
#include "renderer/Material.hpp"
#include "resources/Asset_Paths.hpp"
#include "resources/Resource_Manager.hpp"
#include "scene/Scene.hpp"
#include "systems/Debug_UI_System.hpp"

#include <algorithm>
#include <cstdio>
#include <exception>
#include <fstream>
#include <filesystem>
#include <memory>
#include <set>
#include <system_error>

namespace engine
{

    namespace
    {

        namespace fs = std::filesystem;

        /// The folders whose name says what is inside, and the root.
        bool is_fixed (const std::string & path) { return path.empty () || path == "scenes" || path == "prefabs" || path == "animations" || path == "shaders"; }

        bool is_at (const std::string & path, const std::string & folder) { return path == folder || path.starts_with (folder + "/"); }

        /// The messages of the engine start with who says them.
        std::string without_prefix (const std::string & text) { return text.starts_with ("Assets: ") ? text.substr (8) : text; }

        std::string count_of (std::size_t count, const char * one, const char * several) { return std::to_string (count) + " " + (count == 1 ? one : several); }

        /// A list that does not make a dialog taller than the screen.
        void draw_names (const std::vector< std::string > & names)
        {
            constexpr std::size_t most = 8;

            for (std::size_t i = 0; i < std::min (names.size (), most); ++i) ImGui::BulletText ("%s", names[i].c_str ());

            if (names.size () > most) ImGui::TextDisabled ("and %d more", int(names.size () - most));
        }

        void center_next_window () { ImGui::SetNextWindowPos (ImGui::GetMainViewport ()->GetCenter (), ImGuiCond_Appearing, { 0.5f, 0.5f }); }

        const std::vector< std::string > & added_extensions ()
        {
            static const std::vector< std::string > list { ".png", ".jpg", ".jpeg", ".tga", ".bmp", ".obj", ".glb", ".gltf", ".wav", ".ttf", ".otf", ".json", ".vert", ".frag", ".lua" };
            return list;
        }

    }

    // ------------------------------------------------------------------------
    // Favourites and sorting

    std::vector< std::string > & Asset_Browser::favourites ()
    {
        std::error_code error;

        return workspace.get_preferences ().favourite_folders[platform::to_utf8 (fs::current_path (error))];
    }

    bool Asset_Browser::is_favourite (const std::string & path) { return std::ranges::find (favourites (), path) != favourites ().end (); }

    void Asset_Browser::flip_favourite (const std::string & path)
    {
        std::vector< std::string > & list = favourites ();

        if (!std::erase (list, path)) list.push_back (path);

        workspace.change_preferences ();
    }

    void Asset_Browser::toggle_favourite () { flip_favourite (folder ()); }

    void Asset_Browser::show_in_windows () { platform::show_folder (platform::from_utf8 (get_root () + folder ())); }

    void Asset_Browser::set_sort (const std::string & sort, bool backwards)
    {
        workspace.get_preferences ().asset_sort           = sort;
        workspace.get_preferences ().asset_sort_backwards = backwards;
        workspace.change_preferences ();
    }

    // ------------------------------------------------------------------------
    // Menus

    void Asset_Browser::draw_sort_menu ()
    {
        const Preferences & preferences = workspace.get_preferences ();

        const std::string sort      = preferences.asset_sort;
        const bool        backwards = preferences.asset_sort_backwards;

        static constexpr struct { const char * id, * name; Icon icon; Tint tint; } options[] =
        {
            { "name", "Name", Icon::text,  Tint::blue   },
            { "type", "Type", Icon::tag,   Tint::violet },
            { "date", "Date", Icon::redo,  Tint::green  },
            { "size", "Size", Icon::scale, Tint::orange },
        };

        for (const auto & option : options)
        {
            if (ui::menu_item (option.icon, option.tint, option.name, nullptr, sort == option.id)) set_sort (option.id, backwards);
        }

        ImGui::Separator ();

        if (ui::menu_item (Icon::undo, Tint::teal, "Reverse order", nullptr, backwards)) set_sort (sort, !backwards);
    }

    void Asset_Browser::draw_add_menu ()
    {
        if (ui::menu_item (Icon::folder,   Tint::yellow, "New folder"))     new_folder   ();
        if (ui::menu_item (Icon::material, Tint::pink,   "New material"))   new_material ();
        if (ui::menu_item (Icon::scene,    Tint::orange, "New scene"))      new_scene    ();
        if (ui::menu_item (Icon::script,   Tint::red,    "New script"))     new_script   ();

        ImGui::Separator ();

        if (ui::menu_item (Icon::plus, Tint::green, "Add files..."))                                   add_files ();
        if (ui::menu_item (Icon::copy, Tint::teal,  "Paste", "Ctrl+V", false, !clipboard.empty ())) paste ();
    }

    void Asset_Browser::draw_folder_menu (std::string path, bool of_space)
    {
        const Item item { path, Asset_Type::other, true };

        const auto keys = [this] (const char * id, const char * fallback)
        {
            const std::string own = services.actions.get_keys (id);
            return own.empty () ? std::string(fallback) : own;
        };

        ImGui::TextDisabled ("%s", path.empty () ? "assets" : path.c_str ());

        const bool is_here = path == folder () && !is_flat ();

        if (!is_here)
        {
            if (ui::menu_item (Icon::assets, Tint::yellow, "Open")) go (path);
        }
        else
        {
            if (ui::menu_item (Icon::left,  Tint::blue, "Back",    keys ("assets.back",    "Alt+Left" ).c_str (), false, history.can_go_back ()))    go_back ();
            if (ui::menu_item (Icon::right, Tint::blue, "Forward", keys ("assets.forward", "Alt+Right").c_str (), false, history.can_go_forward ())) go_forward ();
            if (ui::menu_item (Icon::up,    Tint::blue, "Up",      keys ("assets.up",      "Alt+Up"   ).c_str (), false, !path.empty ()))           go_up ();
        }

        ImGui::Separator ();

        if (ui::begin_menu (Icon::plus, Tint::green, "New"))
        {
            if (ui::menu_item (Icon::folder,   Tint::yellow, "Folder"))   ask_name (Name_Question::Purpose::new_folder, path);
            if (ui::menu_item (Icon::material, Tint::pink,   "Material")) ask_name (Name_Question::Purpose::new_material, path);
            if (ui::menu_item (Icon::scene,    Tint::orange, "Scene"))    ask_name (Name_Question::Purpose::new_scene, path);
            if (ui::menu_item (Icon::script,   Tint::red,    "Script"))   ask_name (Name_Question::Purpose::new_script, path);
            ImGui::EndMenu ();
        }

        if (ui::menu_item (Icon::plus, Tint::green, "Add files...")) { go (path); add_files (); }

        if (ui::menu_item (Icon::copy, Tint::teal, "Paste", "Ctrl+V", false, !clipboard.empty ())) start_transfer (clipboard, path, clipboard_cuts);

        ImGui::Separator ();

        if (ui::begin_menu (Icon::list, Tint::teal, "Sort by"))
        {
            draw_sort_menu ();
            ImGui::EndMenu ();
        }

        if (ui::menu_item (Icon::star,   Tint::yellow, is_favourite (path) ? "Remove from favourites" : "Add to favourites")) flip_favourite (path);
        if (ui::menu_item (Icon::folder, Tint::teal,   "Show in Windows")) platform::show_folder (platform::from_utf8 (get_root () + path));
        if (ui::menu_item (Icon::redo,   Tint::blue,   "Refresh"))         refresh ();

        // On the empty space nothing takes away the folder that is open: that is for its row and its cell.
        if (path.empty () || of_space) return;

        ImGui::Separator ();

        if (ui::menu_item (Icon::pencil, Tint::orange, "Cut",  "Ctrl+X", false, !is_fixed (path))) { clipboard = { item }; clipboard_cuts = true;  }
        if (ui::menu_item (Icon::copy,   Tint::teal,   "Copy", "Ctrl+C"))                          { clipboard = { item }; clipboard_cuts = false; }

        if (ui::menu_item (Icon::copy, Tint::blue, "Duplicate", "Ctrl+D")) { chosen = { item }; duplicate (); }

        if (ui::menu_item (Icon::pencil, Tint::violet, "Rename", nullptr, false, !is_fixed (path))) ask_name (Name_Question::Purpose::rename, parent_of (path), item);

        if (ui::menu_item (Icon::copy,  Tint::blue, "Copy its path")) ImGui::SetClipboardText (path.c_str ());
        if (ui::menu_item (Icon::trash, Tint::red,  "Delete", "Del", false, !is_fixed (path))) start_removal ({ item });
    }

    void Asset_Browser::draw_item_menu (const Item & item)
    {
        const Asset asset { item.path, item.type };

        const char * const action = item.type == Asset_Type::scene ? "Open" : item.type == Asset_Type::sound ? "Play" : item.type == Asset_Type::model || item.type == Asset_Type::prefab ? "Place in the scene" : item.type == Asset_Type::texture ? "Place in the interface" : item.type == Asset_Type::material ? "Edit" : item.type == Asset_Type::shader || item.type == Asset_Type::script ? "Edit code" : nullptr;

        ImGui::TextDisabled ("%s", item.path.c_str ());

        const bool edits = item.is_material () || item.type == Asset_Type::shader || item.type == Asset_Type::script;

        if (action && ui::menu_item (edits ? Icon::pencil : Icon::play, Tint::green, action)) activate (asset);
        if (ui::menu_item (Icon::inspector, Tint::pink, "Show in the inspector")) { select (asset); workspace.focus (Workspace::Panel::inspector); }

        const bool is_material = item.is_material ();

        if (!is_material && is_flat () && ui::menu_item (Icon::assets, Tint::yellow, "Show in its folder"))
        {
            go (parent_of (item.path));
            chosen = { item };
        }

        ImGui::Separator ();

        const bool is_shader = item.type == Asset_Type::shader;      // found by its name

        if (!is_material)
        {
            if (ui::menu_item (Icon::pencil, Tint::orange, "Cut",  "Ctrl+X", false, !is_shader)) { clipboard = { item }; clipboard_cuts = true;  }
            if (ui::menu_item (Icon::copy,   Tint::teal,   "Copy", "Ctrl+C"))                    { clipboard = { item }; clipboard_cuts = false; }
        }

        if (ui::menu_item (Icon::copy, Tint::blue, "Duplicate", "Ctrl+D")) { chosen = { item }; duplicate (); }

        if (ui::menu_item (Icon::pencil, Tint::violet, "Rename", nullptr, false, !is_shader)) ask_name (Name_Question::Purpose::rename, parent_of (item.path), item);

        if (ui::menu_item (Icon::copy, Tint::blue, "Copy its path")) ImGui::SetClipboardText (item.path.c_str ());

        if (is_material)
        {
            ImGui::Separator ();
            if (ui::menu_item (Icon::trash, Tint::red, "Delete...", "Del")) start_removal ({ item });
            return;
        }

        if (ui::menu_item (Icon::folder, Tint::teal, "Show in Windows")) platform::show_file (platform::from_utf8 (get_root () + item.path));

        ImGui::Separator ();

        if (ui::menu_item (Icon::trash, Tint::red, "Delete", "Del")) start_removal ({ item });
    }

    void Asset_Browser::draw_chosen_menu ()
    {
        ImGui::TextDisabled ("%d chosen", int(chosen.size ()));

        if (ui::menu_item (Icon::pencil, Tint::orange, "Cut",       "Ctrl+X")) cut ();
        if (ui::menu_item (Icon::copy,   Tint::teal,   "Copy",      "Ctrl+C")) copy ();
        if (ui::menu_item (Icon::copy,   Tint::blue,   "Duplicate", "Ctrl+D")) duplicate ();

        ImGui::Separator ();

        if (ui::menu_item (Icon::trash, Tint::red, "Delete", "Del")) remove ();
    }

    // ------------------------------------------------------------------------
    // What the menus and the keys do

    void Asset_Browser::cut ()
    {
        std::vector< Item > items;

        for (const Item & item : chosen) if (!item.is_material () && !(item.is_folder && is_fixed (item.path))) items.push_back (item);

        if (items.size () < chosen.size ()) log_warning ("Assets: materials and the folders scenes, prefabs and shaders cannot be cut");

        if (items.empty ()) return;

        clipboard      = std::move(items);
        clipboard_cuts = true;
    }

    void Asset_Browser::copy ()
    {
        std::vector< Item > items;

        for (const Item & item : chosen) if (!item.is_material ()) items.push_back (item);

        if (items.empty ()) { log_warning ("Assets: a material is not a file; use Duplicate"); return; }

        clipboard      = std::move(items);
        clipboard_cuts = false;
    }

    void Asset_Browser::paste ()
    {
        if (!clipboard.empty ()) start_transfer (clipboard, folder (), clipboard_cuts);
    }

    void Asset_Browser::duplicate ()
    {
        if (!can_change ()) return;

        std::vector< Item > made;

        for (const Item & item : without_nested (chosen))
        {
            if (item.is_material ())
            {
                auto material = std::make_shared< Material >(*services.resources.material (item.path));

                std::string name = item.path + " 2";
                for (int i = 3; std::ranges::find (material_list, name) != material_list.end (); ++i) name = item.path + " " + std::to_string (i);

                services.resources.add_material (name, material);
                material_list.push_back (name);
                services.editor.mark_changed ();

                made.push_back ({ name, Asset_Type::material, false });
                continue;
            }

            if (item.is_folder && is_fixed (item.path)) { log_warning ("Assets: %s is only one", item.path.c_str ()); continue; }

            const std::string parent = parent_of (item.path);
            const Copy_Plan   plan   = plan_copy (get_root (), { platform::from_utf8 (get_root () + item.path) }, parent);

            const std::vector< std::string > paths = run_copy (get_root (), plan, On_Conflict::keep_both, {});

            for (const std::string & problem : plan.problems) log_warning ("Assets: %s", problem.c_str ());

            // What is new and is a cell of the same folder.
            std::string top = !plan.folders.empty () ? plan.folders.front () : paths.empty () ? std::string{} : paths.front ();

            while (!top.empty () && parent_of (top) != parent) top = parent_of (top);

            if (top.empty ()) continue;

            std::error_code error;
            const bool      is_folder = fs::is_directory (platform::from_utf8 (get_root () + top), error);      // also the one of a .gltf

            made.push_back ({ top, is_folder ? Asset_Type::other : asset_type_of (top), is_folder });
        }

        scan_soon ();

        if (!made.empty ()) chosen = std::move(made);
    }

    void Asset_Browser::remove ()
    {
        if (!chosen.empty ()) start_removal (chosen);
    }

    void Asset_Browser::new_folder   () { ask_name (Name_Question::Purpose::new_folder,   folder ()); }
    void Asset_Browser::new_scene    () { ask_name (Name_Question::Purpose::new_scene,    folder ()); }
    void Asset_Browser::new_material () { ask_name (Name_Question::Purpose::new_material, folder ()); }
    void Asset_Browser::new_script   () { ask_name (Name_Question::Purpose::new_script,   folder ()); }

    void Asset_Browser::add_files ()
    {
        if (can_change ()) wants_files = true;             // the window of Windows opens when the menu is closed
    }

    void Asset_Browser::drop_files (std::vector< std::string > files, const glm::vec2 & point)
    {
        std::string target = folder ();

        // Only if the panel was on the screen: its folders are where they were drawn.
        if (ImGui::GetFrameCount () - drawn_frame <= 1)
        {
            for (const Folder_Place & place : places)
            {
                if (point.x >= place.from.x && point.y >= place.from.y && point.x < place.to.x && point.y < place.to.y) target = place.path;
            }
        }

        if (dropped) dropped->first.insert (dropped->first.end (), files.begin (), files.end ());
        else dropped = { std::move(files), target };
    }

    std::vector< Asset_Browser::Item > Asset_Browser::without_nested (const std::vector< Item > & items) const
    {
        std::vector< Item > kept;

        for (const Item & item : items)
        {
            const bool is_inside = !item.is_material () && std::ranges::any_of (items, [&] (const Item & other)
            {
                return other.is_folder && item.path.starts_with (other.path + "/");
            });

            if (!is_inside) kept.push_back (item);
        }

        return kept;
    }

    void Asset_Browser::start_transfer (const std::vector< Item > & items, const std::string & target, bool moves)
    {
        if (!can_change () || transfer) return;

        Transfer made;

        if (moves)
        {
            std::set< std::string > taken;
            std::error_code         error;

            for (const Item & item : without_nested (items))
            {
                if (item.is_material ()) continue;

                const std::string to = join_path (target, file_of (item.path));

                if (to == item.path) continue;

                // The rest of the reasons, as if the name were free.
                std::string problem = services.resources.get_paths ().find_problem (item.path, find_free_path (get_root (), to, taken));

                if (item.is_folder && is_fixed (item.path)) problem = "the folder " + item.path + " needs that name";
                if (item.is_folder && is_at (target, item.path)) problem = file_of (item.path) + ": a folder cannot be inside itself";

                if (!problem.empty ()) { made.problems.push_back (without_prefix (problem)); continue; }

                if (fs::exists (platform::from_utf8 (get_root () + to), error) || taken.contains (to)) made.conflicts.push_back (file_of (to));

                taken.insert (to);
                made.moves.emplace_back (item.path, to);
            }
        }
        else
        {
            std::vector< fs::path > sources;

            for (const Item & item : without_nested (items)) if (!item.is_material ()) sources.push_back (platform::from_utf8 (get_root () + item.path));

            made.copy     = plan_copy (get_root (), sources, target);
            made.problems = made.copy->problems;

            for (const Copy_Plan::Item & item : made.copy->items) if (item.exists) made.conflicts.push_back (item.to);
        }

        transfer = std::move(made);

        if (transfer->conflicts.empty () && transfer->problems.empty ()) finish_transfer (On_Conflict::keep_both);
        else next_popup = "Files";
    }

    void Asset_Browser::start_adding (std::vector< std::string > files, const std::string & target)
    {
        if (files.empty () || !can_change ()) return;

        if (transfer) { log_warning ("Assets: answer the question first, and drop the files again"); return; }

        std::vector< fs::path > sources;
        for (const std::string & file : files) sources.push_back (platform::from_utf8 (file));

        Transfer made;

        made.copy     = plan_copy (get_root (), sources, target);
        made.problems = made.copy->problems;
        made.sources  = std::move(files);

        for (const Copy_Plan::Item & item : made.copy->items) if (item.exists) made.conflicts.push_back (item.to);

        transfer = std::move(made);

        if (transfer->conflicts.empty () && transfer->problems.empty ()) finish_transfer (On_Conflict::keep_both);
        else next_popup = "Files";
    }

    void Asset_Browser::finish_transfer (On_Conflict answer)
    {
        const Transfer work = std::move(*transfer);
        transfer.reset ();

        if (!can_change ()) return;

        for (const std::string & problem : work.problems) log_warning ("Assets: %s", problem.c_str ());

        std::error_code error;
        bool            is_stale = false;                  // a model or a sound was replaced

        const auto is_kept_in_memory = [] (const std::string & path)
        {
            const Asset_Type type = asset_type_of (path);
            return type == Asset_Type::model || type == Asset_Type::sound;
        };

        if (work.copy)
        {
            const std::string root = get_root ();

            const std::vector< std::string > made = run_copy (root, *work.copy, answer, [this, &root] (const fs::path & file)
            {
                return services.resources.remove_file (platform::to_utf8 (file).substr (root.size ()));
            });

            scan_soon ();

            std::vector< Item > fresh;

            for (const std::string & path : made)
            {
                if (parent_of (path) == folder ()) fresh.push_back ({ path, asset_type_of (path), false });
            }

            if (!fresh.empty ()) chosen = std::move(fresh);

            if (answer == On_Conflict::replace)
            {
                for (const std::string & path : work.conflicts) is_stale |= is_kept_in_memory (path);
            }

            if (!made.empty ())
            {
                std::string done = count_of (made.size (), "file", "files") + " added";

                if (answer == On_Conflict::replace && !work.conflicts.empty ()) done += ", " + std::to_string (work.conflicts.size ()) + " replaced";

                log_info ("Assets: %s", done.c_str ());
                workspace.notify (Icon::plus, Tint::green, done);
            }

            for (const std::string & source : work.sources)
            {
                fs::path material = platform::from_utf8 (source);

                if (material.extension () != ".obj" && material.extension () != ".OBJ") continue;

                if (fs::exists (material.replace_extension (".mtl"), error))
                {
                    log_info ("Assets: the .mtl is not used: materials are made in the engine, and textures are added apart");
                    break;
                }
            }
        }
        else
        {
            Editor::Moves           moves;
            std::set< std::string > taken;
            std::size_t             replaced = 0;

            for (auto [from, to] : work.moves)
            {
                const fs::path source = platform::from_utf8 (get_root () + from), destination = platform::from_utf8 (get_root () + to);

                const bool exists = taken.contains (to) || (fs::exists (destination, error) && !fs::equivalent (source, destination, error));

                if (exists)
                {
                    if (answer == On_Conflict::keep_both) to = find_free_path (get_root (), to, taken);
                    else if (answer != On_Conflict::replace) continue;
                    else
                    {
                        const bool is_folder = fs::is_directory (destination, error) || fs::is_directory (source, error);

                        if (is_folder || taken.contains (to) || to == services.scene.get_path ())
                        {
                            log_warning ("Assets: %s cannot be replaced: a folder or the open scene. Keep both instead", to.c_str ());
                            continue;
                        }

                        if (!services.resources.remove_file (to)) { log_error ("Assets: cannot replace %s", to.c_str ()); continue; }

                        is_stale |= is_kept_in_memory (to);
                        ++replaced;
                    }
                }

                taken.insert (to);
                moves.emplace_back (from, to);
            }

            services.editor.move_assets (std::move(moves), [this] (const Editor::Moves & done) { follow (done); });

            if (replaced) workspace.notify (Icon::copy, Tint::orange, count_of (replaced, "file", "files") + " replaced");

            // What was cut is pasted once.
            if (clipboard_cuts) { clipboard.clear (); clipboard_cuts = false; }
        }

        if (is_stale) log_warning ("Assets: a model or a sound that was replaced is seen after opening the project again");
    }

    void Asset_Browser::follow (const Editor::Moves & done)
    {
        for (const auto & [from, to] : done)
        {
            services.project.first_scene = follow_move (services.project.first_scene, from, to);
            history.follow (from, to);

            if (selected) selected->path = follow_move (selected->path, from, to);

            for (Item & item : chosen) if (!item.is_material ()) item.path = follow_move (item.path, from, to);

            for (std::string & path : favourites ()) if (const std::string moved = follow_move (path, from, to); moved != path)
            {
                path = moved;
                workspace.change_preferences ();
            }
        }

        // Loading the scene again dropped what the inspector was showing.
        if (selected && services.debug_ui.get_selection ().empty ()) selections = services.debug_ui.get_selection_count ();

        users_of.clear ();
        scan_soon ();
    }

    void Asset_Browser::start_removal (std::vector< Item > items)
    {
        if (!can_change ()) return;

        // Materials are not files: something else takes their place, and a dialog of their own asks which.
        if (std::ranges::all_of (items, [] (const Item & item) { return item.is_material (); }))
        {
            std::vector< std::string > names;
            for (const Item & item : items) names.push_back (item.path);

            workspace.ask_material_removal (std::move(names));
            return;
        }

        Removal made;

        const std::string scene = services.scene.get_path ();

        for (const Item & item : without_nested (items))
        {
            if (item.is_material ())                         made.refused.push_back (item.path + ": delete materials on their own");
            else if (item.is_folder && is_fixed (item.path)) made.refused.push_back (item.path + ": the engine needs that folder");
            else if (!scene.empty () && is_at (scene, item.path)) made.refused.push_back (item.path + ": the open scene is there");
            else made.items.push_back (item);
        }

        const auto is_going = [&] (const std::string & path)
        {
            return std::ranges::any_of (made.items, [&] (const Item & item) { return is_at (path, item.path); });
        };

        for (const Item & item : made.items)
        {
            if (item.is_folder) made.files += std::size_t(std::ranges::count_if (entries, [&] (const Asset_Entry & entry) { return !entry.is_folder && entry.path.starts_with (item.path + "/"); }));
            else ++made.files;

            for (const std::string & user : services.resources.get_paths ().find_users (item.path))
            {
                if (!is_going (user) && std::ranges::find (made.users, user) == made.users.end ()) made.users.push_back (user);
            }

            if (item.is_folder || !item.path.ends_with (".gltf")) continue;

            try
            {
                const std::string parent = parent_of (item.path);

                std::set< std::string > others;              // what the other .gltf of the folder name

                for (const Asset_Entry & entry : entries)
                {
                    if (entry.is_folder || parent_of (entry.path) != parent || !entry.path.ends_with (".gltf") || is_going (entry.path)) continue;

                    for (const std::string & name : find_companions (platform::from_utf8 (get_root () + entry.path))) others.insert (name);
                }

                std::error_code error;

                for (const std::string & name : find_companions (platform::from_utf8 (get_root () + item.path)))
                {
                    const std::string path = join_path (parent, name);

                    if (!others.contains (name) && !is_going (path) && fs::is_regular_file (platform::from_utf8 (get_root () + path), error)) made.only_its.push_back (path);
                }
            }
            catch (const std::exception & exception)
            {
                log_warning ("Assets: %s: %s", item.path.c_str (), exception.what ());
            }
        }

        removal    = std::move(made);
        next_popup = "Delete";
    }

    void Asset_Browser::finish_removal ()
    {
        if (!can_change ()) return;

        std::size_t gone = 0;

        const auto recycle = [&] (const std::string & path)
        {
            if (services.resources.remove_file (path)) ++gone;
            else log_error ("Assets: cannot delete %s", path.c_str ());
        };

        for (const Item & item : removal->items) recycle (item.path);

        if (removal->with_its) for (const std::string & path : removal->only_its) recycle (path);

        if (gone)
        {
            const std::string done = count_of (gone, "item", "items") + " sent to the recycle bin";

            log_info ("Assets: %s", done.c_str ());
            workspace.notify (Icon::trash, Tint::orange, done);
        }

        chosen.clear ();
        anchor.reset ();
        users_of.clear ();
        scan_soon ();
    }

    // ------------------------------------------------------------------------
    // Dialogs

    void Asset_Browser::ask_name (Name_Question::Purpose purpose, const std::string & where, const Item & target)
    {
        if (!can_change ()) return;

        question   = Name_Question{ purpose, where, target };
        next_popup = "Name";
        new_name[0] = 0;

        // A new material is a copy of the one that is chosen.
        if (purpose == Name_Question::Purpose::new_material && chosen.size () == 1 && chosen.front ().is_material ()) question->target = chosen.front ();

        if (purpose == Name_Question::Purpose::rename)
        {
            const std::string name = target.is_folder ? file_of (target.path) : Asset{ target.path, target.type }.get_name ();

            std::snprintf (new_name, sizeof(new_name), "%s", name.c_str ());
        }
    }

    std::string Asset_Browser::find_answer_problem () const
    {
        using Purpose = Name_Question::Purpose;

        if (const std::string problem = find_name_problem (new_name); !problem.empty ()) return problem;

        const bool is_rename = question->purpose == Purpose::rename;

        if (question->purpose == Purpose::new_material || (is_rename && question->target.is_material ()))
        {
            const bool is_itself = is_rename && question->target.path == new_name;
            const bool is_taken  = std::ranges::find (material_list, std::string(new_name)) != material_list.end ();

            return is_taken && !is_itself ? "There is already a material with that name" : "";
        }

        std::string where = question->folder, name = new_name;

        if (question->purpose == Purpose::new_scene)
        {
            if (where != "scenes" && !where.starts_with ("scenes/")) where = "scenes";
            name += ".json";
        }

        if (question->purpose == Purpose::new_script)
        {
            if (where != "scripts" && !where.starts_with ("scripts/")) where = "scripts";
            name += ".lua";
        }

        const Item & target = question->target;

        if (is_rename && !target.is_folder) name += target.path.substr (target.path.find_last_of ('.'));

        const std::string path = join_path (where, name);
        std::error_code   error;

        const fs::path destination = platform::from_utf8 (get_root () + path);

        if (!is_rename) return fs::exists (destination, error) ? "There is already one with that name" : "";

        if (path == target.path) return {};

        return without_prefix (services.resources.get_paths ().find_problem (target.path, path));
    }

    void Asset_Browser::answer_name ()
    {
        using Purpose = Name_Question::Purpose;

        const Name_Question asked = *question;
        const std::string   name  = new_name;

        if (!can_change ()) return;

        std::error_code error;

        switch (asked.purpose)
        {
            case Purpose::new_folder:
            {
                const std::string path = join_path (asked.folder, name);

                fs::create_directory (platform::from_utf8 (get_root () + path), error);

                if (error) { log_error ("Assets: cannot make the folder: %s", error.message ().c_str ()); return; }

                go (asked.folder);
                chosen = { { path, Asset_Type::other, true } };
                break;
            }

            case Purpose::new_scene:
            {
                const bool        is_for_scenes = asked.folder == "scenes" || asked.folder.starts_with ("scenes/");
                const std::string where         = is_for_scenes ? asked.folder : "scenes";
                const std::string path          = where + "/" + name + ".json";

                if (!services.editor.create_scene_file (path)) { log_error ("Assets: cannot make %s", path.c_str ()); return; }

                next_scan = 0.0;
                entries   = list_entries (get_root ());
                go (where);
                chosen = { { path, Asset_Type::scene, false } };

                workspace.open_scene (path);
                break;
            }

            case Purpose::new_script:
            {
                const bool        is_for_scripts = asked.folder == "scripts" || asked.folder.starts_with ("scripts/");
                const std::string where          = is_for_scripts ? asked.folder : "scripts";
                const std::string path           = where + "/" + name + ".lua";

                fs::create_directories (platform::from_utf8 (get_root () + where), error);

                std::ofstream file (platform::from_utf8 (get_root () + path), std::ios::binary);

                file << make_script_text (name);
                file.close ();

                if (!file) { log_error ("Assets: cannot make %s", path.c_str ()); return; }

                next_scan = 0.0;
                entries   = list_entries (get_root ());
                go (where);
                chosen = { { path, Asset_Type::script, false } };
                break;
            }

            case Purpose::new_material:
            {
                Resource_Manager & resources = services.resources;

                auto material = asked.target.is_material () ? std::make_shared< Material >(*resources.material (asked.target.path)) : std::make_shared< Material >();
                if (!material->shader) material->shader = resources.shader ("lit");

                resources.add_material (name, material);
                material_list = resources.material_names ();

                // Where it can be seen.
                if (!(shown == Asset_Type::material || everything)) go ("");

                select ({ name, Asset_Type::material });
                services.editor.mark_changed ();
                break;
            }

            case Purpose::rename:
            {
                const Item & target = asked.target;

                if (target.is_material ())
                {
                    if (name != target.path) services.editor.rename_material (target.path, name, [this, name] { select ({ name, Asset_Type::material }); });
                    break;
                }

                const std::string extension = target.is_folder ? "" : target.path.substr (target.path.find_last_of ('.'));
                const std::string path      = join_path (parent_of (target.path), name + extension);

                services.editor.move_assets ({ { target.path, path } }, [this] (const Editor::Moves & done) { follow (done); });
                break;
            }
        }

        scan_soon ();
    }

    void Asset_Browser::draw_name_popup ()
    {
        using Purpose = Name_Question::Purpose;

        if (!ImGui::BeginPopup ("Name")) return;

        if (!question) { ImGui::CloseCurrentPopup (); ImGui::EndPopup (); return; }

        const bool is_rename = question->purpose == Purpose::rename;

        const auto look = [&] () -> std::pair< Icon, Tint >
        {
            switch (question->purpose)
            {
                case Purpose::new_folder:   return { Icon::folder,   Tint::yellow };
                case Purpose::new_scene:    return { Icon::scene,    Tint::orange };
                case Purpose::new_material: return { Icon::material, Tint::pink   };
                case Purpose::new_script:   return { Icon::script,   Tint::red    };
                default:                    return { Icon::pencil,   Tint::violet };
            }
        } ();

        const std::string title = question->purpose == Purpose::new_folder   ? "New folder in " + (question->folder.empty () ? std::string("assets") : question->folder)
                                : question->purpose == Purpose::new_scene    ? std::string("New scene")
                                : question->purpose == Purpose::new_script   ? std::string("New script")
                                : question->purpose == Purpose::new_material ? (question->target.is_material () ? "A copy of " + question->target.path : std::string("New material, white"))
                                : "Rename " + file_of (question->target.path);

        ui::icon_text (look.first, look.second, title.c_str ());

        if (is_rename) ImGui::TextDisabled ("Everything that uses it is changed too.");

        if (ImGui::IsWindowAppearing ()) ImGui::SetKeyboardFocusHere ();

        ImGui::SetNextItemWidth (ui::em () * 14.f);
        const bool entered = ImGui::InputTextWithHint ("##name", "Name", new_name, sizeof(new_name), ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);

        const std::string problem = find_answer_problem ();

        // Enter leaves the field: without an answer it has to stay.
        if (entered && !problem.empty ()) ImGui::SetKeyboardFocusHere (-1);

        ImGui::SameLine      ();
        ImGui::BeginDisabled (!problem.empty ());
        const bool pressed = ui::big_button (is_rename ? "Rename" : "Create", is_rename ? Icon::pencil : Icon::plus, Tint::green);
        ImGui::EndDisabled   ();

        if (new_name[0] && !problem.empty ()) ImGui::TextColored (ui::color4 (Tint::orange), "%s", problem.c_str ());

        if ((entered || pressed) && problem.empty ())
        {
            answer_name ();
            question.reset ();
            ImGui::CloseCurrentPopup ();
        }

        ImGui::EndPopup ();
    }

    void Asset_Browser::draw_removal ()
    {
        // Only when there is something: a position that no window takes goes to the next one, and undocks it.
        if (!removal) return;

        center_next_window ();

        if (!ImGui::BeginPopupModal ("Delete", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;

        const bool is_empty = removal->items.empty ();
        bool       done     = false;

        if (!is_empty)
        {
            const std::string what = removal->items.size () == 1 ? removal->items.front ().path : count_of (removal->items.size (), "item", "items");

            ui::icon_text (Icon::trash, Tint::red, ("Delete " + what + "?").c_str ());

            const bool has_folder = std::ranges::any_of (removal->items, &Item::is_folder);

            if (has_folder) ImGui::Text ("%s inside.", count_of (removal->files, "file", "files").c_str ());

            ImGui::TextUnformatted ("It goes to the recycle bin: Undo does not bring it back.");

            if (!removal->users.empty ())
            {
                ImGui::Spacing ();
                ImGui::TextColored (ui::color4 (Tint::orange), "It is used in:");
                draw_names (removal->users);
            }

            if (!removal->only_its.empty ())
            {
                ImGui::Spacing ();
                ImGui::Checkbox ("Also the files that only it uses", &removal->with_its);
                draw_names (removal->only_its);
            }
        }

        if (!removal->refused.empty ())
        {
            ImGui::Spacing ();
            ImGui::TextColored (ui::color4 (Tint::yellow), "Stays:");
            draw_names (removal->refused);
        }

        ImGui::Spacing ();

        if (!is_empty)
        {
            if (ui::big_button ("Delete", Icon::trash, Tint::red)) { finish_removal (); done = true; }
            ImGui::SameLine ();
        }

        if (ui::big_button (is_empty ? "Close" : "Cancel", Icon::close, Tint::blue) || ImGui::IsKeyPressed (ImGuiKey_Escape, false)) done = true;

        if (done)
        {
            removal.reset ();
            ImGui::CloseCurrentPopup ();
        }

        ImGui::EndPopup ();
    }

    void Asset_Browser::draw_transfer ()
    {
        if (!transfer) return;

        center_next_window ();

        if (!ImGui::BeginPopupModal ("Files", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;

        const std::size_t conflicts = transfer->conflicts.size ();
        const bool        has_work  = transfer->copy ? !transfer->copy->items.empty () || !transfer->copy->folders.empty () : !transfer->moves.empty ();

        if (conflicts)
        {
            ui::icon_text (Icon::warning, Tint::orange, conflicts == 1 ? "1 name is already here" : (std::to_string (conflicts) + " names are already here").c_str ());
            draw_names (transfer->conflicts);
        }

        if (!transfer->problems.empty ())
        {
            if (conflicts) ImGui::Spacing ();
            ui::icon_text (Icon::info, Tint::yellow, "Left out:");
            draw_names (transfer->problems);
        }

        ImGui::Spacing ();

        std::optional< On_Conflict > answer;
        bool                         closed = false;

        if (conflicts)
        {
            if (ui::big_button ("Replace",   Icon::redo, Tint::orange)) answer = On_Conflict::replace;
            if (ImGui::IsItemHovered ()) ImGui::SetTooltip ("The old ones go to the recycle bin");
            ImGui::SameLine ();
            if (ui::big_button ("Keep both", Icon::copy, Tint::green))  answer = On_Conflict::keep_both;
            ImGui::SameLine ();
            if (ui::big_button ("Skip",      Icon::step, Tint::violet)) answer = On_Conflict::skip;
            ImGui::SameLine ();
        }
        else if (has_work)
        {
            if (ui::big_button ("Do the rest", Icon::plus, Tint::green)) answer = On_Conflict::keep_both;
            ImGui::SameLine ();
        }

        if (ui::big_button (has_work ? "Cancel" : "Close", Icon::close, Tint::blue) || ImGui::IsKeyPressed (ImGuiKey_Escape, false)) closed = true;

        if (answer) finish_transfer (*answer);

        if (closed)
        {
            for (const std::string & problem : transfer->problems) log_warning ("Assets: %s", problem.c_str ());
            transfer.reset ();
        }

        if (answer || closed) ImGui::CloseCurrentPopup ();

        ImGui::EndPopup ();
    }

    void Asset_Browser::draw_popups ()
    {
        if (dropped)
        {
            auto [files, target] = std::move(*dropped);
            dropped.reset ();
            start_adding (std::move(files), target);
        }

        if (std::exchange (wants_files, false))
        {
            std::vector< std::string > files;

            for (const fs::path & file : platform::pick_files ("Add files to the assets", "Files of the engine", added_extensions ())) files.push_back (platform::to_utf8 (file));

            start_adding (std::move(files), folder ());
        }

        if (next_popup) ImGui::OpenPopup (std::exchange (next_popup, nullptr));

        draw_name_popup ();
        draw_removal    ();
        draw_transfer   ();
    }

}
