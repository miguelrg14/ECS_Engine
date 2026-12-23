// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "ecs/Entity.hpp"

#include <glm/vec3.hpp>

namespace engine
{

    /// Somebody who walks: an upright capsule that goes up steps and slopes, slides along walls,
    /// stays on what moves under it and pushes bodies. Physics_System moves it.
    ///
    /// A script writes `velocity` every frame and reads the rest. The Transform is at the feet,
    /// and the entity has no parent. It needs no collider and no Rigid_Body.
    struct Character
    {
        float     radius      = 0.3f;
        float     height      = 1.6f;
        float     step_height = 0.35f;              // the highest step it goes up without jumping
        float     max_slope   = 50.f;               // degrees; it slides down a steeper one
        float     gravity     = 22.f;
        float     push_force  = 40.f;               // on the bodies it walks against, in newtons
        int       layer       = 0;                  // one of Collision_Layers

        /// What it wants to do, in units per second. Gravity is added to `y`: a jump is velocity.y = 8.
        glm::vec3 velocity      { 0.f };

        // Written by Physics_System.

        bool      is_grounded   = false;
        glm::vec3 ground_normal { 0.f, 1.f, 0.f };
        Entity    ground        = null_entity;      // what it stands on
        float     landing_speed = 0.f;              // of the last fall; only in the frame in which it ends
    };

}
