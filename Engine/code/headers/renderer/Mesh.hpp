// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

namespace engine
{

    struct Vertex
    {
        glm::vec3 position;
        glm::vec3 normal;
        glm::vec2 uv;
    };

    /// Which bones move a vertex, and how much each one.
    struct Skin_Vertex
    {
        std::uint8_t joints [4] {};
        float        weights[4] {};
    };

    struct Bounds
    {
        glm::vec3 min { 0.f };
        glm::vec3 max { 0.f };

        glm::vec3 get_size   () const { return max - min; }
        glm::vec3 get_center () const { return (min + max) * 0.5f; }
    };

    /// Indexed triangle mesh on the GPU: one VAO with an interleaved vertex buffer
    /// (position, normal, uv at attribute locations 0, 1, 2) and an index buffer. A mesh
    /// moved by a skeleton has a second one (joints and weights at locations 7 and 8).
    class Mesh
    {
        std::uint32_t vao_id      = 0;
        std::uint32_t vbo_id      = 0;
        std::uint32_t ebo_id      = 0;
        std::uint32_t skin_vbo_id = 0;          // 0: does not deform
        std::int32_t  index_count = 0;
        Bounds        bounds;

    public:

        Mesh (const std::vector< Vertex > & vertices, const std::vector< std::uint32_t > & indices,
              const std::vector< Skin_Vertex > & skin = {});
       ~Mesh ();

        Mesh (const Mesh & ) = delete;
        Mesh & operator = (const Mesh & ) = delete;

    public:

        void draw () const;

        /// Draws `count` copies. `buffer` holds one model matrix per copy from byte `offset`
        /// on, read by the vertex shader at locations 3 to 6.
        void draw_instanced (std::uint32_t buffer, std::size_t offset, std::int32_t count) const;

        bool           is_skinned         () const { return skin_vbo_id != 0; }
        const Bounds & get_bounds         () const { return bounds;      }
        std::int32_t   get_index_count    () const { return index_count; }

    public:

        /// Unit cube centred at the origin, one texture per face.
        static std::shared_ptr< Mesh > create_cube  ();

        /// Flat square on the XZ plane, facing +Y. uv_tiling repeats the texture.
        static std::shared_ptr< Mesh > create_plane (float size, float uv_tiling = 1.f);

        /// Diameter 1, centred on the origin.
        static std::shared_ptr< Mesh > create_sphere ();
    };

}
