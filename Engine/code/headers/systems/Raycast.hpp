// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "Collision_System.hpp"
#include "ecs/Registry.hpp"

#include <optional>

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

namespace engine
{

    struct Ray
    {
        glm::vec3 origin;
        glm::vec3 direction;            // unit vector

        glm::vec3 at (float distance) const { return origin + direction * distance; }
    };

    struct Ray_Hit
    {
        Entity    entity   = null_entity;
        float     distance = 0.f;
        glm::vec3 point    { 0.f };
        glm::vec3 normal   { 0.f };     // of the face it enters through
    };

    /// Distance at which the ray enters the box and the normal of that face.
    /// From inside the box the distance is 0. Empty when it misses.
    std::optional< Ray_Hit > intersect (const Ray & ray, const Oriented_Box & box);

    /// The first solid Box_Collider along the ray, up to `max_distance`. Triggers do not
    /// stop it, nor does `ignored`. With `only_static`, neither does what can move.
    std::optional< Ray_Hit > raycast (Registry & registry, const Ray & ray, float max_distance, Entity ignored = null_entity, bool only_static = false);

    /// The ray under a point of the screen (0..1, origin at the top-left corner).
    Ray ray_through_screen (const glm::vec2 & point, const glm::mat4 & view, const glm::mat4 & projection);

}
