// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "systems/Particle_System.hpp"

#include "components/Particle_Emitter.hpp"
#include "components/Transform.hpp"
#include "core/Color.hpp"
#include "renderer/Renderer.hpp"
#include "renderer/Shader.hpp"
#include "scene/Scene.hpp"
#include "systems/Render_System.hpp"

#include <glad/glad.h>

#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/vec4.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

namespace engine
{

    namespace
    {

        struct Instance
        {
            glm::vec3 position;
            float     size;
            glm::vec4 color;            // light already multiplied by the opacity, and how much it covers
        };

        const char * const vertex_shader = R"(
            #version 330 core
            layout(location = 0) in vec4 place;         // position, size
            layout(location = 1) in vec4 instance_color;
            uniform mat4 view_matrix;
            uniform mat4 projection_matrix;
            out vec2 corner;
            out vec4 color;
            void main ()
            {
                corner = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0 - 1.0;
                color  = instance_color;

                // Moved in view space, so the square always faces the camera.
                vec4 center = view_matrix * vec4(place.xyz, 1.0);
                gl_Position = projection_matrix * (center + vec4(corner * place.w * 0.5, 0.0, 0.0));
            }
        )";

        const char * const fragment_shader = R"(
            #version 330 core
            in  vec2 corner;
            in  vec4 color;
            out vec4 fragment_color;
            void main ()
            {
                float edge = clamp(1.0 - dot(corner, corner), 0.0, 1.0);
                fragment_color = color * edge * edge;
            }
        )";

        /// What a particle looks like at a time of its life.
        struct Appearance
        {
            glm::vec4 color;            // linear, with the opacity of the gradient
            float     size;
        };

        /// With more particles than this, an emitter works its curves out once and mixes between the results.
        constexpr std::size_t table_pieces = 64;

        Appearance appearance_of (const Particle_Emitter & emitter, float time)
        {
            return { emitter.color.evaluate (time), std::max (emitter.size.evaluate (time), 0.f) };      // a curve can go below zero
        }

        /// 0 to 1. Small and repeatable (xorshift); each emitter has its own state.
        float random (std::uint32_t & state)
        {
            state ^= state << 13;
            state ^= state >> 17;
            state ^= state << 5;
            return float(state >> 8) / float(1u << 24);
        }

        Particle make_particle (Particle_Emitter & emitter, const glm::mat4 & world)
        {
            // Uniform inside a cone around +Y.
            const float cosine = glm::mix (1.f, std::cos (glm::radians (glm::clamp (emitter.spread, 0.f, 180.f))), random (emitter.random));
            const float sine   = std::sqrt (std::max (1.f - cosine * cosine, 0.f));
            const float turn   = random (emitter.random) * glm::two_pi< float >();

            const glm::vec3 local (sine * std::cos (turn), cosine, sine * std::sin (turn));

            const glm::vec3 direction = glm::normalize (glm::vec3(world[0])) * local.x
                                      + glm::normalize (glm::vec3(world[1])) * local.y
                                      + glm::normalize (glm::vec3(world[2])) * local.z;

            const glm::vec3 offset (random (emitter.random) - 0.5f, random (emitter.random) - 0.5f, random (emitter.random) - 0.5f);

            Particle particle;
            particle.position = glm::vec3(world[3]) + offset * 2.f * emitter.radius;
            particle.velocity = direction * emitter.speed * (0.6f + 0.4f * random (emitter.random));
            particle.age      = 0.f;
            particle.life     = std::max (emitter.lifetime * (0.7f + 0.3f * random (emitter.random)), 0.01f);
            return particle;
        }

    }

    Particle_System::Particle_System (Registry & given_registry, Renderer & given_renderer, Render_System & given_render_system)
    :
        System        ("Particle_System", Priority::particles, given_registry),
        renderer      (given_renderer     ),
        render_system (given_render_system)
    {
        set_simulation (true);
        reads  < Transform        >();
        writes < Particle_Emitter >();
    }

    Particle_System::~Particle_System ()
    {
        if (!shader) return;

        glDeleteVertexArrays (1, &vao);
        glDeleteBuffers      (1, &buffer);
    }

    void Particle_System::initialize ()
    {
        if (shader) return;

        shader = std::make_unique< Shader >(vertex_shader, fragment_shader, "particles");

        glGenVertexArrays (1, &vao);
        glGenBuffers      (1, &buffer);
        glBindVertexArray (vao);
        glBindBuffer      (GL_ARRAY_BUFFER, buffer);

        for (GLuint location = 0; location < 2; ++location)
        {
            glEnableVertexAttribArray (location);
            glVertexAttribPointer     (location, 4, GL_FLOAT, GL_FALSE, sizeof(Instance), reinterpret_cast< const void * >(std::size_t(location) * sizeof(glm::vec4)));
            glVertexAttribDivisor     (location, 1);
        }

        glBindVertexArray (0);

        render_system.add_pass ([this] { draw (); });
    }

    void Particle_System::execute (float delta_time)
    {
        parallel_each< Transform, Particle_Emitter >(8, [delta_time] (const Transform & transform, Particle_Emitter & emitter)
        {
            update (emitter, transform.world, delta_time);
        });
    }

    void Particle_System::complete ()
    {
        particle_count = 0;

        registry.view< Particle_Emitter >().each ([this] (Entity entity, const Particle_Emitter & emitter)
        {
            particle_count += emitter.particles.size ();

            if (emitter.destroy_when_done && emitter.started && emitter.particles.empty ()) done.push_back (entity);
        });

        for (const Entity entity : done) if (registry.valid (entity)) destroy_branch (registry, entity);

        done.clear ();
    }

    void Particle_System::update (Particle_Emitter & emitter, const glm::mat4 & world, float delta_time)
    {
        const float keep = std::exp (-emitter.drag * delta_time);

        for (Particle & particle : emitter.particles)
        {
            particle.age        += delta_time;
            particle.velocity.y -= emitter.gravity * delta_time;
            particle.velocity   *= keep;
            particle.position   += particle.velocity * delta_time;
        }

        std::erase_if (emitter.particles, [] (const Particle & particle) { return particle.age >= particle.life; });

        int births = 0;

        if (!emitter.started) { emitter.started = true; births = emitter.burst; }

        emitter.pending += emitter.rate * delta_time;

        const float whole = std::floor (emitter.pending);
        emitter.pending -= whole;
        births          += int(whole);

        for (int i = 0; i < births; ++i) emitter.particles.push_back (make_particle (emitter, world));
    }

    void Particle_System::draw ()
    {
        static std::vector< Instance > instances;
        instances.clear ();

        registry.view< Particle_Emitter >().each ([] (const Particle_Emitter & emitter)
        {
            std::array< Appearance, table_pieces + 1 > table;

            const bool baked = emitter.particles.size () > table_pieces;

            if (baked) for (std::size_t i = 0; i < table.size (); ++i) table[i] = appearance_of (emitter, float(i) / float(table_pieces));

            for (const Particle & particle : emitter.particles)
            {
                const float t = particle.age / particle.life;

                Appearance look;

                if (baked)
                {
                    const float       place = glm::clamp (t, 0.f, 1.f) * float(table_pieces);
                    const std::size_t first = std::min (std::size_t(place), table_pieces - 1);
                    const float       part  = place - float(first);

                    look.color = glm::mix (table[first].color, table[first + 1].color, part);
                    look.size  = glm::mix (table[first].size,  table[first + 1].size,  part);
                }
                else look = appearance_of (emitter, t);

                const float opacity = emitter.opacity * look.color.a;

                instances.push_back ({ particle.position, look.size,
                                       glm::vec4(glm::vec3(look.color) * emitter.brightness * opacity, emitter.glow ? 0.f : opacity) });
            }
        });

        if (instances.empty ()) return;

        glBindBuffer (GL_ARRAY_BUFFER, buffer);
        glBufferData (GL_ARRAY_BUFFER, GLsizeiptr(instances.size () * sizeof(Instance)), instances.data (), GL_STREAM_DRAW);

        shader->bind ();
        shader->set  ("view_matrix",       renderer.get_frame ().view);
        shader->set  ("projection_matrix", renderer.get_frame ().projection);

        // Alpha 0 adds light and alpha 1 replaces it, so sparks and dust go in the same call.
        glEnable    (GL_BLEND);
        glBlendFunc (GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask (GL_FALSE);                             // they do not hide each other

        glBindVertexArray     (vao);
        glDrawArraysInstanced (GL_TRIANGLE_STRIP, 0, 4, GLsizei(instances.size ()));

        glDepthMask (GL_TRUE);
        glDisable   (GL_BLEND);
    }

}
