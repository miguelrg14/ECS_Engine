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
#include "core/Project.hpp"
#include "editor/Editor.hpp"
#include "renderer/Material.hpp"
#include "renderer/Mesh.hpp"
#include "resources/Resource_Manager.hpp"
#include "systems/Debug_UI_System.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <exception>
#include <filesystem>

namespace engine
{

    namespace
    {

        constexpr Asset_Type listed_types[] { Asset_Type::model, Asset_Type::material, Asset_Type::texture, Asset_Type::prefab,
                                              Asset_Type::scene, Asset_Type::sound,    Asset_Type::font,    Asset_Type::shader };

        ImTextureRef picture_of (std::uint32_t texture) { return ImTextureRef(ImTextureID(texture)); }

        /// A line of the list at the left. Without a number if it is negative.
        bool row (Icon icon, Tint tint, const std::string & name, std::ptrdiff_t count, bool is_on, float indent = 0.f)
        {
            const ImVec2 corner = ImGui::GetCursorScreenPos ();
            const float  width  = ImGui::GetContentRegionAvail ().x, height = ui::em () * 1.75f;
            const float  left   = corner.x + indent;

            const bool pressed = ImGui::InvisibleButton (name.c_str (), { width, height });

            ImDrawList & list = *ImGui::GetWindowDrawList ();

            if (is_on || ImGui::IsItemHovered ()) list.AddRectFilled (corner, { corner.x + width, corner.y + height }, ui::color (tint, is_on ? 0.28f : 0.12f), ui::em () * 0.4f);

            const float text_y = corner.y + (height - ImGui::GetTextLineHeight ()) * 0.5f;

            ui::draw_icon (list, icon, { left + ui::em () * 0.4f, corner.y + ui::em () * 0.33f }, ui::em () * 1.1f, ui::color (tint));

            list.PushClipRect (corner, { corner.x + width, corner.y + height }, true);
            list.AddText      ({ left + ui::em () * 1.9f, text_y }, ui::color (ui::theme ().text), name.c_str ());
            list.PopClipRect  ();

            if (count < 0) return pressed;

            const std::string number = std::to_string (count);
            list.AddText ({ corner.x + width - ImGui::CalcTextSize (number.c_str ()).x - ui::em () * 0.4f, text_y }, ui::color (ui::theme ().dim), number.c_str ());

            return pressed;
        }

        std::string parent_of (const std::string & path)
        {
            const std::size_t slash = path.find_last_of ('/');
            return slash == std::string::npos ? "" : path.substr (0, slash);
        }

        std::string file_of (const std::string & path) { return path.substr (path.find_last_of ('/') + 1); }

        std::string inside (const std::string & folder, const std::string & name) { return folder.empty () ? name : folder + "/" + name; }

        /// Shaders are found by their name, and what the editor does not know is not touched.
        bool can_move (const Asset & asset) { return asset.type != Asset_Type::shader && asset.type != Asset_Type::other && asset.type != Asset_Type::material; }

        /// "texture" to "Textures".
        std::string plural (Asset_Type type) { return to_label (to_text (type)) + "s"; }

    }

    bool Asset_Browser::has_selected () const { return selected && selections == services.debug_ui.get_selection_count (); }

    void Asset_Browser::select (const Asset & asset)
    {
        users_of.clear ();
        selected   = asset;
        selections = services.debug_ui.get_selection_count ();
    }

    std::vector< Asset > Asset_Browser::gather_assets ()
    {
        // Files appear and disappear while the program runs.
        if (ImGui::GetTime () >= next_scan)
        {
            files     = list_assets  (services.resources.get_root ());
            folders   = list_folders (services.resources.get_root ());
            next_scan = ImGui::GetTime () + 1.0;

            if (std::ranges::find (folders, folder) == folders.end ()) folder.clear ();
        }

        std::vector< Asset > assets = files;
        for (const std::string & name : services.resources.material_names ()) assets.push_back ({ name, Asset_Type::material });

        if (selected && std::ranges::find (assets, *selected) == assets.end ()) selected.reset ();

        return assets;
    }

