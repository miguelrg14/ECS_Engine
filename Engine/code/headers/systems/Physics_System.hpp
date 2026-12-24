// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "Raycast.hpp"
#include "System.hpp"
#include "core/Collision_Layers.hpp"
#include "events/Event_Bus.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

namespace engine
{

    class Transform_System;

    /// What a query looks for.
    struct Query_Filter
    {
        std::uint16_t layers      = 0xFFFF;             // one bit for each one
        Entity        ignored     = null_entity;
        bool          only_static = false;              // not what the simulation or a character moves
    };

    /// The shape of a query. A capsule and a box are upright unless they are turned.
    struct Query_Shape
    {
        enum class Kind { sphere, capsule, box };

        Kind      kind   = Kind::sphere;
        float     radius = 0.5f;
        float     height = 1.f;
        glm::vec3 half   { 0.5f };

        static Query_Shape sphere  (float radius)               { return { Kind::sphere,  radius }; }
        static Query_Shape capsule (float radius, float height) { return { Kind::capsule, radius, height }; }
        static Query_Shape box     (const glm::vec3 & half)     { return { Kind::box, 0.f, 0.f, half }; }
    };

    /// Rigid-body simulation with Bullet, for the entities that have a Rigid_Body or a Character.
    /// Without any it does nothing, so a game that only needs Collision_System pays nothing.
    ///
    /// Runs between Transform_System and Collision_System. Every frame it:
    ///
    /// 1. Mirrors the solid colliders in the Bullet world. Those without a Rigid_Body
    ///    take part as obstacles: simulated bodies rest on them and are pushed by them.
    /// 2. Moves the Characters, joins the bodies that have a Joint, and applies what was asked for.
    /// 3. Advances the simulation in fixed steps, whatever the frame rate.
    /// 4. Copies the result to the Transforms and publishes Collision_Enter.
    ///
    /// Triggers and the dynamic Box_Colliders without a Rigid_Body are still resolved by
    /// Collision_System. Bullet does not appear in any engine header.
    class Physics_System final : public System
    {
    public:

        using Pair = std::pair< Entity, Entity >;        // always (lower, higher)

    private:

        struct Simulation;                               // the Bullet world and its bodies

        struct Contact
        {
            Pair      pair;
            glm::vec3 normal;                            // from the higher entity towards the lower
            float     impact_speed;
        };

        Event_Bus        & events;
        Transform_System & transforms;

        std::unique_ptr< Simulation > simulation;        // exists only while there are rigid bodies
        std::vector< Pair >           previous_pairs;
        std::vector< Contact >        walked;            // what the characters have touched in this frame
        glm::vec3                     gravity { 0.f, -9.81f, 0.f };

        const Collision_Layers      * layers = nullptr;  // null: everything touches everything
        int                           frames_with_queries = 0;

        /// Something that a script asked for. The body can be so new that it is not in the world yet.
        struct Request
        {
            enum class Kind { push, velocity, turn };

            Kind                       kind;
            Entity                     entity;
            glm::vec3                  value;
            std::optional< glm::vec3 > point;
        };

        std::vector< Request > requests;

    public:

        Physics_System (Registry & registry, Event_Bus & events, Transform_System & transforms);
       ~Physics_System () override;

        void execute (float delta_time) override;

    public:

        const glm::vec3 & get_gravity () const { return gravity; }
        void              set_gravity (const glm::vec3 & value);

        void set_layers (const Collision_Layers * given_layers) { layers = given_layers; }
        const Collision_Layers * get_layers () const { return layers; }

        /// The first solid collider of any shape along a ray, up to `max_distance`.
        std::optional< Ray_Hit > raycast (const Ray & ray, float max_distance, const Query_Filter & filter = {});

        /// The same with a shape that moves: its centre goes along the ray. The distance is the one it can move.
        std::optional< Ray_Hit > sweep (const Query_Shape & shape, const Ray & ray, float max_distance, const Query_Filter & filter = {}, const glm::quat & rotation = { 1.f, 0.f, 0.f, 0.f });

        /// Everything solid that touches the shape, in the order in which it was created.
        std::vector< Entity > overlap (const Query_Shape & shape, const glm::vec3 & center, const Query_Filter & filter = {}, const glm::quat & rotation = { 1.f, 0.f, 0.f, 0.f });

        /// A blow: mass by speed. Without a point, in the middle.
        void      push         (Entity body, const glm::vec3 & impulse, std::optional< glm::vec3 > point = {});
        void      set_velocity (Entity body, const glm::vec3 & velocity);           // units per second
        void      set_turn     (Entity body, const glm::vec3 & turn);               // radians per second around each axis
        glm::vec3 get_velocity (Entity body) const;
        glm::vec3 get_turn     (Entity body) const;

        /// Joints that are working.
        std::size_t get_joint_count () const;

        /// Bodies moved by the simulation, and how many of them are not asleep.
        std::size_t get_body_count  () const;
        std::size_t get_awake_count () const;

    private:

        bool is_needed        () const;
        void prepare_query    ();
        void mirror_colliders ();
        void move_characters  (float delta_time);
        void update_joints    ();
        void apply_requests   ();
        void remove_broken    ();
        void copy_transforms  ();
        void publish_contacts ();
    };

}
