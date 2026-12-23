// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Stats_View.hpp"

#include "Widgets.hpp"
#include "components/Box_Collider.hpp"
#include "components/Character.hpp"
#include "components/Joint.hpp"
#include "components/Rigid_Body.hpp"
#include "components/Shape_Collider.hpp"
#include "core/Kernel.hpp"
#include "ecs/Registry.hpp"
#include "renderer/Renderer.hpp"
#include "systems/Collision_System.hpp"
#include "systems/Physics_System.hpp"

#include <algorithm>
#include <cstdio>

namespace engine
{

    namespace
    {

        /// A number with its name under it.
        void draw_tile (Icon icon, Tint tint, const char * name, const char * value, const char * help, float width)
        {
            const float  height = ui::em () * 3.1f;
            const ImVec2 corner = ImGui::GetCursorScreenPos ();

            ImGui::Dummy ({ width, height });
            if (help && ImGui::IsItemHovered ()) ImGui::SetTooltip ("%s", help);

            ImDrawList & list = *ImGui::GetWindowDrawList ();

            list.AddRectFilled (corner, { corner.x + width, corner.y + height }, ui::color (tint, 0.13f), ui::em () * 0.5f);
            ui::draw_icon      (list, icon, { corner.x + ui::em () * 0.5f, corner.y + ui::em () * 0.55f }, ui::em () * 1.1f, ui::color (tint));

            list.PushClipRect (corner, { corner.x + width, corner.y + height }, true);
            ImGui::PushFont   (ui::bold (), ImGui::GetStyle ().FontSizeBase * 1.15f);
            list.AddText      ({ corner.x + ui::em () * 1.75f, corner.y + ui::em () * 0.3f }, ui::color (ui::theme ().text), value);
            ImGui::PopFont    ();
            list.AddText      ({ corner.x + ui::em () * 0.5f, corner.y + ui::em () * 1.75f }, ui::color (ui::theme ().dim), name);
            list.PopClipRect  ();
        }

    }

    void Stats_View::add_frame (float delta_time)
    {
        frame_times[frame_index] = delta_time * 1000.f;
        frame_index = (frame_index + 1) % frame_times.size ();
    }

    void Stats_View::draw_graph () const
    {
        const float  height = ui::em () * 4.f, width = ImGui::GetContentRegionAvail ().x;
        const ImVec2 corner = ImGui::GetCursorScreenPos ();

        ImGui::Dummy ({ width, height });

        ImDrawList & list = *ImGui::GetWindowDrawList ();
        list.AddRectFilled (corner, { corner.x + width, corner.y + height }, ui::color (ui::theme ().deep), ui::em () * 0.4f);

        constexpr float top = 34.f;                         // milliseconds

        const float each = width / float(frame_times.size ());

        for (std::size_t i = 0; i < frame_times.size (); ++i)
        {
            const float milliseconds = frame_times[(frame_index + i) % frame_times.size ()];
            const float part         = std::clamp (milliseconds / top, 0.02f, 1.f);
            const float x            = corner.x + float(i) * each;

            // The slower, the further in the gradient.
            list.AddRectFilled ({ x, corner.y + height * (1.f - part) }, { x + std::max (each - 0.5f, 1.f), corner.y + height }, ui::color (ui::theme ().along_gradient (0.1f + part * 0.9f)));
        }

        const float line = corner.y + height * (1.f - 1000.f / 60.f / top);
        list.AddLine ({ corner.x, line }, { corner.x + width, line }, ui::color (ui::theme ().text, 0.35f), ui::px (1.f));

        // Over a plate, because the bars can have any colour.
        const ImVec2 size = ImGui::CalcTextSize ("60 FPS"), place { corner.x + ui::em () * 0.4f, line - size.y - ui::px (2.f) };
        list.AddRectFilled ({ place.x - ui::px (3.f), place.y }, { place.x + size.x + ui::px (3.f), place.y + size.y }, ui::color (ui::theme ().deep, 0.8f), ui::px (3.f));
        list.AddText       (place, ui::color (ui::theme ().text), "60 FPS");
    }

