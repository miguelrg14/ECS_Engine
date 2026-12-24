// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "ecs/Entity.hpp"

#include <string>

namespace engine
{

    /// A mark of a clip that has gone by, such as a footstep. Published by Animation_System and
    /// delivered by Event_System in the same frame.
    struct Animation_Event
    {
        Entity      entity;                 // the one with the Animator
        std::string name;
        std::string state;                  // that was playing the clip
    };

}
