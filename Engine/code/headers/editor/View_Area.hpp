// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

namespace engine
{

    /// The part of the screen where the scene is seen, in the coordinates of the mouse.
    struct View_Area
    {
        glm::vec2 position { 0.f };
        glm::vec2 size     { 1.f };
        bool      hovered  = false;             // the mouse is over the scene, not over something on top of it
        bool      focused  = false;             // the keys are for the scene
        float     scale    = 1.f;               // of the handles that are drawn over it

        /// From 0 to 1, from the top left corner.
        glm::vec2 to_unit   (const glm::vec2 & point) const { return (point - position) / size; }

        /// From normalized device coordinates (-1 to 1, y upwards).
        glm::vec2 to_screen (const glm::vec2 & device) const { return position + glm::vec2(device.x * 0.5f + 0.5f, 0.5f - device.y * 0.5f) * size; }

        bool contains (const glm::vec2 & point) const
        {
            const glm::vec2 place = to_unit (point);
            return place.x >= 0.f && place.y >= 0.f && place.x < 1.f && place.y < 1.f;
        }
    };

}