    void Stats_View::draw (bool & open)
    {
        if (!ui::begin_panel ("Stats", Icon::stats, Tint::red, &open)) { ui::end_panel (); return; }

        const float fps = services.kernel.get_fps ();

        ImGui::PushFont (ui::bold (), ImGui::GetStyle ().FontSizeBase * 1.7f);
        ImGui::Text     ("%.0f FPS", double(fps));
        ImGui::PopFont  ();
        ImGui::SameLine ();
        ImGui::TextDisabled ("%.2f ms", fps > 0.f ? 1000.0 / double(fps) : 0.0);

        draw_graph ();
        ImGui::Spacing ();

        // As many tiles in a row as fit.

        const float gap     = ImGui::GetStyle ().ItemSpacing.x, available = ImGui::GetContentRegionAvail ().x;
        const int   columns = std::max (int((available + gap) / (ui::em () * 7.f + gap)), 1);
        const float width   = (available - gap * float(columns - 1)) / float(columns);

        int  count = 0;
        char value[64];

        const auto tile = [&] (Icon icon, Tint tint, const char * name, const char * help = nullptr)
        {
            if (count++ % columns != 0) ImGui::SameLine ();
            draw_tile (icon, tint, name, value, help, width);
        };

        // While the game is stopped those systems do not run, and what they know can be of another scene.
        const bool        runs      = services.kernel.is_simulation_running ();
        const std::size_t colliders = services.registry.count< Box_Collider > () + services.registry.count< Shape_Collider > () + services.registry.count< Character > ();
        const std::size_t bodies    = runs ? services.physics_system.get_body_count () : services.registry.count< Rigid_Body > ();

        std::snprintf (value, sizeof(value), "%zu", services.registry.alive_count ());
        tile (Icon::hierarchy, Tint::teal, "Entities");
        std::snprintf (value, sizeof(value), "%u", services.renderer.get_draw_calls ());
        tile (Icon::layout, Tint::blue, "Draw calls", "Shadows included.");
        std::snprintf (value, sizeof(value), "%u", services.renderer.get_triangles ());
        tile (Icon::shader, Tint::violet, "Triangles");
        std::snprintf (value, sizeof(value), "%u / %u", services.renderer.get_submitted () - services.renderer.get_culled (), services.renderer.get_submitted ());
        tile (Icon::cube, Tint::green, "Objects seen", "The ones that the camera does not see are not drawn.");
        std::snprintf (value, sizeof(value), "%zu / %zu", runs ? services.physics_system.get_awake_count () : std::size_t(0), bodies);
        tile (Icon::body, Tint::red, "Bodies awake");
        std::snprintf (value, sizeof(value), "%zu", runs ? services.physics_system.get_joint_count () : services.registry.count< Joint > ());
        tile (Icon::link, Tint::violet, "Joints");
        std::snprintf (value, sizeof(value), "%zu", colliders);
        tile (Icon::collider, Tint::orange, "Colliders");
        std::snprintf (value, sizeof(value), "%zu", runs ? services.collision_system.get_pair_tests () : std::size_t(0));
        tile (Icon::copy, Tint::yellow, "Box tests", "Only the boxes whose x ranges overlap are tested, instead of every possible pair.");

        ImGui::Spacing       ();
        ImGui::SeparatorText ("Time of each system");

        float longest = 0.5f;
        for (const Kernel::Task_Timing & timing : services.kernel.get_task_timings ()) longest = std::max (longest, timing.milliseconds);

        for (const Kernel::Task_Timing & timing : services.kernel.get_task_timings ())
        {
            const ImVec2 corner = ImGui::GetCursorScreenPos ();
            const float  height = ImGui::GetTextLineHeight () + ui::px (4.f), room = ImGui::GetContentRegionAvail ().x;
            const float  part   = std::clamp (timing.milliseconds / longest, 0.f, 1.f);

            ImDrawList & list = *ImGui::GetWindowDrawList ();

            list.AddRectFilled (corner, { corner.x + std::max (room * part, ui::px (2.f)), corner.y + height }, ui::color (ui::theme ().along_gradient (part), 0.45f), ui::px (4.f));
            list.AddText       ({ corner.x + ui::em () * 0.4f, corner.y + ui::px (2.f) }, ui::color (ui::theme ().text), timing.task->get_name ().c_str ());

            std::snprintf (value, sizeof(value), "%.3f ms", double(timing.milliseconds));
            list.AddText ({ corner.x + room - ImGui::CalcTextSize (value).x - ui::px (4.f), corner.y + ui::px (2.f) }, ui::color (ui::theme ().text), value);

            ImGui::Dummy ({ room, height });
            if (ImGui::IsItemHovered ()) ImGui::SetTooltip ("Priority %d", timing.task->get_priority ());
        }

        ui::end_panel ();
    }

}
