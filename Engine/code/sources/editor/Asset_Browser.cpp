// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Asset_Browser.hpp"

#include "Asset_Drag.hpp"
#include "Thumbnails.hpp"
#include "audio/Audio.hpp"
#include "core/Log.hpp"
#include "editor/Editor.hpp"
#include "renderer/Material.hpp"
#include "renderer/Mesh.hpp"
#include "resources/Resource_Manager.hpp"

#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cmath>
#include <exception>

namespace engine
{

    namespace
    {

        constexpr Asset_Type listed_types[] { Asset_Type::texture, Asset_Type::model, Asset_Type::material, Asset_Type::prefab,
                                              Asset_Type::scene,   Asset_Type::sound, Asset_Type::shader };

        ImU32 color_of (Asset_Type type)
        {
            switch (type)
            {
                case Asset_Type::prefab: return IM_COL32( 70, 110, 170, 255);
                case Asset_Type::scene:  return IM_COL32( 70, 140, 100, 255);
                case Asset_Type::sound:  return IM_COL32( 60,  64,  80, 255);
                case Asset_Type::shader: return IM_COL32(130,  90, 150, 255);
                default:                 return IM_COL32( 60,  60,  60, 255);
            }
        }

        ImTextureRef picture_of (std::uint32_t texture) { return ImTextureRef(ImTextureID(texture)); }

    }

    Asset_Browser::Asset_Browser (Resource_Manager & given_resources, Audio & given_audio, Editor & given_editor)
    :
        resources(given_resources),
        audio    (given_audio    ),
        editor   (given_editor   )
    {
    }

    Asset_Browser::~Asset_Browser () = default;

    void Asset_Browser::draw ()
    {
        if (!thumbnails) thumbnails = std::make_unique< Thumbnails >(resources);

        thumbnails->begin_frame ();

        // Files appear and disappear while the program runs.
        if (ImGui::GetTime () >= next_scan)
        {
            files     = list_assets (resources.get_root ());
            next_scan = ImGui::GetTime () + 1.0;
        }

        std::vector< Asset > assets = files;
        for (const std::string & name : resources.material_names ()) assets.push_back ({ name, Asset_Type::material });

        if (selected && std::ranges::find (assets, *selected) == assets.end ()) selected.reset ();

        ImGui::BeginChild ("types", { 104.f, 0.f });
        draw_types (assets);
        ImGui::EndChild ();

        ImGui::SameLine ();

        ImGui::BeginChild ("grid", { selected ? -200.f : 0.f, 0.f });
        draw_grid (assets);
        ImGui::EndChild ();

        if (selected)
        {
            ImGui::SameLine ();
            ImGui::BeginChild ("details", { 0.f, 0.f });
            draw_details ();
            ImGui::EndChild ();
        }

        draw_popups ();
    }

    void Asset_Browser::draw_types (const std::vector< Asset > & assets)
    {
        if (ImGui::Selectable ("All", !shown)) shown.reset ();

        for (const Asset_Type type : listed_types)
        {
            const auto count = std::ranges::count (assets, type, &Asset::type);

            const std::string label = std::string(to_text (type)) + "s  " + std::to_string (count) + "###" + to_text (type);

            if (ImGui::Selectable (label.c_str (), shown == type)) shown = type;
        }
    }

