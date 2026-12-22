// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "System.hpp"
#include "events/Event_Bus.hpp"

#include <cstddef>
#include <memory>
#include <utility>
#include <vector>

#include <glm/vec3.hpp>

namespace engine
{

    class Transform_System;

    /// Rigid-body simulation with Bullet, for the entities that have a Rigid_Body.
    /// Without any it does nothing, so a game that only needs Collision_System pays nothing.
    ///
    /// Runs between Transform_System and Collision_System. Every frame it:
    ///
    /// 1. Mirrors the solid Box_Colliders in the Bullet world. Those without a Rigid_Body
    ///    take part as obstacles: simulated bodies rest on them and are pushed by them.
    /// 2. Advances the simulation in fixed steps, whatever the frame rate.
    /// 3. Copies the result to the Transforms and publishes Collision_Enter.
    ///
    /// Triggers and characters (dynamic Box_Colliders without a Rigid_Body) are still
    /// resolved by Collision_System. Bullet does not appear in any engine header.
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
        glm::vec3                     gravity { 0.f, -9.81f, 0.f };

    public:

        Physics_System (Registry & registry, Event_Bus & events, Transform_System & transforms);
       ~Physics_System () override;

        void execute (float delta_time) override;

    public:

        const glm::vec3 & get_gravity () const { return gravity; }
        void              set_gravity (const glm::vec3 & value);

        /// Bodies moved by the simulation, and how many of them are not asleep.
        std::size_t get_body_count  () const;
        std::size_t get_awake_count () const;

    private:

        void mirror_colliders ();
        void copy_transforms  ();
        void publish_contacts ();
    };

}
