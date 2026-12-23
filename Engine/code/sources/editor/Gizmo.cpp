// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "editor/Gizmo.hpp"

#include <imgui.h>

#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/matrix.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace engine
{

    namespace
    {

        constexpr float pixels_long  = 90.f;            // both at 100 %, times the scale of the area
        constexpr float pixels_reach = 8.f;             // how near the mouse has to be

        const ImU32 colors[] = { IM_COL32(235, 80, 75, 255), IM_COL32(125, 210, 85, 255), IM_COL32(80, 140, 245, 255), IM_COL32(230, 230, 230, 255) };
        const ImU32 active   = IM_COL32(255, 200, 60, 255);

        float distance_to_segment (const glm::vec2 & p, const glm::vec2 & a, const glm::vec2 & b)
        {
            const glm::vec2 ab     = b - a;
            const float     length = glm::dot (ab, ab);
            const float     t      = length > 0.f ? glm::clamp (glm::dot (p - a, ab) / length, 0.f, 1.f) : 0.f;

            return glm::distance (p, a + ab * t);
        }

        glm::quat rotation_of (const glm::mat4 & matrix)
        {
            return glm::quat_cast (glm::mat3(glm::normalize (glm::vec3(matrix[0])), glm::normalize (glm::vec3(matrix[1])), glm::normalize (glm::vec3(matrix[2]))));
        }

    }

    std::optional< float > Gizmo::closest_on_line (const Ray & ray, const glm::vec3 & origin, const glm::vec3 & direction)
    {
        const glm::vec3 between = origin - ray.origin;
        const float     cosine  = glm::dot (direction, ray.direction);
        const float     sine2   = 1.f - cosine * cosine;

        if (sine2 < 1e-4f) return std::nullopt;

        return (cosine * glm::dot (between, ray.direction) - glm::dot (between, direction)) / sine2;
    }

    std::optional< glm::vec3 > Gizmo::hit_plane (const Ray & ray, const glm::vec3 & origin, const glm::vec3 & normal)
    {
        const float speed = glm::dot (ray.direction, normal);

        if (std::abs (speed) < 1e-4f) return std::nullopt;

        const float distance = glm::dot (origin - ray.origin, normal) / speed;

        if (distance < 0.f) return std::nullopt;

        return ray.at (distance);
    }

    bool Gizmo::update (Transform & transform, const glm::mat4 & parent, const glm::mat4 & view, const glm::mat4 & projection, const View_Area & area, bool can_start)
    {
        const ImGuiIO & io    = ImGui::GetIO ();
        const glm::vec2 mouse (io.MousePos.x, io.MousePos.y);

        const auto project = [&] (const glm::vec3 & point) -> std::optional< glm::vec2 >
        {
            const glm::vec4 clip = projection * view * glm::vec4(point, 1.f);
            if (clip.w < 0.05f) return std::nullopt;                                // behind the camera
            return area.to_screen (glm::vec2(clip) / clip.w);
        };

        const glm::vec3 origin = glm::vec3(parent * glm::vec4(transform.position, 1.f));
        const auto      center = project (origin);

        if (!center) { drag.reset (); return false; }

        // World units that take the wanted pixels at that distance.
        const float depth = -(view * glm::vec4(origin, 1.f)).z;
        const float reach = pixels_reach * area.scale;
        const float size  = pixels_long * area.scale * 2.f * depth / (projection[1][1] * area.size.y);

        std::array< glm::vec3, 3 > axes { glm::vec3(1.f, 0.f, 0.f), glm::vec3(0.f, 1.f, 0.f), glm::vec3(0.f, 0.f, 1.f) };

        if (local || mode == Mode::scale)
        {
            const glm::quat rotation = rotation_of (parent) * transform.rotation;
            for (glm::vec3 & axis : axes) axis = rotation * axis;
        }

        // ---- Which handle is under the mouse, and the lines to draw.

        const glm::vec3 camera = glm::vec3(glm::inverse (view)[3]);

        std::array< std::vector< glm::vec2 >, 3 > lines;
        int   over    = -1;
        float nearest = reach;

        for (int axis = 0; axis < 3; ++axis)
        {
            if (mode == Mode::rotate)
            {
                // Circle around the axis; only the half that faces the camera.
                const glm::vec3 u = axes[std::size_t(axis + 1) % 3], v = axes[std::size_t(axis + 2) % 3];

                for (int i = 0; i <= 64; ++i)
                {
                    const float     angle = float(i) / 64.f * glm::two_pi< float >();
                    const glm::vec3 arm   = u * std::cos (angle) + v * std::sin (angle);

                    const auto point = glm::dot (arm, camera - origin) >= -0.05f * glm::distance (camera, origin) ? project (origin + arm * size) : std::nullopt;

                    // NaN cuts the line in two.
                    lines[std::size_t(axis)].push_back (point.value_or (glm::vec2(NAN)));
                }
            }
            else if (const auto tip = project (origin + axes[std::size_t(axis)] * size))
            {
                lines[std::size_t(axis)] = { *center, *tip };
            }

            for (std::size_t i = 1; i < lines[std::size_t(axis)].size (); ++i)
            {
                const float distance = distance_to_segment (mouse, lines[std::size_t(axis)][i - 1], lines[std::size_t(axis)][i]);

                if (distance < nearest) { nearest = distance; over = axis; }        // false with NaN
            }
        }

        if (mode == Mode::scale && glm::distance (mouse, *center) < reach) over = 3;

        // ---- Start, continue or end the drag.

        const Ray ray = ray_through_screen (area.to_unit (mouse), view, projection);

        if (!drag && can_start && over >= 0 && ImGui::IsMouseClicked (ImGuiMouseButton_Left))
        {
            Drag start { over, transform, parent, origin, over < 3 ? axes[std::size_t(over)] : glm::vec3(0.f), 0.f, glm::vec3(0.f), mouse };

            bool valid = true;

            if (over < 3 && mode == Mode::rotate)
            {
                const auto hit = hit_plane (ray, origin, start.direction);
                valid = hit && glm::distance (*hit, origin) > 1e-4f;
                if (valid) start.arm = glm::normalize (*hit - origin);
            }
            else if (over < 3)
            {
                const auto along = closest_on_line (ray, origin, start.direction);
                valid = along.has_value ();
                if (valid) start.along = *along;
            }

            if (valid) drag = start;
        }

        if (drag && !ImGui::IsMouseDown (ImGuiMouseButton_Left)) drag.reset ();
        if (drag) apply (transform, ray, mouse, size, area.scale);

        // ---- Draw.

        ImDrawList & canvas = *ImGui::GetWindowDrawList ();

        for (int axis = 0; axis < 3; ++axis)
        {
            const auto & line        = lines[std::size_t(axis)];
            const bool   highlighted = drag ? drag->axis == axis : can_start && over == axis;
            const ImU32  color       = highlighted ? active : colors[axis];

            for (std::size_t i = 1; i < line.size (); ++i)
            {
                if (std::isnan (line[i - 1].x) || std::isnan (line[i].x)) continue;

                canvas.AddLine ({ line[i - 1].x, line[i - 1].y }, { line[i].x, line[i].y }, color, (highlighted ? 4.f : 3.f) * area.scale);
            }

            if (mode == Mode::rotate || line.empty ()) continue;

            const glm::vec2 tip = line.back ();

            if (mode == Mode::move)
            {
                const glm::vec2 along  = glm::distance (tip, *center) > 1.f ? glm::normalize (tip - *center) : glm::vec2(0.f, -1.f);
                const glm::vec2 across (-along.y, along.x);
                const glm::vec2 a = tip + along * (14.f * area.scale), b = tip + across * (6.f * area.scale), c = tip - across * (6.f * area.scale);

                canvas.AddTriangleFilled ({ a.x, a.y }, { b.x, b.y }, { c.x, c.y }, color);
            }
            else
            {
                const float half = 6.f * area.scale;
                canvas.AddRectFilled ({ tip.x - half, tip.y - half }, { tip.x + half, tip.y + half }, color);
            }
        }

        if (mode == Mode::scale)
        {
            const bool highlighted = drag ? drag->axis == 3 : can_start && over == 3;
            const float half = 7.f * area.scale;
            canvas.AddRectFilled ({ center->x - half, center->y - half }, { center->x + half, center->y + half }, highlighted ? active : colors[3]);
        }

        return drag || over >= 0;
    }

    Transform Gizmo::follow (const Transform & leader_start, const Transform & leader, const glm::mat4 & leader_parent,
                             const Transform & start, const glm::mat4 & parent)
    {
        const glm::mat4 change = leader_parent * leader.get_local_matrix () * glm::inverse (leader_parent * leader_start.get_local_matrix ());

        Transform result = start;

        result.position = glm::vec3(glm::inverse (parent) * change * parent * glm::vec4(start.position, 1.f));

        const glm::quat around = rotation_of (leader_parent), own = rotation_of (parent);
        const glm::quat turn   = around * leader.rotation * glm::inverse (leader_start.rotation) * glm::inverse (around);

        result.rotation = glm::normalize (glm::inverse (own) * turn * own * start.rotation);

        // Each one along its own axes: anything else would bend them.
        for (int axis = 0; axis < 3; ++axis) if (leader_start.scale[axis] != 0.f) result.scale[axis] *= leader.scale[axis] / leader_start.scale[axis];

        return result;
    }

    void Gizmo::apply (Transform & transform, const Ray & ray, const glm::vec2 & mouse, float size, float scale) const
    {
        const Drag & from = *drag;

        const auto snapped = [in_steps = snaps != ImGui::GetIO ().KeyCtrl] (float value, float step)
        {
            return in_steps && step > 0.f ? std::round (value / step) * step : value;
        };

        switch (mode)
        {
            case Mode::move:
            {
                const auto along = closest_on_line (ray, from.origin, from.direction);
                if (!along) return;

                const glm::vec3 world = from.origin + from.direction * snapped (*along - from.along, move_step);

                transform.position = glm::vec3(glm::inverse (from.parent) * glm::vec4(world, 1.f));
                return;
            }

            case Mode::rotate:
            {
                const auto hit = hit_plane (ray, from.origin, from.direction);
                if (!hit || glm::distance (*hit, from.origin) < 1e-4f) return;

                const glm::vec3 arm   = glm::normalize (*hit - from.origin);
                const float     angle = std::atan2 (glm::dot (glm::cross (from.arm, arm), from.direction), glm::dot (from.arm, arm));

                const glm::quat turn   = glm::angleAxis (glm::radians (snapped (glm::degrees (angle), angle_step)), from.direction);
                const glm::quat parent = rotation_of (from.parent);

                transform.rotation = glm::normalize (glm::inverse (parent) * turn * parent * from.start.rotation);
                return;
            }

            case Mode::scale:
            {
                if (from.axis == 3)
                {
                    const float factor = std::max (snapped (1.f + (mouse.x - from.mouse.x) / (100.f * scale), scale_step), 0.01f);
                    transform.scale = from.start.scale * factor;
                    return;
                }

                const auto along = closest_on_line (ray, from.origin, from.direction);
                if (!along) return;

                const float factor = std::max (snapped (1.f + (*along - from.along) / size, scale_step), 0.01f);
                transform.scale[from.axis] = from.start.scale[from.axis] * factor;
                return;
            }
        }
    }

}
