// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

// Private to the engine's sources: how a Character moves among the bodies of Bullet.

#include <btBulletCollisionCommon.h>

#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

#include <glm/vec3.hpp>

namespace engine
{

    /// Moves an upright capsule without going through anything. It asks the world what is in the way
    /// (sweeps), so it does not depend on the forces of the simulation.
    class Character_Mover
    {
    public:

        struct Settings
        {
            float radius;
            float height;
            float step_height;
            float min_ground_y;                             // of the normal of a floor it can stand on
        };

        struct Hit
        {
            float                     distance;
            glm::vec3                 normal;
            glm::vec3                 point;
            const btCollisionObject * object;
        };

        struct Contact
        {
            const btCollisionObject * object;
            glm::vec3                 point;
            glm::vec3                 normal;               // towards the character
        };

        /// What it has touched while moving.
        std::vector< Contact > contacts;

    private:

        const btCollisionWorld                                 & world;
        const std::function< bool (const btCollisionObject & ) > & touches;
        Settings                                                 settings;
        btCapsuleShape                                           capsule;

    public:

        Character_Mover (const btCollisionWorld & world, const std::function< bool (const btCollisionObject & ) > & touches, const Settings & settings);

        /// Out of what has moved into it. `feet` is changed.
        void leave_solids (glm::vec3 & feet);

        /// Along the floor or through the air, sliding on what it meets. Goes up steps if `on_ground`.
        void walk (glm::vec3 & feet, const glm::vec3 & delta, bool on_ground);

        /// Down or up. Returns the floor, if it lands on one.
        std::optional< Hit > fall (glm::vec3 & feet, float distance);

        /// The floor under the feet, up to that distance. Moves to it.
        std::optional< Hit > stick (glm::vec3 & feet, float distance);

        /// Something stopped the last `fall` upwards.
        bool has_hit_head = false;

    private:

        std::optional< Hit > sweep (const glm::vec3 & feet, const glm::vec3 & delta) const;

        bool is_floor (const Hit & hit) const;

        enum class Way { ground, air, falling };

        /// Returns true if a wall was in the way.
        bool slide (glm::vec3 & feet, glm::vec3 delta, Way way);
    };

}