    void Asset_Browser::draw_grid (const std::vector< Asset > & assets)
    {
        ImGui::SetNextItemWidth  (150.f);
        ImGui::InputTextWithHint ("##filter", "Filter by name", filter, sizeof(filter));
        ImGui::SameLine ();

        if (ImGui::Button ("New material")) { new_name[0] = 0; ImGui::OpenPopup ("new material"); }

        if (ImGui::BeginPopup ("new material"))
        {
            const bool copies = selected && selected->type == Asset_Type::material;

            ImGui::TextDisabled ("%s", copies ? ("Copy of " + selected->path).c_str () : "White, without textures");

            if (ImGui::IsWindowAppearing ()) ImGui::SetKeyboardFocusHere ();

            const bool entered = ImGui::InputTextWithHint ("##name", "Name", new_name, sizeof(new_name), ImGuiInputTextFlags_EnterReturnsTrue);

            ImGui::SameLine ();

            const auto names = resources.material_names ();
            const bool valid = new_name[0] && std::ranges::find (names, std::string(new_name)) == names.end ();

            ImGui::BeginDisabled (!valid);

            if ((ImGui::Button ("Create") || entered) && valid)
            {
                auto material = copies ? std::make_shared< Material >(*resources.material (selected->path)) : std::make_shared< Material >();
                if (!material->shader) material->shader = resources.shader ("lit");

                resources.add_material (new_name, material);

                selected = Asset{ new_name, Asset_Type::material };
                shown    = Asset_Type::material;

                ImGui::CloseCurrentPopup ();
            }

            ImGui::EndDisabled ();
            ImGui::EndPopup ();
        }

        ImGui::BeginChild ("cells");

        constexpr float cell = 72.f;

        const float gap     = ImGui::GetStyle ().ItemSpacing.x;
        const int   columns = std::max (int((ImGui::GetContentRegionAvail ().x + gap) / (cell + gap)), 1);

        int column = 0;

        for (const Asset & asset : assets)
        {
            if (asset.type == Asset_Type::other || (shown && asset.type != *shown)) continue;
            if (filter[0] && asset.path.find (filter) == std::string::npos) continue;

            if (column++ % columns != 0) ImGui::SameLine ();

            draw_cell (asset, cell);
        }

        if (column == 0) ImGui::TextDisabled ("Nothing here.");

        ImGui::EndChild ();
    }

    void Asset_Browser::draw_cell (const Asset & asset, float size)
    {
        ImGui::PushID (int(asset.type));
        ImGui::PushID (asset.path.c_str ());

        const float  text_height = ImGui::GetTextLineHeight ();
        const ImVec2 corner      = ImGui::GetCursorScreenPos ();

        if (ImGui::InvisibleButton ("cell", { size, size + text_height + 2.f })) selected = asset;

        offer_asset (asset);

        if (ImGui::IsItemHovered ())
        {
            ImGui::SetTooltip ("%s\n%s", asset.path.c_str (), to_text (asset.type));
            if (ImGui::IsMouseDoubleClicked (ImGuiMouseButton_Left)) activate (asset);
        }

        if (ImGui::IsItemVisible ())
        {
            draw_picture (asset, corner, size);

            ImDrawList & list = *ImGui::GetWindowDrawList ();

            if (selected == asset) list.AddRect ({ corner.x - 1.f, corner.y - 1.f }, { corner.x + size + 1.f, corner.y + size + 1.f }, IM_COL32(90, 160, 250, 255), 4.f, 2.f);

            const float y = corner.y + size + 2.f;

            list.PushClipRect ({ corner.x, y }, { corner.x + size, y + text_height }, true);
            list.AddText      ({ corner.x, y }, IM_COL32(210, 210, 210, 255), asset.get_name ().c_str ());
            list.PopClipRect  ();
        }

        ImGui::PopID ();
        ImGui::PopID ();
    }

    void Asset_Browser::draw_picture (const Asset & asset, const ImVec2 & corner, float size)
    {
        ImDrawList & list = *ImGui::GetWindowDrawList ();

        const ImVec2 end (corner.x + size, corner.y + size);

        list.AddRectFilled (corner, end, color_of (asset.type), 4.f);

        try
        {
            std::uint32_t picture = 0;

            if (asset.type == Asset_Type::texture)  picture = resources.any_texture (asset.path)->get_id ();
            if (asset.type == Asset_Type::model)    picture = thumbnails->model     (asset.path);
            if (asset.type == Asset_Type::material) picture = thumbnails->material  (asset.path);

            // The first row of an OpenGL texture is the one at the bottom.
            if (picture) list.AddImageRounded (picture_of (picture), corner, end, { 0.f, 1.f }, { 1.f, 0.f }, IM_COL32_WHITE, 4.f);

            if (asset.type == Asset_Type::sound)
            {
                // Loudest sample of each part of the sound.

                const std::vector< float > & samples = resources.sound (asset.path)->samples;

                constexpr std::size_t bars = 24;

                for (std::size_t i = 0; i < bars; ++i)
                {
                    const std::size_t first = samples.size () * i / bars, last = samples.size () * (i + 1) / bars;

                    float peak = 0.02f;
                    for (std::size_t s = first; s < last; s += 16) peak = std::max (peak, std::abs (samples[s]));

                    const float x = corner.x + 6.f + float(i) * (size - 12.f) / float(bars), half = std::min (peak, 1.f) * (size * 0.5f - 6.f);

                    list.AddRectFilled ({ x, corner.y + size * 0.5f - half }, { x + 1.6f, corner.y + size * 0.5f + half }, IM_COL32(120, 200, 230, 255));
                }
            }
        }
        catch (const std::exception & )
        {
            // A file that is not valid: the message is in the log when it is used.
            list.AddText ({ corner.x + 6.f, corner.y + 6.f }, IM_COL32(255, 120, 110, 255), "error");
        }

        if (asset.type == Asset_Type::prefab || asset.type == Asset_Type::scene || asset.type == Asset_Type::shader)
        {
            const std::string text = asset.type == Asset_Type::shader ? asset.path.substr (asset.path.find_last_of ('.')) : to_text (asset.type);
            const ImVec2      area = ImGui::CalcTextSize (text.c_str ());

            list.AddText ({ corner.x + (size - area.x) * 0.5f, corner.y + (size - area.y) * 0.5f }, IM_COL32_WHITE, text.c_str ());
        }
    }

