// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "ecs/Entity.hpp"

#include <glm/vec3.hpp>

namespace engine
{

    enum class Joint_Type
    {
        fixed,              // as if they were one
        ball,               // turns in any direction around the point: a chain, a lamp
        hinge,              // turns around the axis: a door, a wheel
        slider,             // moves along the axis: a drawer, a lift
        spring,             // is pulled towards the point
    };

    /// Joins this body, which has a Rigid_Body, to another entity with a collider, or to a point of
    /// the world. They are joined as they are when the game starts.
    struct Joint
    {
        Joint_Type type  = Joint_Type::ball;
        Entity     other = null_entity;             // none: the world

        glm::vec3  anchor { 0.f };                  // the point, from this entity and without its scale
        glm::vec3  axis   { 0.f, 1.f, 0.f };        // of a hinge or a slider, from this entity

        bool       has_limits  = false;             // of a hinge (degrees) or a slider (units), from where it starts
        float      min         = -45.f;
        float      max         =  45.f;

        float      motor_speed = 0.f;               // degrees or units per second
        float      motor_force = 0.f;               // the most it can do to reach that speed. 0: no motor

        float      stiffness   = 40.f;              // of a spring
        float      damping     = 2.f;

        float      break_force = 0.f;               // it breaks with more than this, in newtons. 0: never
        bool       collide     = false;             // between the two that are joined
    };

}