    void Asset_Browser::draw (bool & open)
    {
        if (!ui::begin_panel ("Assets", Icon::assets, Tint::blue, &open)) { ui::end_panel (); return; }

        const std::vector< Asset > assets = gather_assets ();

        ImGui::BeginChild ("types", { ui::em () * 8.8f, 0.f });
        draw_types   (assets);
        draw_folders ();
        ImGui::EndChild ();

        ImGui::SameLine ();

        ImGui::BeginChild ("content");
        draw_bar  ();
        draw_grid (assets);
        ImGui::EndChild ();

        draw_popups ();

        ui::end_panel ();
    }

    void Asset_Browser::draw_types (const std::vector< Asset > & assets)
    {
        ImGui::PushStyleVar (ImGuiStyleVar_ItemSpacing, { 0.f, 2.f });

        const auto usable = std::ranges::count_if (assets, [] (const Asset & asset) { return asset.type != Asset_Type::other; });

        if (row (Icon::assets, Tint::orange, "Everything", usable, !shown)) shown.reset ();

        for (const Asset_Type type : listed_types)
        {
            const Look look = look_of (type);

            if (row (look.icon, look.tint, plural (type), std::ranges::count (assets, type, &Asset::type), shown == type)) shown = type;
        }

        ImGui::PopStyleVar ();
    }

    void Asset_Browser::draw_folders ()
    {
        ImGui::Spacing      ();
        ImGui::PushStyleVar (ImGuiStyleVar_ItemSpacing, { 0.f, 2.f });
        ImGui::PushID       ("folders");

        const auto menu = [&] (const std::string & path)
        {
            if (!ImGui::BeginPopupContextItem ("menu")) return;

            if (ui::menu_item (Icon::plus, Tint::green, "New folder")) { new_folder_in = path; new_name[0] = 0; next_popup = "new folder"; }

            const bool is_fixed = path.empty () || path == "scenes" || path == "prefabs" || path == "shaders";

            if (!is_fixed && ui::menu_item (Icon::pencil, Tint::orange, "Rename"))
            {
                renamed_folder = path;
                renamed.reset ();
                std::snprintf (new_name, sizeof(new_name), "%s", file_of (path).c_str ());
                next_popup = "rename";
            }

            if (ui::menu_item (Icon::folder, Tint::yellow, "Show in the file explorer")) platform::show_folder (platform::from_utf8 (services.resources.get_root () + path));

            ImGui::EndPopup ();
        };

        if (row (Icon::folder, Tint::yellow, "assets", -1, folder.empty ())) folder.clear ();
        menu           ("");
        drop_on_folder ("");

        for (const std::string & path : folders)
        {
            ImGui::PushID (path.c_str ());

            const float depth = 1.f + float(std::ranges::count (path, '/'));

            if (row (Icon::folder, Tint::yellow, file_of (path), -1, folder == path, depth * ui::em () * 0.7f)) folder = path;

            menu           (path);
            drop_on_folder (path);

            ImGui::PopID ();
        }

        ImGui::PopID       ();
        ImGui::PopStyleVar ();
    }

    void Asset_Browser::drop_on_folder (const std::string & target)
    {
        for (const Asset_Type type : listed_types)
        {
            if (const auto asset = accept_asset (type); asset && can_move (*asset)) move (asset->path, inside (target, file_of (asset->path)));
        }
    }

    void Asset_Browser::move (const std::string & from, const std::string & to)
    {
        services.editor.move_asset (from, to, [this, from, to]
        {
            services.project.first_scene = follow_move (services.project.first_scene, from, to);
            folder                       = follow_move (folder, from, to);

            if (selected) selected->path = follow_move (selected->path, from, to);

            scan_soon ();
        });
    }

