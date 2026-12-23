// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "renderer/Mesh.hpp"

#include <glad/glad.h>
#include <glm/gtc/constants.hpp>
#include <glm/common.hpp>
#include <glm/mat4x4.hpp>
#include <cstddef>
#include <cmath>
#include <utility>

namespace engine
{

    Mesh::Mesh (const std::vector< Vertex > & vertices, const std::vector< std::uint32_t > & indices,
                const std::vector< Skin_Vertex > & skin)
    :
        index_count(std::int32_t(indices.size ()))
    {
        if (!vertices.empty ())
        {
            bounds.min = bounds.max = vertices.front ().position;

            for (const Vertex & vertex : vertices)
            {
                bounds.min = glm::min (bounds.min, vertex.position);
                bounds.max = glm::max (bounds.max, vertex.position);
            }
        }

        auto triangles = std::make_shared< Mesh_Geometry >();
        triangles->points.reserve (vertices.size ());
        for (const Vertex & vertex : vertices) triangles->points.push_back (vertex.position);
        triangles->indices = indices;
        triangles->bounds  = bounds;
        geometry           = std::move(triangles);

        glGenVertexArrays (1, &vao_id);
        glGenBuffers      (1, &vbo_id);
        glGenBuffers      (1, &ebo_id);

        glBindVertexArray (vao_id);

        glBindBuffer (GL_ARRAY_BUFFER, vbo_id);
        glBufferData (GL_ARRAY_BUFFER, GLsizeiptr(vertices.size () * sizeof(Vertex)), vertices.data (), GL_STATIC_DRAW);

        // The index buffer binding is stored in the VAO.
        glBindBuffer (GL_ELEMENT_ARRAY_BUFFER, ebo_id);
        glBufferData (GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(indices.size () * sizeof(std::uint32_t)), indices.data (), GL_STATIC_DRAW);

        constexpr GLsizei stride = sizeof(Vertex);

        glEnableVertexAttribArray (0);
        glVertexAttribPointer     (0, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast< const void * >(offsetof(Vertex, position)));

        glEnableVertexAttribArray (1);
        glVertexAttribPointer     (1, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast< const void * >(offsetof(Vertex, normal  )));

        glEnableVertexAttribArray (2);
        glVertexAttribPointer     (2, 2, GL_FLOAT, GL_FALSE, stride, reinterpret_cast< const void * >(offsetof(Vertex, uv      )));

        if (!skin.empty ())
        {
            glGenBuffers (1, &skin_vbo_id);
            glBindBuffer (GL_ARRAY_BUFFER, skin_vbo_id);
            glBufferData (GL_ARRAY_BUFFER, GLsizeiptr(skin.size () * sizeof(Skin_Vertex)), skin.data (), GL_STATIC_DRAW);

            glEnableVertexAttribArray (7);
            glVertexAttribIPointer    (7, 4, GL_UNSIGNED_BYTE, sizeof(Skin_Vertex), reinterpret_cast< const void * >(offsetof(Skin_Vertex, joints)));

            glEnableVertexAttribArray (8);
            glVertexAttribPointer     (8, 4, GL_FLOAT, GL_FALSE, sizeof(Skin_Vertex), reinterpret_cast< const void * >(offsetof(Skin_Vertex, weights)));

            // An arm that stretches leaves the box of the pose it was modelled in.
            const glm::vec3 margin = bounds.get_size () * 0.25f;
            bounds.min -= margin;
            bounds.max += margin;
        }

        glBindVertexArray (0);
    }

    Mesh::Mesh (Mesh_Geometry given_geometry)
    :
        index_count(std::int32_t(given_geometry.indices.size ()))
    {
        if (!given_geometry.points.empty ())
        {
            bounds.min = bounds.max = given_geometry.points.front ();
            for (const glm::vec3 & point : given_geometry.points) { bounds.min = glm::min (bounds.min, point); bounds.max = glm::max (bounds.max, point); }
        }

        given_geometry.bounds = bounds;
        geometry              = std::make_shared< Mesh_Geometry >(std::move(given_geometry));
    }

    Mesh::~Mesh ()
    {
        if (vao_id == 0) return;

        glDeleteVertexArrays (1, &vao_id);
        glDeleteBuffers      (1, &vbo_id);
        glDeleteBuffers      (1, &ebo_id);
        glDeleteBuffers      (1, &skin_vbo_id);
    }

    void Mesh::draw () const
    {
        glBindVertexArray (vao_id);
        glDrawElements    (GL_TRIANGLES, index_count, GL_UNSIGNED_INT, nullptr);
    }

    void Mesh::draw_instanced (std::uint32_t buffer, std::size_t offset, std::int32_t count) const
    {
        glBindVertexArray (vao_id);
        glBindBuffer      (GL_ARRAY_BUFFER, buffer);

        // A mat4 attribute is four vec4 in a row; the divisor advances it once per copy.
        for (GLuint column = 0; column < 4; ++column)
        {
            const GLuint location = 3 + column;

            glEnableVertexAttribArray (location);
            glVertexAttribPointer     (location, 4, GL_FLOAT, GL_FALSE, sizeof(glm::mat4), reinterpret_cast< const void * >(offset + column * sizeof(glm::vec4)));
            glVertexAttribDivisor     (location, 1);
        }

        glDrawElementsInstanced (GL_TRIANGLES, index_count, GL_UNSIGNED_INT, nullptr, count);
    }

