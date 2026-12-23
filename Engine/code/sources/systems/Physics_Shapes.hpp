// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

// Private to the engine's sources: the colliders of the entities as shapes of Bullet.

#include "components/Shape_Collider.hpp"
#include "ecs/Registry.hpp"
#include "renderer/Mesh.hpp"
#include "systems/Collision_System.hpp"

#include <btBulletCollisionCommon.h>

#include <memory>
#include <optional>
#include <unordered_map>

#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

namespace engine
{

    inline btVector3    to_bullet (const glm::vec3    & v) { return { v.x, v.y, v.z }; }
    inline btQuaternion to_bullet (const glm::quat    & q) { return { q.x, q.y, q.z, q.w }; }
    inline glm::vec3    to_glm    (const btVector3    & v) { return { v.x (), v.y (), v.z () }; }
    inline glm::quat    to_glm    (const btQuaternion & q) { return { q.w (), q.x (), q.y (), q.z () }; }

    btTransform pose_of (const Oriented_Box & box);

    /// The shape of a collider with the scale of its entity.
    struct Solid
    {
        enum class Kind { box, sphere, capsule, cylinder, hull, mesh };

        Kind      kind   = Kind::box;
        glm::vec3 half   { 0.5f };                              // box
        float     radius = 0.f;
        float     height = 0.f;
        glm::vec3 scale  { 1.f };                               // hull and mesh

        std::shared_ptr< const Mesh_Geometry > geometry;

        /// Something else has to be made. A box only changes its size.
        bool is_another_than (const Solid & other) const;
    };

    /// What Physics_System needs to know about the collider of an entity.
    struct Collider_View
    {
        Solid       solid;
        btTransform pose;                                       // of its centre
        glm::vec3   local_center { 0.f };                       // from the entity, without its scale
        bool        is_trigger = false;
        bool        is_static  = true;                          // without a Rigid_Body, it does not move by itself
        int         layer      = 0;
    };

    /// Empty without a collider, or with one that needs a mesh and has none.
    std::optional< Collider_View > view_collider (const Registry & registry, Entity entity);

    /// The same for the space that a Character takes up.
    std::optional< Collider_View > view_character (const Registry & registry, Entity entity);

    /// Makes the shapes. The triangles of a mesh are sorted once for all its copies.
    class Shape_Factory
    {
        struct Triangles
        {
            std::shared_ptr< const Mesh_Geometry >         geometry;            // Bullet reads it
            std::unique_ptr< btTriangleIndexVertexArray >  array;
            std::unique_ptr< btBvhTriangleMeshShape >      shape;
        };

        std::unordered_map< const Mesh_Geometry *, Triangles > meshes;

    public:

        /// A mesh that moves by itself becomes a hull: Bullet cannot simulate loose triangles.
        std::unique_ptr< btCollisionShape > make (const Solid & solid, bool is_simulated);
    };

    /// Axis-aligned box around a collider.
    Aabb box_around (const Collider_View & collider);

    /// Whether two colliders share some space. A mesh counts as the box around it.
    bool are_overlapping (const Collider_View & a, const Collider_View & b);

}
