// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <memory>

#include <glm/vec3.hpp>

namespace engine
{

    class Mesh;

    enum class Shape
    {
        sphere,
        capsule,
        cylinder,
        hull,               // the smallest convex shape around a mesh: it can fall and roll
        mesh,               // its triangles, for what does not move: a terrain, a house
    };

    /// A collider that is not a box. It is an obstacle for bodies and characters, a trigger, or
    /// with a Rigid_Body, the shape of the body. If the entity has a Box_Collider too, that one is used.
    ///
    /// Only Physics_System knows these shapes: what Collision_System moves (a dynamic
    /// Box_Collider without a Rigid_Body) goes through them. Use a Character instead.
    struct Shape_Collider
    {
        Shape     shape  = Shape::sphere;
        float     radius = 0.5f;                    // sphere, capsule and cylinder
        float     height = 1.f;                     // capsule and cylinder, from one end to the other
        glm::vec3 offset { 0.f };

        /// For hull and mesh. Without one, the mesh that the entity draws.
        std::shared_ptr< Mesh > mesh;

        bool      is_trigger = false;               // reports Trigger_Enter and Trigger_Exit, and never blocks
        int       layer      = 0;                   // one of Collision_Layers
    };

}
