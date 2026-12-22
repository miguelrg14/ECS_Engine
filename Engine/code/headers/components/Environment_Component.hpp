// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "renderer/Lighting.hpp"

#include <glm/vec3.hpp>

namespace engine
{

    /// Sky, fog, shadows and exposure of the scene. Only the first one counts; it does not need
    /// a Transform. Without any, Render_System uses values of its own.
    struct Environment_Component
    {
        Environment environment;
        Fog         fog;
        glm::vec3   clear_color { 0.08f, 0.10f, 0.14f };        // without sky and without fog
    };

}
