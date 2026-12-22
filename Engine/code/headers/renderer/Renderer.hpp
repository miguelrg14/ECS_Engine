// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "Camera.hpp"
#include "Frustum.hpp"
#include "Material.hpp"
#include "Mesh.hpp"

#include <cstdint>
#include <memory>
#include <vector>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

namespace engine
{

    struct Point_Light
    {
        glm::vec3 position  { 0.f, 5.f, 0.f };       // world space
        glm::vec3 color     { 1.f };
    };

    struct Fog
    {
        bool      enabled   = true;
        float     start     = 25.f;                  // distance from the camera
        float     end       = 60.f;
        glm::vec3 color     { 0.75f, 0.80f, 0.88f };
    };

    /// Draws meshes with materials. It knows nothing about entities: a frame is
    /// begin_frame (camera and lights), one submit per object and flush.
    ///
    /// submit only records the object. flush skips what the camera does not see, groups
    /// the rest by shader, material and mesh, and draws each group with one instanced
    /// call: a thousand equal crates cost one draw call and one set of uniforms.
    class Renderer
    {
        struct Object
        {
            const Mesh     * mesh;
            const Material * material;
            glm::mat4        model;
        };

        /// Consecutive objects of `visible` that share mesh and material.
        struct Batch
        {
            const Mesh               * mesh;
            const Material           * material;
            std::vector< glm::mat4 >   models;
        };

        glm::mat4   view       { 1.f };
        glm::mat4   projection { 1.f };
        Frustum     frustum;
        Point_Light light;
        Fog         fog;

        std::shared_ptr< Texture > white_texture;
        std::uint32_t              instance_buffer = 0;

        std::vector< Object >         objects;
        std::vector< Batch >          batches;              // reused between frames to keep their memory
        std::vector< const Shader * > prepared_shaders;     // shaders that got this frame's uniforms

        unsigned draw_calls = 0;
        unsigned triangles  = 0;
        unsigned submitted  = 0;
        unsigned culled     = 0;

    public:

        Renderer ();
       ~Renderer ();

        Renderer (const Renderer & ) = delete;
        Renderer & operator = (const Renderer & ) = delete;

        void begin_frame (const Camera & camera, const Point_Light & light, const Fog & fog);
        void begin_frame (const glm::mat4 & view, const glm::mat4 & projection, const Point_Light & light, const Fog & fog);

        /// Mesh and material must stay alive until flush.
        void submit (const Mesh & mesh, const Material & material, const glm::mat4 & model_matrix);

        /// Draws everything submitted since the last flush.
        void flush ();

    public:

        unsigned get_draw_calls () const { return draw_calls; }
        unsigned get_triangles  () const { return triangles;  }
        unsigned get_submitted  () const { return submitted;  }
        unsigned get_culled     () const { return culled;     }

    private:

        std::size_t gather_batches   ();
        void        prepare_shader   (const Shader & shader);
        void        prepare_material (const Material & material);
    };

}
