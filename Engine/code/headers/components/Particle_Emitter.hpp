// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "core/Curve.hpp"
#include "core/Gradient.hpp"

#include <cstdint>
#include <vector>

#include <glm/vec3.hpp>

namespace engine
{

    struct Particle
    {
        glm::vec3 position;
        glm::vec3 velocity;
        float     age;
        float     life;
    };

    /// Throws particles from the entity, along its +Y axis. They live in world space: moving
    /// the entity leaves them behind.
    struct Particle_Emitter
    {
        float     rate          = 20.f;             // per second
        int       burst         = 0;                // all at once at the start
        float     lifetime      = 1.f;              // seconds, with a random 30 % less
        float     speed         = 1.f;
        float     spread        = 30.f;             // degrees around +Y; 180 is every direction
        float     radius        = 0.f;              // they start inside a sphere of this size
        float     gravity       = 0.f;              // downwards; negative rises
        float     drag          = 0.f;              // how fast the air stops them

        Curve     size          = Curve::line (0.12f, 0.f);     // along its life
        Gradient  color         { { { 0.f, { 1.f, 0.8f, 0.3f } }, { 1.f, { 1.f, 0.3f, 0.1f } } }, { { 0.f, 1.f }, { 1.f, 0.f } } };
        float     opacity       = 1.f;              // multiplies the one of the gradient
        float     brightness    = 2.f;
        bool      glow          = true;             // adds light (sparks); false covers what is behind (dust)

        bool      destroy_when_done = false;        // the entity, once every particle is gone

        // State.

        std::vector< Particle > particles;
        float                   pending = 0.f;      // fraction of a particle owed from the last frame
        bool                    started = false;
        std::uint32_t           random  = 0x9E3779B9u;
    };

}
