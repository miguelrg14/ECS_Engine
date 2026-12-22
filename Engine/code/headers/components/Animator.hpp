// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "animation/Model.hpp"

#include <memory>
#include <string>
#include <vector>

#include <glm/mat4x4.hpp>

namespace engine
{

    /// Moves the skeleton of the entity's mesh. The Mesh_Renderer has to use the mesh of the
    /// same model. Change `clip` at any moment: Animation_System fades from the old one.
    struct Animator
    {
        std::shared_ptr< Model > model;

        std::string clip;
        float       speed        = 1.f;
        float       fade_seconds = 0.25f;

        // Written by Animation_System.

        const Animation_Clip * playing       = nullptr;
        const Animation_Clip * previous      = nullptr;
        float                  time          = 0.f;
        float                  previous_time = 0.f;
        float                  fade          = 1.f;         // 1: the new clip only

        std::vector< glm::mat4 > bones;                     // empty until the first update
    };

}
