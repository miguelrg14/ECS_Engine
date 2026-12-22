// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <array>
#include <cmath>

#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/mat3x3.hpp>
#include <glm/mat4x4.hpp>
#include <glm/matrix.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include "Mesh.hpp"

namespace engine
{

    /// The six planes of what a camera sees, to skip the objects outside.
    class Frustum
    {
        std::array< glm::vec4, 6 > planes {};       // xyz: normal pointing inside, w: distance

    public:

        Frustum () = default;

        /// `matrix` is projection * view. Each plane is a sum or a difference of its rows.
        explicit Frustum (const glm::mat4 & matrix)
        {
            const glm::mat4 rows = glm::transpose (matrix);

            for (int axis = 0; axis < 3; ++axis)
            {
                planes[std::size_t(axis) * 2    ] = rows[3] + rows[axis];
                planes[std::size_t(axis) * 2 + 1] = rows[3] - rows[axis];
            }
        }

        /// False only when the box is entirely outside one plane. A large box near a corner
        /// can pass without being visible: it is drawn for nothing, never missed.
        bool sees (const Bounds & bounds, const glm::mat4 & model) const
        {
            const glm::vec3 half   = bounds.get_size () * 0.5f;
            const glm::vec3 center = glm::vec3(model * glm::vec4(bounds.get_center (), 1.f));

            const glm::vec3 reach  = glm::abs (glm::vec3(model[0])) * half.x
                                   + glm::abs (glm::vec3(model[1])) * half.y
                                   + glm::abs (glm::vec3(model[2])) * half.z;

            for (const glm::vec4 & plane : planes)
            {
                const glm::vec3 normal (plane);

                if (glm::dot (normal, center) + plane.w + glm::dot (glm::abs (normal), reach) < 0.f) return false;
            }

            return true;
        }

        /// True when the box is entirely between the four planes at the sides, whatever its depth.
        bool encloses (const Bounds & bounds, const glm::mat4 & model) const
        {
            const glm::vec3 center = glm::vec3(model * glm::vec4(bounds.get_center (), 1.f));
            const glm::vec3 half   = bounds.get_size () * 0.5f;

            const glm::vec3 x = glm::vec3(model[0]) * half.x, y = glm::vec3(model[1]) * half.y, z = glm::vec3(model[2]) * half.z;

            for (std::size_t i = 0; i < 4; ++i)
            {
                const glm::vec3 normal (planes[i]);

                const float reach = std::abs (glm::dot (normal, x)) + std::abs (glm::dot (normal, y)) + std::abs (glm::dot (normal, z));

                if (glm::dot (normal, center) + planes[i].w < reach) return false;
            }

            return true;
        }
    };

}