    std::shared_ptr< Mesh > Mesh::create_cube ()
    {
        // Each face has its own 4 vertices so it gets its own normal and UVs.

        struct Face { glm::vec3 normal, u, v; };

        constexpr Face faces[] =
        {
            { {  1,  0,  0 }, {  0,  0, -1 }, { 0, 1, 0 } },
            { { -1,  0,  0 }, {  0,  0,  1 }, { 0, 1, 0 } },
            { {  0,  1,  0 }, {  1,  0,  0 }, { 0, 0, -1 } },
            { {  0, -1,  0 }, {  1,  0,  0 }, { 0, 0,  1 } },
            { {  0,  0,  1 }, {  1,  0,  0 }, { 0, 1, 0 } },
            { {  0,  0, -1 }, { -1,  0,  0 }, { 0, 1, 0 } },
        };

        std::vector< Vertex        > vertices;
        std::vector< std::uint32_t > indices;

        for (const Face & face : faces)
        {
            const auto first  = std::uint32_t(vertices.size ());
            const auto centre = face.normal * 0.5f;

            vertices.push_back ({ centre - face.u * 0.5f - face.v * 0.5f, face.normal, { 0, 0 } });
            vertices.push_back ({ centre + face.u * 0.5f - face.v * 0.5f, face.normal, { 1, 0 } });
            vertices.push_back ({ centre + face.u * 0.5f + face.v * 0.5f, face.normal, { 1, 1 } });
            vertices.push_back ({ centre - face.u * 0.5f + face.v * 0.5f, face.normal, { 0, 1 } });

            // Counter-clockwise seen from outside.
            indices.insert (indices.end (), { first, first + 1, first + 2, first, first + 2, first + 3 });
        }

        return std::make_shared< Mesh >(vertices, indices);
    }

    std::shared_ptr< Mesh > Mesh::create_plane (float size, float uv_tiling)
    {
        const float h = size * 0.5f;
        const glm::vec3 up { 0, 1, 0 };

        const std::vector< Vertex > vertices
        {
            { { -h, 0,  h }, up, { 0,         0         } },
            { {  h, 0,  h }, up, { uv_tiling, 0         } },
            { {  h, 0, -h }, up, { uv_tiling, uv_tiling } },
            { { -h, 0, -h }, up, { 0,         uv_tiling } },
        };

        const std::vector< std::uint32_t > indices { 0, 1, 2, 0, 2, 3 };

        return std::make_shared< Mesh >(vertices, indices);
    }

    namespace
    {

        /// A ball cut in two, with the halves `gap` apart.
        std::shared_ptr< Mesh > create_round (float gap)
        {
            constexpr int columns = 32, middle = 12;
            const     int rows    = gap > 0.f ? 25 : 24;

            std::vector< Vertex >        vertices;
            std::vector< std::uint32_t > indices;

            for (int row = 0; row <= rows; ++row)
            {
                for (int column = 0; column <= columns; ++column)
                {
                    // The two halves have the row of the middle.
                    const bool  is_upper = row > middle;
                    const float angle    = float(is_upper && gap > 0.f ? row - 1 : row) / 24.f;

                    const float u = float(column) / columns, v = float(row) / float(rows);
                    const float around = u * glm::two_pi< float >(), up = (angle - 0.5f) * glm::pi< float >();

                    const glm::vec3 point (std::cos (up) * std::sin (around), std::sin (up), std::cos (up) * std::cos (around));

                    vertices.push_back ({ point * 0.5f + glm::vec3(0.f, is_upper ? gap * 0.5f : -gap * 0.5f, 0.f), point, { u * 2.f, v } });

                    if (row == rows || column == columns) continue;

                    const auto first = std::uint32_t(row * (columns + 1) + column), above = first + columns + 1;

                    indices.insert (indices.end (), { first, first + 1, above, above, first + 1, above + 1 });
                }
            }

            return std::make_shared< Mesh >(vertices, indices);
        }

    }

    std::shared_ptr< Mesh > Mesh::create_sphere  () { return create_round (0.f); }
    std::shared_ptr< Mesh > Mesh::create_capsule () { return create_round (1.f); }

    std::shared_ptr< Mesh > Mesh::create_cylinder ()
    {
        constexpr int columns = 32;

        std::vector< Vertex >        vertices;
        std::vector< std::uint32_t > indices;

        for (int column = 0; column <= columns; ++column)
        {
            const float     u      = float(column) / columns, around = u * glm::two_pi< float >();
            const glm::vec3 normal = { std::sin (around), 0.f, std::cos (around) };

            for (const float y : { -0.5f, 0.5f }) vertices.push_back ({ normal * 0.5f + glm::vec3(0.f, y, 0.f), normal, { u * 3.f, y + 0.5f } });

            if (column == columns) continue;

            const auto first = std::uint32_t(column * 2);
            indices.insert (indices.end (), { first, first + 2, first + 1, first + 1, first + 2, first + 3 });
        }

        // The two ends, with their own normals.

        for (const float side : { -1.f, 1.f })
        {
            const auto      center = std::uint32_t(vertices.size ());
            const glm::vec3 normal = { 0.f, side, 0.f };

            vertices.push_back ({ normal * 0.5f, normal, { 0.5f, 0.5f } });

            for (int column = 0; column <= columns; ++column)
            {
                const float around = float(column) / columns * glm::two_pi< float >();
                const float x = std::sin (around) * 0.5f, z = std::cos (around) * 0.5f;

                vertices.push_back ({ { x, side * 0.5f, z }, normal, { x + 0.5f, z + 0.5f } });

                if (column == columns) continue;

                const std::uint32_t now = center + 1 + std::uint32_t(column);
                if (side > 0.f) indices.insert (indices.end (), { center, now, now + 1 });
                else            indices.insert (indices.end (), { center, now + 1, now });
            }
        }

        return std::make_shared< Mesh >(vertices, indices);
    }

}
