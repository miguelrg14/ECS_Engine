// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <glm/vec3.hpp>

namespace engine
{

    /// Point light at the entity's world position. With more than Renderer::max_lights in
    /// the scene, the nearest to the camera are used.
    struct Light_Component
    {
        glm::vec3 color     { 1.f };
        float     intensity = 30.f;
        float     radius    = 25.f;          // no light beyond it
    };

    /// The sun: shines along the entity's -Z axis, wherever the entity is, and casts shadows.
    /// Render_System uses the first one it finds.
    struct Directional_Light
    {
        glm::vec3 color     { 1.f };
        float     intensity = 3.f;
    };

}
