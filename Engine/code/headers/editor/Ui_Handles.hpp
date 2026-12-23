// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "ecs/Registry.hpp"
#include "editor/View_Area.hpp"
#include "ui/Ui_Layout.hpp"

#include <optional>
#include <vector>

#include <glm/vec2.hpp>

namespace engine
{

    /// A side or the middle of another element, where the one that is moved stops.
    struct Ui_Snap
    {
        float offset = 0.f;                         // what has to be added
        float line   = 0.f;                         // where it is
        bool  found  = false;
    };

    /// The nearest of `lines` to one of the `points`, not further than `reach`.
    Ui_Snap find_snap (const std::vector< float > & points, const std::vector< float > & lines, float reach);

    /// The frame over an element of the interface: moves it and changes its size with the mouse.
    class Ui_Handles
    {
        struct Drag
        {
            Entity     entity;
            Ui_Rect    start;
            glm::vec2  mouse;
            glm::ivec2 side;                        // -1, 0 or 1 in each axis; (0, 0) moves it
            bool       moved;                       // a click without moving selects what is under the mouse
        };

        std::optional< Drag > drag;
        bool                  clicked = false;

    public:

        /// Call inside the ImGui window of the scene. Returns true while the mouse is for the frame.
        /// `together` are the ones that move with it: it does not stop at them.
        bool update (Registry & registry, Entity entity, const std::vector< Entity > & together, const Ui_Screen & screen, const View_Area & area, bool can_start);

        /// The mouse was released over the element without having moved it.
        bool was_clicked () const { return clicked; }

        bool is_dragging () const { return drag.has_value (); }
        void cancel      ()       { drag.reset (); clicked = false; }

        /// Starts moving an element that has just been selected with the mouse.
        void grab        (Entity entity, const Ui_Screen & screen);

    private:

        void apply (Registry & registry, const Ui_Item & item, const std::vector< Entity > & together, const Ui_Screen & screen, const View_Area & area);
    };

}
