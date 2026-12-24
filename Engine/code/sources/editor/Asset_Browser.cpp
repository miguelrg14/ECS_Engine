// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Asset_Browser.hpp"

#include "Asset_Drag.hpp"
#include "Hierarchy_View.hpp"
#include "Inspector_View.hpp"
#include "Look.hpp"
#include "Thumbnails.hpp"
#include "Widgets.hpp"
#include "audio/Audio.hpp"
#include "core/Log.hpp"
#include "core/Platform.hpp"
#include "editor/Actions.hpp"
#include "renderer/Material.hpp"
#include "renderer/Mesh.hpp"
#include "resources/Resource_Manager.hpp"
#include "systems/Debug_UI_System.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <exception>
#include <filesystem>
#include <set>

#include <imgui_internal.h>

namespace engine
{

    namespace
    {

        constexpr Asset_Type listed_types[] { Asset_Type::model, Asset_Type::material, Asset_Type::texture, Asset_Type::prefab,
                                              Asset_Type::scene, Asset_Type::sound,    Asset_Type::font,    Asset_Type::shader,
                                              Asset_Type::script, Asset_Type::animation };

        ImTextureRef picture_of (std::uint32_t texture) { return ImTextureRef(ImTextureID(texture)); }

        /// A line of the list at the left. Without a number if it is negative.
        bool row (Icon icon, Tint tint, const std::string & name, std::ptrdiff_t count, bool is_on, float indent = 0.f)
        {
            const ImVec2 corner = ImGui::GetCursorScreenPos ();
            const float  width  = ImGui::GetContentRegionAvail ().x, height = ui::em () * 1.75f;
            const float  left   = corner.x + indent;

            const bool pressed = ImGui::InvisibleButton (name.c_str (), { width, height });

            ImDrawList & list = *ImGui::GetWindowDrawList ();

            const ImVec2 end (corner.x + width, corner.y + height);

            if      (is_on)                  ui::draw_chosen_row (list, corner, end, tint, ui::em () * 0.4f);
            else if (ImGui::IsItemHovered ()) list.AddRectFilled (corner, end, ui::color (tint, 0.12f), ui::em () * 0.4f);

            const float text_y = corner.y + (height - ImGui::GetTextLineHeight ()) * 0.5f;

            ui::draw_icon (list, icon, { left + ui::em () * 0.4f, corner.y + ui::em () * 0.33f }, ui::em () * 1.1f, ui::color (tint));

            if (ImGui::IsItemHovered () && left + ui::em () * 1.9f + ImGui::CalcTextSize (name.c_str ()).x > corner.x + width) ImGui::SetTooltip ("%s", name.c_str ());

            list.PushClipRect (corner, { corner.x + width, corner.y + height }, true);
            list.AddText      ({ left + ui::em () * 1.9f, text_y }, ui::color (ui::theme ().text), name.c_str ());
            list.PopClipRect  ();

            if (count < 0) return pressed;

            const std::string number = std::to_string (count);
            const float at = corner.x + width - ImGui::CalcTextSize (number.c_str ()).x - ui::em () * 0.4f;

            // In a narrow column the name matters more than the number.
            if (at >= left + ui::em () * 2.4f + ImGui::CalcTextSize (name.c_str ()).x) list.AddText ({ at, text_y }, ui::color (ui::theme ().dim), number.c_str ());

            return pressed;
        }

        /// The title of a part of the list at the left.
        void heading (const char * text)
        {
            ImGui::Spacing ();
            ImGui::TextDisabled ("%s", text);
        }

        /// "texture" to "Textures".
        std::string plural (Asset_Type type) { return to_label (to_text (type)) + "s"; }

        std::string to_small (std::string text)
        {
            for (char & c : text) if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
            return text;
        }

        std::string size_text (std::uintmax_t bytes)
        {
            char text[32];

            if      (bytes < 1024)        ImFormatString (text, sizeof(text), "%d B",    int(bytes));
            else if (bytes < 1024 * 1024) ImFormatString (text, sizeof(text), "%.1f KB", double(bytes) / 1024.0);
            else                          ImFormatString (text, sizeof(text), "%.1f MB", double(bytes) / (1024.0 * 1024.0));

            return text;
        }

    }

    bool Asset_Browser::has_selected () const { return selected && selections == services.debug_ui.get_selection_count (); }

    void Asset_Browser::select (const Asset & asset)
    {
        users_of.clear ();
        selected   = asset;
        selections = services.debug_ui.get_selection_count ();
        chosen     = { { asset.path, asset.type, false } };
        anchor     = chosen.front ();
    }

    bool Asset_Browser::is_focused () const { return focused && ImGui::GetFrameCount () - drawn_frame <= 1; }

    bool Asset_Browser::is_chosen (const Item & item) const { return std::ranges::find (chosen, item) != chosen.end (); }

    bool Asset_Browser::can_change () const
    {
        if (services.editor.get_mode () == Editor::Mode::editing) return true;

        log_warning ("Assets: stop the game first");
        return false;
    }

    std::string Asset_Browser::get_root () const { return services.resources.get_root (); }

