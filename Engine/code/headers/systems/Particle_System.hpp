// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "System.hpp"

#include <cstdint>
#include <memory>
#include <vector>

#include <glm/mat4x4.hpp>

namespace engine
{

    class Render_System;
    class Renderer;
    class Shader;

    struct Particle_Emitter;

    /// Moves the particles of every Particle_Emitter and draws them: squares that face the
    /// camera, one instanced call for all.
    class Particle_System final : public System
    {
        Renderer      & renderer;
        Render_System & render_system;

        std::unique_ptr< Shader > shader;
        std::uint32_t             vao    = 0;
        std::uint32_t             buffer = 0;

        std::size_t           particle_count = 0;
        std::vector< Entity > done;                         // emitters to destroy

    public:

        Particle_System (Registry & registry, Renderer & renderer, Render_System & render_system);
       ~Particle_System () override;

        void initialize ()                 override;
        void execute    (float delta_time) override;
        void complete   ()                 override;

        std::size_t get_particle_count () const { return particle_count; }

        /// One emitter placed by `world`. It only touches that component.
        static void update (Particle_Emitter & emitter, const glm::mat4 & world, float delta_time);

    private:

        void draw ();
    };

}
