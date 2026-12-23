// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "System.hpp"
#include "events/Event_Bus.hpp"

#include <cstddef>
#include <map>
#include <optional>
#include <utility>
#include <vector>

#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>

namespace engine
{

    class Collision_Layers;
    class Transform_System;

    struct Box_Collider;
    struct Transform;

    struct Aabb
    {
        glm::vec3 min;
        glm::vec3 max;

        bool overlaps (const Aabb & other) const
        {
            return min.x < other.max.x && max.x > other.min.x
                && min.y < other.max.y && max.y > other.min.y
                && min.z < other.max.z && max.z > other.min.z;
        }
    };

    /// A box with its own axes, in world space.
    struct Oriented_Box
    {
        glm::vec3 center;
        glm::mat3 axes;                 // unit vectors
        glm::vec3 half;                 // half size along each axis
    };

    /// Finds overlapping Box_Colliders, pushes dynamic solids out of what they hit
    /// and publishes Trigger_Enter / Trigger_Exit / Collision_Enter.
    ///
    /// Runs after Transform_System (it needs world matrices). Candidate pairs come
    /// from sweep and prune: boxes sorted by their minimum x, so each box is only
    /// tested against the ones whose x range overlaps its own. Solid pairs are
    /// separated along the axis of least penetration. If anything was pushed, the
    /// world matrices are recomputed so children follow their parents this frame.
    ///
    /// Entities with a Rigid_Body belong to Physics_System. Here they only touch triggers
    /// and characters (dynamic colliders without a Rigid_Body): the character is pushed
    /// out of the body's rotated box, and the body never moves.
    ///
    /// A Shape_Collider or a Character only takes part here to enter and leave triggers.
    class Collision_System final : public System
    {
    public:

        using Pair = std::pair< Entity, Entity >;        // always (lower, higher)

    private:

        struct Body
        {
            Entity         entity;
            Aabb           box;
            Box_Collider * collider;        // null: another shape or a Character, which here only touch triggers
            bool           is_rigid;        // moved by Physics_System
            bool           is_trigger;
            int            layer;
        };

        Event_Bus        & events;
        Transform_System & transforms;

        const Collision_Layers * layers = nullptr;       // null: everything touches everything

        std::vector< Body > bodies;
        std::vector< Pair > trigger_pairs,  previous_trigger_pairs;
        std::vector< Pair > contact_pairs,  previous_contact_pairs;
        std::map< Pair, glm::vec3 > last_normal_of_pair;     // normal (from second to first) of this frame's contacts

        std::size_t pair_tests = 0;

    public:

        Collision_System (Registry & registry, Event_Bus & events, Transform_System & transforms);

        void execute (float delta_time) override;

        void set_layers (const Collision_Layers * given_layers) { layers = given_layers; }

    public:

        /// Box-against-box tests done in the last frame. Without the broad phase it would be n(n-1)/2.
        std::size_t get_pair_tests     () const { return pair_tests; }
        std::size_t get_collider_count () const { return bodies.size (); }

        /// World-space box of a collider: wraps the rotated, scaled box in an axis-aligned one.
        static Aabb compute_world_box (const Transform & transform, const Box_Collider & collider);

        /// World-space box of a collider with its rotation. Ignores the shear of a scaled, rotated parent.
        static Oriented_Box compute_oriented_box (const Transform & transform, const Box_Collider & collider);

        /// Shortest move that takes `box` out of `other`, by the separating axis theorem;
        /// empty when they do not overlap. Exposed for testing.
        static std::optional< glm::vec3 > find_separation (const Oriented_Box & box, const Oriented_Box & other);

        /// Every overlapping pair among `boxes`, by sweep and prune. Pairs hold indices into `boxes`,
        /// lower index first. Exposed for testing.
        static std::vector< std::pair< std::size_t, std::size_t > > find_overlaps (const std::vector< Aabb > & boxes, std::size_t * tests = nullptr);

    private:

        void gather_bodies   ();
        bool are_really_touching (const Body & a, const Body & b) const;
        void resolve         (Body & a, Body & b, bool & moved);
        void resolve_rigid   (Body & character, Body & rigid, bool & moved);
        void push            (Body & body, const glm::vec3 & delta, bool & moved);
        void publish_changes ();
    };

}