    void Asset_Browser::folder_changed ()
    {
        chosen.clear ();
        anchor.reset ();
    }

    void Asset_Browser::go (const std::string & path)
    {
        history.visit (path);

        shown.reset ();
        everything = false;
        filter[0]  = 0;

        folder_changed ();
    }

    void Asset_Browser::go_back    () { if (history.can_go_back ())    { history.go_back ();    folder_changed (); } }
    void Asset_Browser::go_forward () { if (history.can_go_forward ()) { history.go_forward (); folder_changed (); } }
    void Asset_Browser::go_up      () { if (!folder ().empty ())       go (parent_of (folder ())); }

    void Asset_Browser::refresh () { scan_soon (); }

    void Asset_Browser::scan ()
    {
        // Files appear and disappear while the program runs.
        const bool is_new = ImGui::GetTime () >= next_scan;

        if (is_new)
        {
            entries   = list_entries (get_root ());
            next_scan = ImGui::GetTime () + 1.0;
        }

        material_list = services.resources.material_names ();

        // What appears shines, whoever made it: the editor, a copy or another program.

        std::unordered_set< std::uint64_t > now;

        for (const Asset_Entry & entry : entries      ) now.insert (ui::pulse_id (entry.path));
        for (const std::string & name  : material_list) now.insert (ui::pulse_id (name));

        if (!known.empty ()) for (const std::uint64_t id : now) if (!known.contains (id)) ui::pulse (id);

        known = std::move(now);

        const auto has_folder = [this] (const std::string & path)
        {
            return std::ranges::any_of (entries, [&] (const Asset_Entry & entry) { return entry.is_folder && entry.path == path; });
        };

        const std::string before = folder ();

        history.keep (has_folder);

        if (folder () != before) folder_changed ();

        const auto is_gone = [&] (const Item & item)
        {
            if (item.is_material ()) return std::ranges::find (material_list, item.path) == material_list.end ();

            return std::ranges::none_of (entries, [&] (const Asset_Entry & entry) { return entry.path == item.path && entry.is_folder == item.is_folder; });
        };

        // Only with a list that is new: a file that has just been made is not in an old one.
        if (!is_new) return;

        std::erase_if (chosen,    is_gone);
        std::erase_if (clipboard, is_gone);

        if (selected && is_gone ({ selected->path, selected->type, false })) selected.reset ();
    }