    void Asset_Browser::draw_popups ()
    {
        if (next_popup) ImGui::OpenPopup (std::exchange (next_popup, nullptr));

        const auto ask_name = [&] (const char * button)
        {
            if (ImGui::IsWindowAppearing ()) ImGui::SetKeyboardFocusHere ();

            ImGui::SetNextItemWidth (ui::em () * 14.f);
            const bool entered = ImGui::InputTextWithHint ("##name", "Name", new_name, sizeof(new_name), ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);

            ImGui::SameLine      ();
            ImGui::BeginDisabled (!new_name[0] || std::strpbrk (new_name, "/\\:*?\"<>|"));
            const bool pressed = ui::big_button (button, Icon::pencil, Tint::green);
            ImGui::EndDisabled   ();

            const bool done = (entered || pressed) && new_name[0];
            if (done) ImGui::CloseCurrentPopup ();
            return done;
        };

        if (ImGui::BeginPopup ("new folder"))
        {
            if (ask_name ("Create"))
            {
                std::error_code error;
                std::filesystem::create_directory (platform::from_utf8 (services.resources.get_root () + inside (new_folder_in, new_name)), error);

                if (error) log_error ("Assets: cannot make the folder: %s", error.message ().c_str ());
                scan_soon ();
            }

            ImGui::EndPopup ();
        }

        if (ImGui::BeginPopup ("rename"))
        {
            ImGui::TextDisabled ("Everything that uses it is changed too.");

            if (ask_name ("Rename"))
            {
                if (!renamed) move (renamed_folder, inside (parent_of (renamed_folder), new_name));
                else if (renamed->type == Asset_Type::material)
                {
                    const std::string name = new_name;

                    if (name != renamed->path) services.editor.rename_material (renamed->path, name, [this, name] { select ({ name, Asset_Type::material }); });
                }
                else move (renamed->path, inside (parent_of (renamed->path), new_name + renamed->path.substr (renamed->path.find_last_of ('.'))));
            }

            ImGui::EndPopup ();
        }

        // Only when there is something: a position that no window takes goes to the next one, and undocks it.
        if (to_delete) ImGui::SetNextWindowPos (ImGui::GetMainViewport ()->GetCenter (), ImGuiCond_Appearing, { 0.5f, 0.5f });

        if (to_delete && ImGui::BeginPopupModal ("Delete", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::Text ("%s goes to the recycle bin.", to_delete->path.c_str ());

            if (!users.empty ())
            {
                ImGui::TextColored (ui::color4 (Tint::orange), "It is used in:");
                for (const std::string & user : users) ImGui::BulletText ("%s", user.c_str ());
            }

            ImGui::Spacing ();

            if (ui::big_button ("Delete", Icon::trash, Tint::red))
            {
                if (!platform::recycle (platform::from_utf8 (services.resources.get_root () + to_delete->path))) log_error ("Assets: cannot delete %s", to_delete->path.c_str ());

                scan_soon ();
                ImGui::CloseCurrentPopup ();
            }

            ImGui::SameLine ();
            if (ui::big_button ("Cancel", Icon::close, Tint::blue)) ImGui::CloseCurrentPopup ();

            ImGui::EndPopup ();
        }
    }

    void Asset_Browser::draw_bar ()
    {
        const bool  narrow = ImGui::GetContentRegionAvail ().x < ui::em () * 22.f;
        const float button = narrow ? ImGui::GetFrameHeight () : ui::em () * 9.f, slider = ui::em () * (narrow ? 3.f : 6.f), gap = ImGui::GetStyle ().ItemSpacing.x;

        ImGui::SetNextItemWidth (std::max (ImGui::GetContentRegionAvail ().x - button - slider - gap * 2.f, ui::em () * 5.f));
        ui::search ("filter", filter, sizeof(filter), "Search");

        ImGui::SameLine ();
        ImGui::SetNextItemWidth (slider);
        ImGui::SliderFloat ("##size", &cell, 3.6f, 12.f, "", ImGuiSliderFlags_NoInput);
        if (ImGui::IsItemHovered ()) ImGui::SetTooltip ("Size of the images");

        ImGui::SameLine ();

        if (narrow ? ui::icon_button ("new", Icon::plus, Tint::pink, "New material") : ui::big_button ("New material", Icon::plus, Tint::pink, { button, 0.f }))
        {
            new_name[0] = 0;
            ImGui::OpenPopup ("new material");
        }

        if (!ImGui::BeginPopup ("new material")) return;

        Resource_Manager & resources = services.resources;

        const bool copies = selected && selected->type == Asset_Type::material;

        ImGui::TextDisabled ("%s", copies ? ("A copy of " + selected->path).c_str () : "White, without textures");

        if (ImGui::IsWindowAppearing ()) ImGui::SetKeyboardFocusHere ();

        ImGui::SetNextItemWidth (ui::em () * 14.f);
        const bool entered = ImGui::InputTextWithHint ("##name", "Name", new_name, sizeof(new_name), ImGuiInputTextFlags_EnterReturnsTrue);

        ImGui::SameLine ();

        const auto names = resources.material_names ();
        const bool valid = new_name[0] && std::ranges::find (names, std::string(new_name)) == names.end ();

        ImGui::BeginDisabled (!valid);

        if ((ui::big_button ("Create", Icon::plus, Tint::green) || entered) && valid)
        {
            auto material = copies ? std::make_shared< Material >(*resources.material (selected->path)) : std::make_shared< Material >();
            if (!material->shader) material->shader = resources.shader ("lit");

            resources.add_material (new_name, material);

            select ({ new_name, Asset_Type::material });
            shown = Asset_Type::material;

            services.editor.mark_changed ();
            ImGui::CloseCurrentPopup ();
        }

        ImGui::EndDisabled ();
        ImGui::EndPopup ();
    }

    void Asset_Browser::draw_grid (const std::vector< Asset > & assets)
    {
        ImGui::BeginChild ("cells");

        const float size    = std::floor (cell * ui::em ());
        const float gap     = ImGui::GetStyle ().ItemSpacing.x;
        const int   columns = std::max (int((ImGui::GetContentRegionAvail ().x + gap) / (size + gap)), 1);

        int column = 0;

        for (const Asset & asset : assets)
        {
            if (asset.type == Asset_Type::other || (shown && asset.type != *shown)) continue;

            // Materials are not files: they are not in any folder.
            if (!folder.empty () && (asset.type == Asset_Type::material || !asset.path.starts_with (folder + "/"))) continue;

            if (filter[0] && asset.path.find (filter) == std::string::npos) continue;

            if (column++ % columns != 0) ImGui::SameLine ();

            draw_cell (asset, size);
        }

        if (column == 0) ui::hint ("Nothing here. Files that are copied to the assets folder appear by themselves.");

        ImGui::EndChild ();

        // An object of the scene that is dropped here becomes a prefab.

        if (!ImGui::BeginDragDropTarget ()) return;

        if (const ImGuiPayload * payload = ImGui::AcceptDragDropPayload ("entity"))
        {
            Entity entity;
            std::memcpy (&entity, payload->Data, sizeof(entity));

            const bool        is_for_prefabs = folder == "prefabs" || folder.starts_with ("prefabs/");
            const std::string path = find_free_prefab_path (services.resources.get_root (), name_of (services.registry, entity), is_for_prefabs ? folder : "prefabs");

            services.editor.make_prefab (entity, path);
            select ({ path, Asset_Type::prefab });
            scan_soon ();
        }

        ImGui::EndDragDropTarget ();
    }

    void Asset_Browser::draw_cell (const Asset & asset, float size)
    {
        ImGui::PushID (int(asset.type));
        ImGui::PushID (asset.path.c_str ());

        const Look   look   = look_of (asset.type);
        const float  name   = ui::em () * 1.6f, round = ui::em () * 0.5f;
        const ImVec2 corner = ImGui::GetCursorScreenPos ();
        const ImVec2 end    (corner.x + size, corner.y + size + name);

        if (ImGui::InvisibleButton ("cell", { size, size + name })) select (asset);

        const bool hovered = ImGui::IsItemHovered ();

        if (ImGui::BeginPopupContextItem ("menu")) { draw_context (asset); ImGui::EndPopup (); }

        offer_asset (asset);

        if (hovered)
        {
            ImGui::SetTooltip ("%s", asset.path.c_str ());
            if (ImGui::IsMouseDoubleClicked (ImGuiMouseButton_Left)) activate (asset);
        }

        if (ImGui::IsItemVisible ())
        {
            ImDrawList & list = *ImGui::GetWindowDrawList ();

            const bool is_on = has_selected () && selected == asset;

            list.AddRectFilled (corner, end, ui::color (is_on ? ui::theme ().get (look.tint) : ui::theme ().raised, is_on ? 0.45f : 0.75f), round);

            draw_picture (asset, corner, size);

            // The colour of its type, between the image and the name.
            list.AddRectFilled ({ corner.x, corner.y + size - ui::em () * 0.12f }, { end.x, corner.y + size + ui::em () * 0.08f }, ui::color (look.tint));

            const std::string text  = asset.get_name ();
            const float       width = ImGui::CalcTextSize (text.c_str ()).x, room = size - ui::em () * 0.6f;

            list.PushClipRect ({ corner.x + ui::em () * 0.3f, corner.y + size }, { end.x - ui::em () * 0.3f, end.y }, true);
            list.AddText      ({ corner.x + ui::em () * 0.3f + std::max ((room - width) * 0.5f, 0.f), corner.y + size + (name - ImGui::GetTextLineHeight ()) * 0.5f }, ui::color (ui::theme ().text), text.c_str ());
            list.PopClipRect  ();

            if (is_on || hovered) list.AddRect (corner, end, ui::color (look.tint, is_on ? 1.f : 0.6f), round, ui::px (2.f));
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

    void Asset_Browser::draw_context (const Asset & asset)
    {
        const char * const action = asset.type == Asset_Type::scene ? "Open" : asset.type == Asset_Type::sound ? "Play" : asset.type == Asset_Type::model || asset.type == Asset_Type::prefab ? "Place in the scene" : asset.type == Asset_Type::texture ? "Place in the interface" : nullptr;

        if (action && ui::menu_item (Icon::play, Tint::green, action)) activate (asset);
        if (ui::menu_item (Icon::inspector, Tint::pink, "Show in the inspector")) { select (asset); workspace.focus (Workspace::Panel::inspector); }
        if (ui::menu_item (Icon::copy,      Tint::blue, "Copy its path"))         ImGui::SetClipboardText (asset.path.c_str ());

        const bool is_material = asset.type == Asset_Type::material;

        if (!is_material && !can_move (asset)) return;

        ImGui::Separator ();

        if (ui::menu_item (Icon::pencil, Tint::orange, "Rename"))
        {
            renamed = asset;
            std::snprintf (new_name, sizeof(new_name), "%s", asset.get_name ().c_str ());
            next_popup = "rename";
        }

        if (!is_material && ui::menu_item (Icon::trash, Tint::red, "Delete"))
        {
            to_delete  = asset;
            users      = services.resources.get_paths ().find_users (asset.path);
            users_of   = asset.path;
            next_popup = "Delete";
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

                case Asset_Type::shader: ui::hint ("It is loaded again by itself when the file changes."); break;

                default: break;
            }
        }
        catch (const std::exception & exception)
        {
            ImGui::TextWrapped ("%s", exception.what ());
        }

        if (can_move (asset))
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
