// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "editor/Ui_Handles.hpp"

#include "Widgets.hpp"

#include "components/Transform.hpp"
#include "components/Ui_Components.hpp"

#include <imgui.h>

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <cmath>

namespace engine
{

    namespace
    {

        constexpr float snap_reach = 7.f;           // pixels at 100 %

        ImVec2 to_im (const glm::vec2 & point) { return { point.x, point.y }; }

    }

    Ui_Snap find_snap (const std::vector< float > & points, const std::vector< float > & lines, float reach)
    {
        Ui_Snap best;

        for (const float point : points)
        {
            for (const float line : lines)
            {
                if (std::abs (line - point) > reach || (best.found && std::abs (line - point) >= std::abs (best.offset))) continue;

                best = { line - point, line, true };
            }
        }

        return best;
    }

    void Ui_Handles::grab (Entity entity, const Ui_Screen & screen)
    {
        const Ui_Item * item  = screen.find (entity);
        const ImVec2    mouse = ImGui::GetIO ().MousePos;

        if (item && !item->placed) drag = Drag{ entity, item->rect, { mouse.x, mouse.y }, { 0, 0 }, false };
    }

    bool Ui_Handles::update (Registry & registry, Entity entity, const std::vector< Entity > & together, const Ui_Screen & screen, const View_Area & area, bool can_start)
    {
        clicked = false;

        const Ui_Item * item = screen.find (entity);

        if (!item) { drag.reset (); return false; }

        if (drag && drag->entity != entity) drag.reset ();

        ImDrawList    & list  = *ImGui::GetWindowDrawList ();
        const ImVec2    point = ImGui::GetIO ().MousePos;
        const glm::vec2 mouse (point.x, point.y);

        const glm::vec2 from = area.position + item->rect.position;
        const glm::vec2 to   = from + item->rect.size;
        const glm::vec2 half = (to - from) * 0.5f;

        const float radius = ui::em () * 0.32f;
        const ImU32 color  = ui::color (Tint::pink);

        list.AddRect (to_im (from), to_im (to), IM_COL32(10, 8, 20, 160), 0.f, 4.f * area.scale);
        list.AddRect (to_im (from), to_im (to), color, 0.f, 2.f * area.scale);

        bool       over = false;
        glm::ivec2 side (0);

        if (!item->placed)
        {
            for (int y = -1; y <= 1; ++y)
            {
                for (int x = -1; x <= 1; ++x)
                {
                    if (x == 0 && y == 0) continue;

                    // The ones in the middle of a side need room.
                    if ((x == 0 && half.x < radius * 4.f) || (y == 0 && half.y < radius * 4.f)) continue;

                    const glm::vec2 center = from + half + half * glm::vec2(x, y);
                    const bool      hot    = drag ? drag->side == glm::ivec2(x, y) : can_start && glm::all (glm::lessThan (glm::abs (mouse - center), glm::vec2(radius * 1.6f)));

                    if (hot) { over = true; side = { x, y }; }

                    list.AddCircleFilled (to_im (center), hot ? radius * 1.35f : radius, hot ? color : IM_COL32_WHITE);
                    list.AddCircle       (to_im (center), hot ? radius * 1.35f : radius, color, 0, 2.f * area.scale);
                }
            }
        }

        const bool inside = can_start && item->rect.contains (mouse - area.position);

        if (over || (drag && drag->side != glm::ivec2(0)))
        {
            const glm::ivec2 way = drag ? drag->side : side;
            ImGui::SetMouseCursor (way.x == 0 ? ImGuiMouseCursor_ResizeNS : way.y == 0 ? ImGuiMouseCursor_ResizeEW : way.x == way.y ? ImGuiMouseCursor_ResizeNWSE : ImGuiMouseCursor_ResizeNESW);
        }
        else if ((drag && drag->moved) || (inside && !item->placed)) ImGui::SetMouseCursor (ImGuiMouseCursor_ResizeAll);

        if (!drag && (over || inside) && ImGui::IsMouseClicked (ImGuiMouseButton_Left)) drag = Drag{ entity, item->rect, mouse, side, false };

        if (!drag) return over;

        if (!ImGui::IsMouseDown (ImGuiMouseButton_Left))
        {
            clicked = !drag->moved && drag->side == glm::ivec2(0);
            drag.reset ();
            return true;
        }

        if (glm::distance (mouse, drag->mouse) > 3.f * area.scale) drag->moved = true;

        if (drag->moved && !item->placed) apply (registry, *item, together, screen, area);

        return true;
    }

    void Ui_Handles::apply (Registry & registry, const Ui_Item & item, const std::vector< Entity > & together, const Ui_Screen & screen, const View_Area & area)
    {
        const ImGuiIO & io    = ImGui::GetIO ();
        const glm::vec2 shift = glm::vec2(io.MousePos.x, io.MousePos.y) - drag->mouse;

        Ui_Rect rect = drag->start;

        const auto displace = [&] (int axis, float by)
        {
            const int side = drag->side[axis];

            if (drag->side == glm::ivec2(0)) rect.position[axis] += by;
            else if (side > 0)               rect.size[axis]     += by;
            else if (side < 0)             { rect.position[axis] += by; rect.size[axis] -= by; }
        };

        displace (0, shift.x);
        displace (1, shift.y);

        // Stops at the sides and the middle of its parent and of its siblings. With Alt, it does not.

        const Entity parent = registry.get< Transform >(item.entity).parent;

        for (int axis = 0; axis < 2 && !io.KeyAlt; ++axis)
        {
            std::vector< float > points, lines;

            const auto add_lines = [&] (const Ui_Rect & other) { for (const float part : { 0.f, 0.5f, 1.f }) lines.push_back (other.position[axis] + other.size[axis] * part); };

            add_lines (item.parent);

            for (const Ui_Item & other : screen.items)
            {
                if (other.entity != item.entity && std::ranges::find (together, other.entity) == together.end () && registry.get< Transform >(other.entity).parent == parent) add_lines (other.rect);
            }

            const int side = drag->side[axis];

            if (drag->side == glm::ivec2(0)) for (const float part : { 0.f, 0.5f, 1.f }) points.push_back (rect.position[axis] + rect.size[axis] * part);
            else if (side != 0)              points.push_back (rect.position[axis] + (side > 0 ? rect.size[axis] : 0.f));

            const Ui_Snap snap = find_snap (points, lines, snap_reach * area.scale);

            if (!snap.found) continue;

            displace (axis, snap.offset);

            const float line = area.position[axis] + snap.line;

            if (axis == 0) ImGui::GetWindowDrawList ()->AddLine ({ line, area.position.y }, { line, area.position.y + area.size.y }, ui::color (Tint::yellow, 0.8f), 1.5f * area.scale);
            else           ImGui::GetWindowDrawList ()->AddLine ({ area.position.x, line }, { area.position.x + area.size.x, line }, ui::color (Tint::yellow, 0.8f), 1.5f * area.scale);
        }

        for (int axis = 0; axis < 2; ++axis)
        {
            if (rect.size[axis] >= 2.f) continue;

            if (drag->side[axis] < 0) rect.position[axis] = drag->start.end ()[axis] - 2.f;
            rect.size[axis] = 2.f;
        }

        Ui_Element & element = registry.get< Ui_Element >(item.entity);

        fit_element (element, rect, item.parent, item.scale);

        element.position = glm::round (element.position * 2.f) * 0.5f;
        element.size     = glm::round (element.size     * 2.f) * 0.5f;
    }

}