    void Asset_Browser::draw (bool & open)
    {
        if (!ui::begin_panel ("Assets", Icon::assets, Tint::blue, &open)) { ui::end_panel (); return; }

        // A menu takes the focus, and what it says is for the one that had it.
        if (!ImGui::IsPopupOpen (nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) focused = ImGui::IsWindowFocused (ImGuiFocusedFlags_RootAndChildWindows);

        drawn_frame = ImGui::GetFrameCount ();
        places.clear ();

        scan        ();
        handle_keys ();

        // In a narrow window the column gives room to the files.
        const float column = std::clamp (ImGui::GetContentRegionAvail ().x * 0.3f, ui::em () * 5.f, ui::em () * 9.4f);

        ImGui::BeginChild ("left", { column, 0.f }, ImGuiChildFlags_NavFlattened);
        draw_left ();
        ImGui::EndChild ();

        ImGui::SameLine ();

        ImGui::BeginChild ("content", { 0.f, 0.f }, ImGuiChildFlags_NavFlattened);
        draw_bar  ();
        draw_grid ();
        ImGui::EndChild ();

        draw_popups ();

        ui::end_panel ();
    }

    void Asset_Browser::handle_keys ()
    {
        const ImGuiIO & io = ImGui::GetIO ();

        if (ImGui::IsPopupOpen (nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel) || io.WantTextInput) return;

        // The two buttons at the side of the mouse.
        if (ImGui::IsWindowHovered (ImGuiHoveredFlags_ChildWindows))
        {
            if (ImGui::IsMouseClicked (3)) go_back ();
            if (ImGui::IsMouseClicked (4)) go_forward ();
        }

        if (!focused) return;

        const auto alt = [&io] (ImGuiKey key)
        {
            if (!io.KeyAlt || !ImGui::IsKeyPressed (key, false)) return false;

            // Or releasing Alt would go to the menus.
            ImGui::SetKeyOwner (ImGuiMod_Alt, ImHashStr ("assets"));
            ImGui::NavMoveRequestCancel ();               // the arrow does not go from one button to another
            return true;
        };

        if (alt (ImGuiKey_LeftArrow))  go_back ();
        if (alt (ImGuiKey_RightArrow)) go_forward ();
        if (alt (ImGuiKey_UpArrow))    go_up ();

        if (ImGui::IsKeyPressed (ImGuiKey_Backspace, false)) go_up ();

        if (ImGui::IsKeyPressed (ImGuiKey_Escape, false))
        {
            if (clipboard_cuts) { clipboard.clear (); clipboard_cuts = false; }
            else chosen.clear ();
        }

        if (ImGui::IsKeyPressed (ImGuiKey_Enter, false) && chosen.size () == 1)
        {
            const Item item = chosen.front ();

            if (item.is_folder) go (item.path);
            else                activate ({ item.path, item.type });
        }
    }

    void Asset_Browser::remember_place (const std::string & path)
    {
        if (ImGui::IsItemVisible ()) places.push_back ({ ImGui::GetItemRectMin (), ImGui::GetItemRectMax (), path });
    }

    void Asset_Browser::drop_on_folder (const std::string & target)
    {
        remember_place (target);

        for (const Asset_Type type : listed_types)
        {
            const auto asset = accept_asset (type);

            if (!asset || asset->type == Asset_Type::material) continue;

            // The one that is carried takes with it the others that are chosen.
            const Item item { asset->path, asset->type, false };

            start_transfer (is_chosen (item) ? chosen : std::vector< Item >{ item }, target, true);
        }

        if (const auto carried = accept_folder ())
        {
            const Item item { *carried, Asset_Type::other, true };

            start_transfer (is_chosen (item) ? chosen : std::vector< Item >{ item }, target, true);
        }
    }

    void Asset_Browser::draw_left ()
    {
        static constexpr ui::Segment segments[] { { "Folders", Icon::folder, Tint::yellow }, { "Types", Icon::tag, Tint::violet } };

        Preferences & preferences = workspace.get_preferences ();

        int chosen_column = preferences.asset_column == "types" ? 1 : 0;

        if (ui::segmented ("column", chosen_column, segments, 2))
        {
            preferences.asset_column = chosen_column ? "types" : "folders";
            workspace.change_preferences ();
        }

        ImGui::Spacing ();

        // Each one keeps its own scroll, and the buttons stay where they are.
        ImGui::BeginChild (chosen_column ? "types" : "folders", { 0.f, 0.f }, ImGuiChildFlags_NavFlattened);
        ImGui::PushStyleVar (ImGuiStyleVar_ItemSpacing, { 0.f, 2.f });

        if (chosen_column) draw_types ();
        else               draw_folders ();

        ImGui::PopStyleVar ();

        if (ImGui::BeginPopupContextWindow ("space", ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems))
        {
            draw_folder_menu (folder (), true);
            ImGui::EndPopup ();
        }

        ImGui::EndChild ();
    }

    std::ptrdiff_t Asset_Browser::files_of_type (Asset_Type type) const
    {
        if (type == Asset_Type::material) return std::ptrdiff_t(material_list.size ());

        return std::ranges::count_if (entries, [type] (const Asset_Entry & entry) { return !entry.is_folder && entry.type == type; });
    }

    void Asset_Browser::show_type (std::optional< Asset_Type > type)
    {
        history.visit (std::string{});
        shown      = type;
        everything = !type;
        folder_changed ();
    }

    void Asset_Browser::draw_types ()
    {
        std::ptrdiff_t usable = 0;
        for (const Asset_Type type : listed_types) usable += files_of_type (type);

        if (row (Icon::assets, Tint::orange, "Everything", usable, everything && !shown)) show_type (std::nullopt);

        for (const Asset_Type type : listed_types)
        {
            const Look look = look_of (type);

            if (row (look.icon, look.tint, plural (type), files_of_type (type), shown == type)) show_type (type);
        }
    }

    void Asset_Browser::draw_folders ()
    {
        const auto menu = [this] (const std::string & path)
        {
            if (!ImGui::BeginPopupContextItem ("menu")) return;

            draw_folder_menu (path);
            ImGui::EndPopup ();
        };

        // A type that was chosen goes on: what is being seen is not a folder. A folder takes it away.

        if (shown || everything)
        {
            const Look        look = shown ? look_of (*shown) : Look{ Icon::assets, Tint::orange };
            const std::string name = shown ? "Only " + to_small (plural (*shown)) : "Every file";

            if (row (look.icon, look.tint, name, -1, true)) go (folder ());
            if (ImGui::IsItemHovered ()) ImGui::SetTooltip ("%s, of all the folders.\nClick to see the folders again.", name.c_str ());

            ImGui::Separator ();
        }

        // Favourite folders.

        std::vector< std::string > starred = favourites ();                 // a copy: the menu changes it

        // The ones that are gone are not forgotten: another branch can have them.
        std::erase_if (starred, [this] (const std::string & path)
        {
            return !path.empty () && std::ranges::none_of (entries, [&] (const Asset_Entry & entry) { return entry.is_folder && entry.path == path; });
        });

        if (!starred.empty ())
        {
            heading ("Favourites");
            ImGui::PushID ("favourites");

            for (const std::string & path : starred)
            {
                ImGui::PushID (path.c_str ());

                if (row (Icon::star, Tint::yellow, path.empty () ? "assets" : file_of (path), -1, !is_flat () && folder () == path)) go (path);
                if (ImGui::IsItemHovered () && !path.empty ()) ImGui::SetTooltip ("%s", path.c_str ());

                menu           (path);
                drop_on_folder (path);
                ImGui::PopID   ();
            }

            ImGui::PopID ();

            heading ("All");
        }

        ImGui::PushID ("folders");

        const bool marks = !is_flat ();

        if (row (Icon::folder, Tint::yellow, "assets", -1, marks && folder ().empty ())) go ("");
        menu           ("");
        drop_on_folder ("");

        for (const Asset_Entry & entry : entries)
        {
            if (!entry.is_folder) continue;

            ImGui::PushID (entry.path.c_str ());

            const float depth = 1.f + float(std::ranges::count (entry.path, '/'));

            if (row (Icon::folder, Tint::yellow, file_of (entry.path), -1, marks && folder () == entry.path, depth * ui::em () * 0.7f)) go (entry.path);

            offer_folder   (entry.path);
            menu           (entry.path);
            drop_on_folder (entry.path);

            ImGui::PopID ();
        }

        ImGui::PopID ();
    }

    void Asset_Browser::draw_path (float width)
    {
        // "assets > models > props", and "..." for what does not fit in the middle.

        std::vector< std::pair< std::string, std::string > > parts { { "assets", "" } };

        for (std::size_t start = 0; start < folder ().size ();)
        {
            const std::size_t slash = std::min (folder ().find ('/', start), folder ().size ());

            parts.emplace_back (folder ().substr (start, slash - start), folder ().substr (0, slash));
            start = slash + 1;
        }

        const float padding = ui::em () * 0.45f, arrow = ui::em () * 1.1f;

        const auto wide = [&] (const std::string & text) { return ImGui::CalcTextSize (text.c_str ()).x + padding * 2.f; };

        std::size_t hidden = 0;                             // the ones after the first that are not shown

        const auto total = [&]
        {
            float all = wide (parts.front ().first) + (hidden ? arrow + wide ("...") : 0.f);
            for (std::size_t i = 1 + hidden; i < parts.size (); ++i) all += arrow + wide (parts[i].first);
            return all;
        };

        while (total () > width && hidden + 2 < parts.size ()) ++hidden;

        const ImVec2 start  = ImGui::GetCursorScreenPos ();
        const float  height = ImGui::GetFrameHeight ();

        ImDrawList & list = *ImGui::GetWindowDrawList ();

        ImGui::PushClipRect (start, { start.x + width, start.y + height }, true);

        float x = start.x;

        const auto part = [&] (int id, const std::string & text, const std::string & path, bool is_last)
        {
            ImGui::SetCursorScreenPos ({ x, start.y });
            ImGui::PushID (id);

            const float size = wide (text);

            if (ImGui::InvisibleButton ("part", { size, height }) && !is_last) go (path);

            if (ImGui::IsItemHovered () || is_last) list.AddRectFilled ({ x, start.y }, { x + size, start.y + height }, ui::color (Tint::yellow, is_last ? 0.2f : 0.14f), ImGui::GetStyle ().FrameRounding);

            list.AddText ({ x + padding, start.y + (height - ImGui::GetTextLineHeight ()) * 0.5f }, ui::color (is_last ? ui::theme ().text : ui::theme ().dim), text.c_str ());

            drop_on_folder (path);
            ImGui::PopID ();

            x += size;
        };

        const auto separate = [&]
        {
            ui::draw_icon (list, Icon::right, { x + arrow * 0.1f, start.y + (height - arrow * 0.8f) * 0.5f }, arrow * 0.8f, ui::color (ui::theme ().dim));
            x += arrow;
        };

        part (0, parts.front ().first, "", parts.size () == 1);

        if (hidden)
        {
            separate ();
            part (-1, "...", parts[hidden].second, false);
        }

        for (std::size_t i = 1 + hidden; i < parts.size (); ++i)
        {
            separate ();
            part (int(i), parts[i].first, parts[i].second, i + 1 == parts.size ());
        }

        ImGui::PopClipRect ();

        ImGui::SetCursorScreenPos (start);
        ImGui::Dummy ({ width, height });
    }

    void Asset_Browser::draw_bar ()
    {
        const float height = ImGui::GetFrameHeight (), gap = ImGui::GetStyle ().ItemSpacing.x;
        const float width  = ImGui::GetContentRegionAvail ().x;
        const bool  narrow = width < ui::em () * 30.f;       // two lines
        const bool  tiny   = width < ui::em () * 22.f;

        const auto arrow = [this] (const char * id, const char * action, Icon icon, bool enabled, const char * keys, void (Asset_Browser::* what) ())
        {
            const std::string own  = services.actions.get_keys (action);
            const std::string help = services.actions.find (action)->name + " (" + (own.empty () ? keys : own.c_str ()) + ")";

            ImGui::BeginDisabled (!enabled);
            if (ui::icon_button (id, icon, Tint::blue, help.c_str ())) (this->*what) ();
            ImGui::EndDisabled ();
            ImGui::SameLine (0.f, ui::px (2.f));
        };

        arrow ("back",    "assets.back",    Icon::left,  history.can_go_back (),    "Alt+Left",  &Asset_Browser::go_back);
        arrow ("forward", "assets.forward", Icon::right, history.can_go_forward (), "Alt+Right", &Asset_Browser::go_forward);
        arrow ("up",      "assets.up",      Icon::up,    !folder ().empty (),       "Alt+Up",    &Asset_Browser::go_up);

        ImGui::SameLine (0.f, gap);

        const float search = ui::em () * 9.f, slider = ui::em () * (tiny ? 3.f : 5.f), add = tiny ? height : ui::em () * 5.f;
        const float tools  = search + height + slider + add + gap * 3.f;

        draw_path (narrow ? ImGui::GetContentRegionAvail ().x : std::max (ImGui::GetContentRegionAvail ().x - tools - gap, ui::em () * 6.f));

        if (!narrow) ImGui::SameLine ();

        ImGui::SetNextItemWidth (narrow ? std::max (width - height - slider - add - gap * 3.f, ui::em () * 4.f) : search);
        ui::search ("filter", filter, sizeof(filter), "Search");

        ImGui::SameLine ();
        if (ui::icon_button ("sort", Icon::list, Tint::teal, "Sort by")) ImGui::OpenPopup ("sort");

        if (ImGui::BeginPopup ("sort"))
        {
            draw_sort_menu ();
            ImGui::EndPopup ();
        }

        ImGui::SameLine ();
        ImGui::SetNextItemWidth (slider);
        ImGui::SliderFloat ("##size", &cell, 3.6f, 12.f, "", ImGuiSliderFlags_NoInput);
        if (ImGui::IsItemHovered ()) ImGui::SetTooltip ("Size of the images");

        ImGui::SameLine ();

        if (tiny ? ui::icon_button ("add", Icon::plus, Tint::green, "Add") : ui::big_button ("Add", Icon::plus, Tint::green, { add, 0.f })) ImGui::OpenPopup ("add");

        if (ImGui::BeginPopup ("add"))
        {
            draw_add_menu ();
            ImGui::EndPopup ();
        }
    }

    std::vector< Asset_Entry > Asset_Browser::gather_cells () const
    {
        std::vector< Asset_Entry > cells;

        const bool        flat   = is_flat ();
        const std::string wanted = to_small (filter);

        const auto matches = [&] (const std::string & path) { return wanted.empty () || to_small (path).find (wanted) != std::string::npos; };

        for (const Asset_Entry & entry : entries)
        {
            if (entry.is_folder)
            {
                if (!flat && parent_of (entry.path) == folder ()) cells.push_back (entry);
                continue;
            }

            if (entry.type == Asset_Type::other || (shown && entry.type != *shown)) continue;

            if (!flat && parent_of (entry.path) != folder ()) continue;
            if ( flat && !folder ().empty () && !entry.path.starts_with (folder () + "/")) continue;

            if (matches (entry.path)) cells.push_back (entry);
        }

        // Materials are not files: they are seen at the root, and in the flat lists of all.
        if (folder ().empty () && (!shown || *shown == Asset_Type::material))
        {
            for (const std::string & name : material_list) if (matches (name)) cells.push_back ({ name, false, Asset_Type::material, {}, 0 });
        }

        const std::string & sort = workspace.get_preferences ().asset_sort;

        sort_entries (cells, sort == "type" ? Asset_Sort::type : sort == "date" ? Asset_Sort::date : sort == "size" ? Asset_Sort::size : Asset_Sort::name,
                      workspace.get_preferences ().asset_sort_backwards);

        return cells;
    }

    void Asset_Browser::draw_grid ()
    {
        ImGui::BeginChild ("cells", { 0.f, 0.f }, ImGuiChildFlags_NavFlattened);      // no frame around it with the keys

        const std::vector< Asset_Entry > cells = gather_cells ();

        // Before drawing them: a click with Shift needs the whole order.
        visible.clear ();
        for (const Asset_Entry & entry : cells) visible.push_back ({ entry.path, entry.type, entry.is_folder });

        const float size    = std::floor (cell * ui::em ());
        const float gap     = ImGui::GetStyle ().ItemSpacing.x;
        const int   columns = std::max (int((ImGui::GetContentRegionAvail ().x + gap) / (size + gap)), 1);

        int column = 0;

        for (const Asset_Entry & entry : cells)
        {
            if (column++ % columns != 0) ImGui::SameLine ();

            draw_cell (entry, size);
        }

        if (column == 0)
        {
            if (is_flat ()) ui::empty_state (Icon::search, "Nothing matches", "Try another word, or another kind of file.");
            else            ui::empty_state (Icon::folder, "This folder is empty", "Right click to add something, or drop files from Windows here.");
        }

        // The empty space: a click chooses nothing, the right button shows what can be done here.

        if (ImGui::IsWindowHovered () && !ImGui::IsAnyItemHovered ())
        {
            const bool right = ImGui::IsMouseClicked (ImGuiMouseButton_Right);

            if ((ImGui::IsMouseClicked (ImGuiMouseButton_Left) && !ImGui::GetIO ().KeyCtrl) || right) chosen.clear ();
        }

        if (ImGui::BeginPopupContextWindow ("space", ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems))
        {
            draw_folder_menu (folder (), true);
            ImGui::EndPopup ();
        }

        ImGui::EndChild ();

        // An object of the scene that is dropped here becomes a prefab.

        if (!ImGui::BeginDragDropTarget ()) return;

        if (const ImGuiPayload * payload = ImGui::AcceptDragDropPayload ("entity"))
        {
            Entity entity;
            std::memcpy (&entity, payload->Data, sizeof(entity));

            const bool        is_for_prefabs = folder () == "prefabs" || folder ().starts_with ("prefabs/");
            const std::string path           = find_free_prefab_path (get_root (), name_of (services.registry, entity), is_for_prefabs ? folder () : "prefabs");

            services.editor.make_prefab (entity, path);
            select ({ path, Asset_Type::prefab });
            scan_soon ();
        }

        ImGui::EndDragDropTarget ();
    }

    void Asset_Browser::click (const Item & item)
    {
        const ImGuiIO & io = ImGui::GetIO ();

        const auto place = [this] (const Item & wanted) { return std::ranges::find (visible, wanted); };

        if (io.KeyShift && anchor && place (*anchor) != visible.end ())
        {
            auto first = place (*anchor), last = place (item);

            if (last < first) std::swap (first, last);

            if (!io.KeyCtrl) chosen.clear ();
            for (auto it = first; it <= last; ++it) if (!is_chosen (*it)) chosen.push_back (*it);
        }
        else if (io.KeyCtrl)
        {
            if (!std::erase (chosen, item)) chosen.push_back (item);
            anchor = item;
        }
        else
        {
            chosen = { item };
            anchor = item;

            // Its details, in the inspector.
            if (!item.is_folder)
            {
                users_of.clear ();
                selected   = Asset{ item.path, item.type };
                selections = services.debug_ui.get_selection_count ();
            }
        }
    }

    void Asset_Browser::choose_all () { chosen = visible; }

    void Asset_Browser::draw_cell (const Asset_Entry & entry, float size)
    {
        ImGui::PushID (entry.is_folder ? -1 : int(entry.type));
        ImGui::PushID (entry.path.c_str ());

        const Item   item   { entry.path, entry.type, entry.is_folder };
        const Asset  asset  { entry.path, entry.type };
        const Look   look   = entry.is_folder ? Look{ Icon::folder, Tint::yellow } : look_of (entry.type);
        const float  name   = ui::em () * 1.6f, round = ui::em () * 0.5f;
        const ImVec2 corner = ImGui::GetCursorScreenPos ();
        const ImVec2 end    (corner.x + size, corner.y + size + name);

        const bool pressed = ImGui::InvisibleButton ("cell", { size, size + name });
        const bool hovered = ImGui::IsItemHovered ();

        if (pressed) click (item);

        // The menu of one that is not chosen is only for it.
        if (hovered && ImGui::IsMouseReleased (ImGuiMouseButton_Right) && !is_chosen (item)) { chosen = { item }; anchor = item; }

        if (ImGui::BeginPopupContextItem ("menu"))
        {
            if      (chosen.size () > 1 && is_chosen (item)) draw_chosen_menu ();
            else if (item.is_folder)                         draw_folder_menu (item.path);
            else                                             draw_item_menu   (item);

            ImGui::EndPopup ();
        }

        if (item.is_folder)
        {
            offer_folder   (item.path);
            drop_on_folder (item.path);
        }
        else offer_asset (asset);

        if (hovered)
        {
            if      (item.is_folder)     ImGui::SetTooltip ("%s", item.path.c_str ());
            else if (item.is_material ()) ImGui::SetTooltip ("%s\nMaterial of the library", item.path.c_str ());
            else                         ImGui::SetTooltip ("%s\n%s", item.path.c_str (), size_text (entry.size).c_str ());

            if (ImGui::IsMouseDoubleClicked (ImGuiMouseButton_Left) && !ImGui::GetIO ().KeyCtrl && !ImGui::GetIO ().KeyShift)
            {
                if (item.is_folder) go (item.path);                 // the cells are of the next frame
                else                activate (asset);
            }
        }

        if (ImGui::IsItemVisible ())
        {
            ImDrawList & list = *ImGui::GetWindowDrawList ();

            const bool is_on = is_chosen (item);

            const float light = ui::animate (ImGui::GetID ("cell"), hovered && !is_on ? 0.25f : 0.f);

            list.AddRectFilled (corner, end, ui::color (is_on ? ui::theme ().get (look.tint) : ui::theme ().raised, is_on ? 0.45f : 0.75f), round);

            if (light > 0.f) list.AddRectFilled (corner, end, ui::color (look.tint, light), round);

            ui::draw_pulse (list, corner, end, ui::pulse_id (entry.path), round);

            if (entry.is_folder)
            {
                ui::draw_icon (list, Icon::folder, { corner.x + size * 0.14f, corner.y + size * 0.12f }, size * 0.72f, ui::color (Tint::yellow));

                const auto inside = std::ranges::count_if (entries, [&] (const Asset_Entry & other)
                {
                    return parent_of (other.path) == entry.path && (other.is_folder || other.type != Asset_Type::other);
                });

                const std::string number = std::to_string (inside);
                list.AddText ({ end.x - ImGui::CalcTextSize (number.c_str ()).x - ui::em () * 0.35f, corner.y + ui::em () * 0.2f }, ui::color (ui::theme ().dim), number.c_str ());

                if (is_favourite (entry.path)) ui::draw_icon (list, Icon::star, { corner.x + ui::em () * 0.25f, corner.y + ui::em () * 0.25f }, ui::em () * 0.9f, ui::color (Tint::orange));
            }
            else draw_picture (asset, corner, size);

            // The colour of its type, between the image and the name.
            list.AddRectFilled ({ corner.x, corner.y + size - ui::em () * 0.12f }, { end.x, corner.y + size + ui::em () * 0.08f }, ui::color (look.tint));

            const std::string text  = entry.is_folder ? file_of (entry.path) : asset.get_name ();
            const float       width = ImGui::CalcTextSize (text.c_str ()).x, room = size - ui::em () * 0.6f;

            list.PushClipRect ({ corner.x + ui::em () * 0.3f, corner.y + size }, { end.x - ui::em () * 0.3f, end.y }, true);
            list.AddText      ({ corner.x + ui::em () * 0.3f + std::max ((room - width) * 0.5f, 0.f), corner.y + size + (name - ImGui::GetTextLineHeight ()) * 0.5f }, ui::color (ui::theme ().text), text.c_str ());
            list.PopClipRect  ();

            if (is_on || hovered) list.AddRect (corner, end, ui::color (look.tint, is_on ? 1.f : 0.6f), round, ui::px (2.f));

            // What was cut is half there until it is pasted.
            if (clipboard_cuts && std::ranges::find (clipboard, item) != clipboard.end ()) list.AddRectFilled (corner, end, ImGui::GetColorU32 (ImGuiCol_WindowBg, 0.6f), round);
        }

        ImGui::PopID ();
        ImGui::PopID ();
    }

    void Asset_Browser::draw_picture (const Asset & asset, const ImVec2 & corner, float size)
    {
        ImDrawList & list = *ImGui::GetWindowDrawList ();

        const Look   look  = look_of (asset.type);
        const ImVec2 end   (corner.x + size, corner.y + size);
        const float  round = ui::em () * 0.5f;

        std::uint32_t picture = 0;
        bool          drawn   = false;

        try
        {
            if (asset.type == Asset_Type::texture)  picture = thumbnails.texture   (asset.path);
            if (asset.type == Asset_Type::model)    picture = thumbnails.model     (asset.path);
            if (asset.type == Asset_Type::material) picture = thumbnails.material  (asset.path);

            if (asset.type == Asset_Type::sound)
            {
                // Loudest sample of each part of the sound.

                const std::vector< float > & samples = services.resources.sound (asset.path)->samples;

                constexpr std::size_t bars = 20;

                for (std::size_t i = 0; i < bars; ++i)
                {
                    const std::size_t first = samples.size () * i / bars, last = samples.size () * (i + 1) / bars;

                    float peak = 0.03f;
                    for (std::size_t s = first; s < last; s += 16) peak = std::max (peak, std::abs (samples[s]));

                    const float each = (size * 0.84f) / float(bars);
                    const float x    = corner.x + size * 0.08f + float(i) * each, half = std::min (peak, 1.f) * size * 0.4f;

                    list.AddRectFilled ({ x, corner.y + size * 0.5f - half }, { x + each * 0.65f, corner.y + size * 0.5f + half }, ui::color (ui::theme ().along_gradient (float(i) / bars)), each * 0.3f);
                }

                drawn = true;
            }
        }
        catch (const std::exception & )
        {
            // A file that is not valid: the message is in the log when it is used.
            ui::draw_icon (list, Icon::error, { corner.x + size * 0.3f, corner.y + size * 0.3f }, size * 0.4f, ui::color (Tint::red));
            return;
        }

        // The first row of an OpenGL texture is the one at the bottom.
        if (picture) list.AddImageRounded (picture_of (picture), corner, end, { 0.f, 1.f }, { 1.f, 0.f }, IM_COL32_WHITE, round, ImDrawFlags_RoundCornersTop);
        else if (!drawn)
        {
            list.AddRectFilled (corner, end, ui::color (look.tint, 0.16f), round, ImDrawFlags_RoundCornersTop);
            ui::draw_icon      (list, look.icon, { corner.x + size * 0.25f, corner.y + size * 0.25f }, size * 0.5f, ui::color (look.tint));
        }
    }

    void Asset_Browser::activate (const Asset & asset)
    {
        switch (asset.type)
        {
            case Asset_Type::scene: workspace.open_scene (asset.path); break;

            case Asset_Type::sound:
                try                                      { services.audio.play (services.resources.sound (asset.path)); }
                catch (const std::exception & exception) { log_error ("%s", exception.what ()); }
                break;

            case Asset_Type::prefab:
            case Asset_Type::model:
            case Asset_Type::texture:
                services.editor.place_and_select (asset);
                break;

            case Asset_Type::material: workspace.show_material (asset.path); break;

            case Asset_Type::shader:
            case Asset_Type::script: workspace.edit_code (get_root () + asset.path); break;

            default: break;
        }
    }

    void Asset_Browser::draw_details ()
    {
        const Asset asset = *selected;
        const Look  look  = look_of (asset.type);

        // Title.

        const float  size   = ui::em () * 2.6f;
        const ImVec2 corner = ImGui::GetCursorScreenPos ();

        ImGui::GetWindowDrawList ()->AddRectFilled (corner, { corner.x + size, corner.y + size }, ui::color (look.tint, 0.22f), ui::em () * 0.5f);
        ui::draw_icon (*ImGui::GetWindowDrawList (), look.icon, { corner.x + size * 0.2f, corner.y + size * 0.2f }, size * 0.6f, ui::color (look.tint));

        ImGui::Dummy      ({ size, size });
        ImGui::SameLine   ();
        ImGui::BeginGroup ();
        ImGui::PushFont   (ui::bold (), ImGui::GetStyle ().FontSizeBase * 1.1f);
        ImGui::TextUnformatted (asset.get_name ().c_str ());
        ImGui::PopFont    ();
        ImGui::TextDisabled ("%s", asset.type == Asset_Type::material ? "Material library" : asset.path.c_str ());
        ImGui::EndGroup   ();
        ImGui::Spacing    ();

        ImGui::BeginChild ("details");

        const auto show = [&] (std::uint32_t picture, float ratio)
        {
            const float  width = std::min (ImGui::GetContentRegionAvail ().x, ui::em () * 18.f);
            const ImVec2 from  (ImGui::GetCursorScreenPos ().x + (ImGui::GetContentRegionAvail ().x - width) * 0.5f, ImGui::GetCursorScreenPos ().y);

            if (picture) ImGui::GetWindowDrawList ()->AddImageRounded (picture_of (picture), from, { from.x + width, from.y + width * ratio }, { 0.f, 1.f }, { 1.f, 0.f }, IM_COL32_WHITE, ui::em () * 0.6f);

            ImGui::Dummy   ({ width, width * ratio });
            ImGui::Spacing ();
        };

        try
        {
            switch (asset.type)
            {
                case Asset_Type::texture:
                {
                    const auto texture = services.resources.any_texture (asset.path);
                    show (thumbnails.texture (asset.path), float(texture->get_height ()) / float(std::max (texture->get_width (), 1)));
                    ImGui::Text ("%d x %d pixels", texture->get_width (), texture->get_height ());
                    break;
                }

                case Asset_Type::model:
                {
                    const auto      mesh   = services.resources.mesh (asset.path);
                    const glm::vec3 bounds = mesh->get_bounds ().get_size ();

                    show (thumbnails.model (asset.path), 1.f);
                    ImGui::Text ("%d triangles", mesh->get_index_count () / 3);
                    ImGui::Text ("%.2f x %.2f x %.2f units", double(bounds.x), double(bounds.y), double(bounds.z));
                    ImGui::Spacing ();
                    if (ui::big_button ("Place in the scene", Icon::plus, look.tint, { -1.f, ui::em () * 2.2f })) activate (asset);
                    break;
                }

                case Asset_Type::material:
                {
                    show (thumbnails.material (asset.path), 0.6f);
                    draw_material (services, thumbnails, *services.resources.material (asset.path));
                    ImGui::Spacing ();
                    ui::hint ("Drag it onto an object. Everything that has it changes with it.");
                    break;
                }

                case Asset_Type::sound:
                    ImGui::Text ("%.2f seconds", double(services.resources.sound (asset.path)->samples.size ()) / Mixer::rate);
                    ImGui::Spacing ();
                    if (ui::big_button ("Play", Icon::play, look.tint, { -1.f, ui::em () * 2.2f })) activate (asset);
                    break;

                case Asset_Type::prefab: if (ui::big_button ("Place in the scene", Icon::plus, look.tint, { -1.f, ui::em () * 2.2f })) activate (asset); break;
                case Asset_Type::scene:  if (ui::big_button ("Open",               Icon::play, look.tint, { -1.f, ui::em () * 2.2f })) activate (asset); break;

                case Asset_Type::shader:
                case Asset_Type::script:
                    if (ui::big_button ("Edit code", Icon::pencil, look.tint, { -1.f, ui::em () * 2.2f })) activate (asset);
                    if (asset.type == Asset_Type::shader) ui::hint ("It is loaded again by itself when the file changes.");
                    break;

                default: break;
            }
        }
        catch (const std::exception & exception)
        {
            ImGui::TextWrapped ("%s", exception.what ());
        }

        if (asset.type != Asset_Type::shader && asset.type != Asset_Type::other && asset.type != Asset_Type::material)
        {
            // Looked for once: all the scenes are read.
            if (users_of != asset.path) { users = services.resources.get_paths ().find_users (asset.path); users_of = asset.path; }

            ImGui::Spacing      ();
            ImGui::TextDisabled ("%s", users.empty () ? "No scene, prefab or material uses it." : "Used in:");
            for (const std::string & user : users) ImGui::BulletText ("%s", user.c_str ());
        }

        ImGui::EndChild ();
    }

}
