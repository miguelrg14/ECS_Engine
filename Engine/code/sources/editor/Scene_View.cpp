// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Scene_View.hpp"

#include "Inspector_View.hpp"

#include "Asset_Drag.hpp"
#include "Widgets.hpp"
#include "core/Window.hpp"
#include "editor/Editor.hpp"
#include "systems/Debug_UI_System.hpp"
#include "systems/Render_System.hpp"

#include <algorithm>
#include <cmath>

namespace engine
{

    void Scene_View::draw (bool & open, float delta_time)
    {
        ImGui::PushStyleVar (ImGuiStyleVar_WindowPadding, { 0.f, 0.f });

        const ImGuiWindowFlags flags = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoNav;

        const bool visible = ui::begin_panel ("Scene", Icon::scene, Tint::yellow, &open, flags);

        ImGui::PopStyleVar ();

        if (!visible)
        {
            services.debug_ui.set_area ({});
            ui::end_panel ();
            return;
        }

        const ImVec2 cursor = ImGui::GetCursorScreenPos ();
        const ImVec2 room   = ImGui::GetContentRegionAvail ();

        // Whole pixels, so that each one of the texture is one of the screen.
        const ImVec2 corner (std::floor (cursor.x), std::floor (cursor.y));
        const ImVec2 size   (std::floor (std::max (room.x, 16.f)), std::floor (std::max (room.y, 16.f)));
        const ImVec2 end    (corner.x + size.x, corner.y + size.y);

        wanted_width  = int(size.x);
        wanted_height = int(size.y);

        ImDrawList & list = *ImGui::GetWindowDrawList ();

        // The first row of an OpenGL texture is the one at the bottom.
        if (target.get_texture ()) list.AddImage (ImTextureRef(ImTextureID(target.get_texture ())), corner, end, { 0.f, 1.f }, { 1.f, 0.f });

        ImGui::SetNextItemAllowOverlap ();
        ImGui::InvisibleButton ("canvas", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);

        View_Area area { { corner.x, corner.y }, { size.x, size.y } };

        area.hovered = ImGui::IsItemHovered () || ImGui::IsItemActive ();
        area.focused = ImGui::IsWindowFocused ();
        area.scale   = services.window.get_screen_scale ();

        // With the right button too, so that the keys that fly the camera are for it.
        if (ImGui::IsItemHovered () && ImGui::IsMouseClicked (ImGuiMouseButton_Right)) ImGui::SetWindowFocus ();

        services.debug_ui.set_area (area);

        for (const Asset_Type type : { Asset_Type::model, Asset_Type::prefab, Asset_Type::material, Asset_Type::sound, Asset_Type::texture })
        {
            if (const auto asset = accept_asset (type)) services.editor.drop (*asset);
        }

        if (const auto asset = accept_asset (Asset_Type::scene)) workspace.open_scene (asset->path);

        // A script goes to the object it is dropped on, or to all the selected ones if that is one of them.
        if (const auto asset = accept_asset (Asset_Type::script))
        {
            const Entity under = services.editor.get_under_mouse ();

            if (services.registry.valid (under))
            {
                if (!std::ranges::count (services.debug_ui.get_selection (), under)) services.debug_ui.set_selected (under);

                add_script_file (services, asset->path, services.debug_ui.get_selection ());
            }
        }

        list.PushClipRect (corner, end, true);

        services.debug_ui.draw_overlays (area);
        services.editor  .draw_in_view  (area, delta_time);

        draw_options ();

        // While the game runs, the frame moves: changes made now are lost when it stops.

        const float line = std::max (ui::em () * 0.18f, ui::px (2.f));

        if (services.editor.is_playing ()) ui::draw_moving_border (list, { corner.x + line * 0.5f, corner.y + line * 0.5f }, { end.x - line * 0.5f, end.y - line * 0.5f }, line);
        else if (services.editor.get_mode () == Editor::Mode::paused) list.AddRect (corner, end, ui::color (Tint::yellow), 0.f, line);

        list.PopClipRect ();

        ui::end_panel ();
    }

    void Scene_View::draw_options ()
    {
        const ImVec2 corner = ImGui::GetWindowPos ();
        const ImVec2 inside = ImGui::GetWindowContentRegionMin ();
        const float  gap    = ui::em () * 0.7f, side = ImGui::GetFrameHeight ();

        ImGui::SetCursorScreenPos ({ corner.x + inside.x + gap, corner.y + inside.y + gap });

        const ImVec2 place = ImGui::GetCursorScreenPos ();
        ImGui::GetWindowDrawList ()->AddRectFilled (place, { place.x + side, place.y + side }, ui::color (ui::theme ().window, 0.85f), ImGui::GetStyle ().FrameRounding);

        if (ui::icon_button ("options", Icon::eye, Tint::yellow, "What is shown")) ImGui::OpenPopup ("options");

        ImGui::SetNextWindowSize ({ ui::em () * 17.f, 0.f });

        if (!ImGui::BeginPopup ("options")) return;

        ui::toggle ("Names",         services.editor.get_show_labels ());
        ui::toggle ("Interface",     services.editor.get_show_ui ());
        ui::toggle ("Colliders",     services.debug_ui.get_show_colliders ());

        if (services.debug_ui.get_show_colliders ())
        {
            // The colours of the boxes.
            ImGui::TextColored ({ 0.95f, 0.35f, 0.30f, 1.f }, "static");
            ImGui::SameLine (); ImGui::TextColored ({ 0.35f, 0.90f, 0.40f, 1.f }, "dynamic");
            ImGui::SameLine (); ImGui::TextColored ({ 1.00f, 0.85f, 0.20f, 1.f }, "trigger");
            ImGui::SameLine (); ImGui::TextColored ({ 0.35f, 0.65f, 1.00f, 1.f }, "rigid");
        }

        bool wireframe = services.render_system.is_wireframe ();
        if (ui::toggle ("Wireframe", wireframe)) services.render_system.set_wireframe (wireframe);

        ui::toggle ("Shadow areas", services.render_system.get_environment ().environment.show_cascades);

        bool vsync = services.window.is_vsync ();
        if (ui::toggle ("Vsync", vsync)) services.window.set_vsync (vsync);

        ImGui::Separator ();
        ui::drag ("Camera speed", services.editor.get_camera_speed (), 0.1f, 0.5f, 100.f, "%.1f");

        ImGui::EndPopup ();
    }

    void Scene_View::draw_over_screen () const
    {
        if (!target.get_texture ()) return;

        const ImGuiViewport & screen = *ImGui::GetMainViewport ();

        ImGui::GetBackgroundDrawList ()->AddImage (ImTextureRef(ImTextureID(target.get_texture ())), screen.Pos, { screen.Pos.x + screen.Size.x, screen.Pos.y + screen.Size.y }, { 0.f, 1.f }, { 1.f, 0.f });
    }

    void Scene_View::apply_size ()
    {
        if (wanted_width == 0) return;                      // the window was not seen in this frame

        target.resize (wanted_width, wanted_height);
        services.render_system.set_output (Render_System::Output{ target.get_buffer (), target.get_width (), target.get_height () });

        wanted_width = 0;
    }

    void Scene_View::prepare ()
    {
        if (!target.get_texture ()) target.resize (int(services.window.get_width ()), int(services.window.get_height ()));

        services.render_system.set_output (Render_System::Output{ target.get_buffer (), target.get_width (), target.get_height () });
    }

}
