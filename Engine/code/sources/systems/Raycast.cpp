// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "systems/Raycast.hpp"

#include "components/Box_Collider.hpp"
#include "components/Rigid_Body.hpp"
#include "components/Transform.hpp"

#include <glm/geometric.hpp>
#include <glm/matrix.hpp>
#include <glm/vec4.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace engine
{

    std::optional< Ray_Hit > intersect (const Ray & ray, const Oriented_Box & box)
    {
        // Slabs: the ray is inside the box while it is between the three pairs of planes at once.

        float     enter  = 0.f;
        float     leave  = std::numeric_limits< float >::max ();
        glm::vec3 normal { 0.f };

        const glm::vec3 to_center = box.center - ray.origin;

        for (int axis = 0; axis < 3; ++axis)
        {
            const float position = glm::dot (box.axes[axis], to_center);
            const float speed    = glm::dot (box.axes[axis], ray.direction);

            if (std::abs (speed) < 1e-7f)
            {
                if (std::abs (position) > box.half[axis]) return std::nullopt;      // parallel and outside
                continue;
            }

            float near_side = (position - box.half[axis]) / speed;
            float far_side  = (position + box.half[axis]) / speed;
            if (near_side > far_side) std::swap (near_side, far_side);

            if (near_side > enter)
            {
                enter  = near_side;
                normal = box.axes[axis] * (speed > 0.f ? -1.f : 1.f);
            }

            leave = std::min (leave, far_side);

            if (enter > leave) return std::nullopt;
        }

        return Ray_Hit{ null_entity, enter, ray.at (enter), normal };
    }

    std::optional< Ray_Hit > raycast (Registry & registry, const Ray & ray, float max_distance, Entity ignored, bool only_static)
    {
        std::optional< Ray_Hit > nearest;

        registry.view< Transform, Box_Collider >().each ([&] (Entity entity, const Transform & transform, const Box_Collider & collider)
        {
            if (entity == ignored || collider.is_trigger) return;

            // Physics_System moves a body whatever its collider says.
            if (only_static && (!collider.is_static || registry.has< Rigid_Body >(entity))) return;

            const auto hit = intersect (ray, Collision_System::compute_oriented_box (transform, collider));

            if (!hit || hit->distance > max_distance || (nearest && nearest->distance <= hit->distance)) return;

            nearest         = hit;
            nearest->entity = entity;
        });

        return nearest;
    }

    Ray ray_through_screen (const glm::vec2 & point, const glm::mat4 & view, const glm::mat4 & projection)
    {
        const glm::mat4 to_world = glm::inverse (projection * view);

        const auto unproject = [&] (float depth)
        {
            const glm::vec4 world = to_world * glm::vec4(point.x * 2.f - 1.f, 1.f - point.y * 2.f, depth, 1.f);
            return glm::vec3(world) / world.w;
        };

        const glm::vec3 near_point = unproject (-1.f);

        return { near_point, glm::normalize (unproject (1.f) - near_point) };
    }

}
