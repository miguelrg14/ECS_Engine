// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "components/Transform.hpp"
#include "editor/View_Area.hpp"
#include "systems/Raycast.hpp"

#include <optional>

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

namespace engine
{

    /// Handles drawn over an entity to move, rotate or scale it with the mouse.
    /// Drawn with ImGui, always the same size on the screen.
    class Gizmo
    {
    public:

        enum class Mode { move, rotate, scale };

        Mode mode  = Mode::move;
        bool local = false;                     // axes of the entity instead of the world's (scale is always local)

        // In steps. Ctrl does the opposite while it is held.
        bool  snaps      = false;
        float move_step  = 0.5f;
        float angle_step = 15.f;                // degrees
        float scale_step = 0.1f;

    private:

        /// What the drag started with: every frame is computed from here, so errors do not add up.
        struct Drag
        {
            int       axis;                     // 0, 1, 2; 3 = all (uniform scale)
            Transform start;
            glm::mat4 parent;                   // world matrix of the parent
            glm::vec3 origin;                   // world position
            glm::vec3 direction;                // world direction of the axis
            float     along;                    // where the mouse took the axis
            glm::vec3 arm;                      // rotation: from the origin to where it took the circle
            glm::vec2 mouse;
        };

        std::optional< Drag > drag;

    public:

        /// Draws the handles and applies the drag. Call inside the ImGui window of the scene.
        /// Returns true while the mouse is over a handle or dragging one.
        bool update (Transform & transform, const glm::mat4 & parent, const glm::mat4 & view, const glm::mat4 & projection, const View_Area & area, bool can_start);

        bool is_dragging () const { return drag.has_value (); }
        void cancel      ()       { drag.reset (); }

        /// The transform of something that changes together with the one of the handles: it moves with it,
        /// turns around it and is scaled from it. `start` is what each one was, and `parent`, the world
        /// matrix of its parent.
        static Transform follow (const Transform & leader_start, const Transform & leader, const glm::mat4 & leader_parent,
                                 const Transform & start, const glm::mat4 & parent);

        /// Position along the line (origin, unit direction) closest to the ray; empty if they are parallel.
        static std::optional< float >     closest_on_line (const Ray & ray, const glm::vec3 & origin, const glm::vec3 & direction);

        /// Where the ray crosses the plane; empty if it does not.
        static std::optional< glm::vec3 > hit_plane       (const Ray & ray, const glm::vec3 & origin, const glm::vec3 & normal);

    private:

        void apply (Transform & transform, const Ray & ray, const glm::vec2 & mouse, float size, float scale) const;
    };

}