    void Asset_Browser::activate (const Asset & asset)
    {
        switch (asset.type)
        {
            case Asset_Type::scene:
                if (editor.has_unsaved_changes ()) scene_to_open = asset.path;
                else                               editor.open (asset.path);
                break;

            case Asset_Type::sound:
                try                                      { audio.play (resources.sound (asset.path)); }
                catch (const std::exception & exception) { log_error ("%s", exception.what ()); }
                break;

            case Asset_Type::prefab:
            case Asset_Type::model:
                editor.place_and_select (asset);
                break;

            default: break;
        }
    }

    void Asset_Browser::draw_details ()
    {
        const Asset asset = *selected;

        ImGui::TextUnformatted (asset.get_name ().c_str ());
        ImGui::TextDisabled    ("%s", asset.type == Asset_Type::material ? "materials.json" : asset.path.c_str ());

        try
        {
            switch (asset.type)
            {
                case Asset_Type::texture:
                {
                    const auto texture = resources.any_texture (asset.path);
                    ImGui::Text  ("%d x %d", texture->get_width (), texture->get_height ());

                    const float width  = ImGui::GetContentRegionAvail ().x;
                    const float height = width * float(texture->get_height ()) / float(std::max (texture->get_width (), 1));
                    ImGui::Image (picture_of (texture->get_id ()), { width, height }, { 0.f, 1.f }, { 1.f, 0.f });
                    break;
                }

                case Asset_Type::model:
                {
                    const auto      mesh = resources.mesh (asset.path);
                    const glm::vec3 size = mesh->get_bounds ().get_size ();
                    ImGui::Text ("%d triangles", mesh->get_index_count () / 3);
                    ImGui::Text ("%.2f x %.2f x %.2f", double(size.x), double(size.y), double(size.z));
                    if (ImGui::Button ("Place")) activate (asset);
                    break;
                }

                case Asset_Type::prefab: if (ImGui::Button ("Place")) activate (asset); break;
                case Asset_Type::scene:  if (ImGui::Button ("Open"))  activate (asset); break;

                case Asset_Type::sound:
                    ImGui::Text ("%.2f s", double(resources.sound (asset.path)->samples.size ()) / Mixer::rate);
                    if (ImGui::Button ("Play")) activate (asset);
                    break;

                case Asset_Type::material:
                {
                    ImGui::PushItemWidth (100.f);
                    editor.edit_material (*resources.material (asset.path));
                    ImGui::PopItemWidth  ();
                    break;
                }

                default: break;
            }
        }
        catch (const std::exception & exception)
        {
            ImGui::TextWrapped ("%s", exception.what ());
        }
    }

    void Asset_Browser::draw_popups ()
    {
        if (!scene_to_open.empty () && !ImGui::IsPopupOpen ("Unsaved changes")) ImGui::OpenPopup ("Unsaved changes");

        if (!ImGui::BeginPopupModal ("Unsaved changes", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;

        ImGui::Text ("The changes in this scene are not saved.\nOpening %s loses them.", scene_to_open.c_str ());

        const bool opens = ImGui::Button ("Open and lose them");
        ImGui::SameLine ();
        const bool stays = ImGui::Button ("Cancel");

        if (opens) editor.open (scene_to_open);

        if (opens || stays) { scene_to_open.clear (); ImGui::CloseCurrentPopup (); }

        ImGui::EndPopup ();
    }

}
