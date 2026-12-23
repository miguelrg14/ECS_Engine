// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Asset_Browser.hpp"

#include "Asset_Drag.hpp"
#include "Inspector_View.hpp"
#include "Look.hpp"
#include "Thumbnails.hpp"
#include "Widgets.hpp"
#include "audio/Audio.hpp"
#include "core/Log.hpp"
#include "editor/Editor.hpp"
#include "renderer/Material.hpp"
#include "renderer/Mesh.hpp"
#include "resources/Resource_Manager.hpp"
#include "systems/Debug_UI_System.hpp"

#include <algorithm>
#include <cmath>
#include <exception>

namespace engine
{

    namespace
    {

        constexpr Asset_Type listed_types[] { Asset_Type::model, Asset_Type::material, Asset_Type::texture, Asset_Type::prefab,
                                              Asset_Type::scene, Asset_Type::sound,    Asset_Type::font,    Asset_Type::shader };

        ImTextureRef picture_of (std::uint32_t texture) { return ImTextureRef(ImTextureID(texture)); }

        /// "texture" to "Textures".
        std::string plural (Asset_Type type) { return to_label (to_text (type)) + "s"; }

    }

    bool Asset_Browser::has_selected () const { return selected && selections == services.debug_ui.get_selection_count (); }

    void Asset_Browser::select (const Asset & asset)
    {
        selected   = asset;
        selections = services.debug_ui.get_selection_count ();
    }

    std::vector< Asset > Asset_Browser::gather_assets ()
    {
        // Files appear and disappear while the program runs.
        if (ImGui::GetTime () >= next_scan)
        {
            files     = list_assets (services.resources.get_root ());
            next_scan = ImGui::GetTime () + 1.0;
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
        draw_types (assets);
        ImGui::EndChild ();

        ImGui::SameLine ();

        ImGui::BeginChild ("content");
        draw_bar  ();
        draw_grid (assets);
        ImGui::EndChild ();

        ui::end_panel ();
    }

    void Asset_Browser::draw_types (const std::vector< Asset > & assets)
    {
        const auto row = [&] (Icon icon, Tint tint, const std::string & name, std::ptrdiff_t count, bool is_on)
        {
            const ImVec2 corner = ImGui::GetCursorScreenPos ();
            const float  width  = ImGui::GetContentRegionAvail ().x, height = ui::em () * 1.75f;

            const bool pressed = ImGui::InvisibleButton (name.c_str (), { width, height });

            ImDrawList & list = *ImGui::GetWindowDrawList ();

            if (is_on || ImGui::IsItemHovered ()) list.AddRectFilled (corner, { corner.x + width, corner.y + height }, ui::color (tint, is_on ? 0.28f : 0.12f), ui::em () * 0.4f);

            const float text_y = corner.y + (height - ImGui::GetTextLineHeight ()) * 0.5f;
            const std::string number = std::to_string (count);

            ui::draw_icon (list, icon, { corner.x + ui::em () * 0.4f, corner.y + ui::em () * 0.33f }, ui::em () * 1.1f, ui::color (tint));
            list.AddText  ({ corner.x + ui::em () * 1.9f, text_y }, ui::color (ui::theme ().text), name.c_str ());
            list.AddText  ({ corner.x + width - ImGui::CalcTextSize (number.c_str ()).x - ui::em () * 0.4f, text_y }, ui::color (ui::theme ().dim), number.c_str ());

            return pressed;
        };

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
            if (filter[0] && asset.path.find (filter) == std::string::npos) continue;

            if (column++ % columns != 0) ImGui::SameLine ();

            draw_cell (asset, size);
        }

        if (column == 0) ui::hint ("Nothing here. Files that are copied to the assets folder appear by themselves.");

        ImGui::EndChild ();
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

            if (is_on || hovered) list.AddRect (corner, end, ui::color (look.tint, is_on ? 1.f : 0.6f), round, 2.f);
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

        ImGui::EndChild ();
    }

}
