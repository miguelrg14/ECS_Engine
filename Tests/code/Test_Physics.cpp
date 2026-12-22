// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Test_Framework.hpp"

#include <components/Box_Collider.hpp>
#include <components/Rigid_Body.hpp>
#include <components/Transform.hpp>
#include <ecs/Registry.hpp>
#include <events/Collision_Events.hpp>
#include <events/Event_Bus.hpp>
#include <systems/Collision_System.hpp>
#include <systems/Physics_System.hpp>
#include <systems/Transform_System.hpp>

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

using namespace engine;

namespace
{

    constexpr float frame = 1.f / 60.f;

    /// Registry + the systems that move things, run in engine order.
    struct Physics_World
    {
        Registry         registry;
        Event_Bus        events;
        Transform_System transforms { registry };
        Physics_System   physics    { registry, events, transforms };
        Collision_System collisions { registry, events, transforms };

        int enters = 0, exits = 0;
        std::vector< Collision_Enter > contacts;

        Physics_World ()
        {
            events.subscribe< Trigger_Enter   >([this] (const Trigger_Enter   & ) { ++enters; });
            events.subscribe< Trigger_Exit    >([this] (const Trigger_Exit    & ) { ++exits;  });
            events.subscribe< Collision_Enter >([this] (const Collision_Enter & event) { contacts.push_back (event); });
        }

        Entity box (const glm::vec3 & position, const glm::vec3 & half, bool is_static = true, bool is_trigger = false)
        {
            const Entity entity = registry.create ();
            registry.add< Transform    >(entity).position = position;
            registry.add< Box_Collider >(entity, half, glm::vec3(0.f), is_trigger, is_static);
            return entity;
        }

        Entity crate (const glm::vec3 & position, float half = 0.5f)
        {
            const Entity entity = box (position, glm::vec3(half));
            registry.add< Rigid_Body >(entity);
            return entity;
        }

        /// Slab whose top is at y = 0.
        Entity floor () { return box ({ 0.f, -0.5f, 0.f }, { 20.f, 0.5f, 20.f }); }

        void step (int frames = 1, float delta_time = frame)
        {
            for (int i = 0; i < frames; ++i)
            {
                transforms.update  ();
                physics   .execute (delta_time);
                collisions.execute (delta_time);
                events    .dispatch ();
            }
        }

        Transform & at (Entity entity) { return registry.get< Transform >(entity); }
    };

    bool near_to (float a, float b, float tolerance = 0.03f) { return std::abs (a - b) < tolerance; }

    Oriented_Box oriented (const glm::vec3 & center, const glm::vec3 & half, float yaw_degrees = 0.f)
    {
        return { center, glm::mat3_cast (glm::angleAxis (glm::radians (yaw_degrees), glm::vec3(0.f, 1.f, 0.f))), half };
    }

}

// Separation of rotated boxes

TEST (separation_takes_the_shortest_way_out)
{
    const auto push = Collision_System::find_separation (oriented ({ 0.9f, 0.1f, 0.f }, glm::vec3(0.5f)), oriented ({ 0.f, 0.f, 0.f }, glm::vec3(0.5f)));

    CHECK (push.has_value ());
    CHECK (near_to (push->x, 0.1f, 1e-4f));
    CHECK (near_to (push->y, 0.f,  1e-4f));
    CHECK (near_to (push->z, 0.f,  1e-4f));
}

TEST (separation_sees_past_the_corners_of_the_aabb)
{
    // Turned 45 degrees, the second box's AABB reaches 0.707, but its corner region is empty.
    const Oriented_Box turned = oriented ({ 0.f, 0.f, 0.f }, glm::vec3(0.5f), 45.f);

    CHECK (!Collision_System::find_separation (oriented ({ 0.8f, 0.f, 0.8f }, glm::vec3(0.2f)), turned));

    const auto push = Collision_System::find_separation (oriented ({ 0.4f, 0.f, 0.4f }, glm::vec3(0.2f)), turned);

    CHECK (push.has_value ());
    CHECK (near_to (push->x, push->z, 1e-4f));          // along the turned face, not along X or Z
    CHECK (push->x > 0.f);
}

TEST (separation_really_separates_boxes_in_any_orientation)
{
    for (int i = 0; i < 200; ++i)
    {
        const float     angle = float(i) * 0.37f;
        const glm::vec3 axis  = glm::normalize (glm::vec3(std::sin (angle), 1.f, std::cos (angle * 1.7f)));

        Oriented_Box moving { { 0.5f * std::sin (angle * 2.f), 0.3f, 0.4f }, glm::mat3_cast (glm::angleAxis (angle, axis)), { 0.3f, 0.6f, 0.4f } };
        const Oriented_Box other = oriented ({ 0.f, 0.f, 0.f }, { 0.5f, 0.4f, 0.7f }, angle * 40.f);

        const auto push = Collision_System::find_separation (moving, other);

        CHECK (push.has_value ());

        moving.center += *push * 1.001f;

        CHECK (!Collision_System::find_separation (moving, other));
    }
}

// Simulation

TEST (physics_does_nothing_without_rigid_bodies)
{
    Physics_World world;

    world.floor ();
    const Entity box = world.box ({ 0.f, 5.f, 0.f }, glm::vec3(0.5f), false);

    world.step (30);

    CHECK (world.at (box).position == glm::vec3(0.f, 5.f, 0.f));
    CHECK (world.physics.get_body_count () == 0);
}

TEST (body_falls_and_rests_on_a_static_collider)
{
    Physics_World world;

    world.floor ();
    const Entity crate = world.crate ({ 0.f, 3.f, 0.f });

    world.step (10);
    CHECK (world.at (crate).position.y < 3.f);
    CHECK (world.at (crate).position.y > 2.f);

    world.step (170);
    CHECK (near_to (world.at (crate).position.y, 0.5f));
    CHECK (near_to (world.at (crate).world[3].y, world.at (crate).position.y, 1e-4f));      // matrices are up to date
}

TEST (fall_does_not_depend_on_the_frame_rate)
{
    float heights[3];
    const int rates[] = { 30, 60, 240 };

    for (int i = 0; i < 3; ++i)
    {
        Physics_World world;
        const Entity crate = world.crate ({ 0.f, 0.f, 0.f });
        world.step (rates[i], 1.f / float(rates[i]));
        heights[i] = world.at (crate).position.y;
    }

    // One second of free fall is 4.9 m; one fixed step of difference is about 0.16.
    CHECK (near_to (heights[0], -4.9f, 0.35f));
    CHECK (near_to (heights[0], heights[1], 0.2f));
    CHECK (near_to (heights[1], heights[2], 0.2f));
}

TEST (collider_offset_and_scale_reach_the_simulation)
{
    Physics_World world;

    world.floor ();

    // Origin at the feet, half height 0.5 * scale 2 = 1: at rest the origin touches the floor.
    const Entity crate = world.crate ({ 0.f, 1.f, 0.f });
    world.at (crate).scale = glm::vec3(2.f);
    world.registry.get< Box_Collider >(crate).offset = { 0.f, 0.5f, 0.f };

    world.step (180);

    CHECK (near_to (world.at (crate).position.y, 0.f));
}

TEST (stack_stays_up_and_falls_asleep)
{
    Physics_World world;

    world.floor ();

    std::vector< Entity > crates;
    for (int i = 0; i < 6; ++i) crates.push_back (world.crate ({ 0.f, 0.5f + float(i), 0.f }));

    world.step (300);

    for (int i = 0; i < 6; ++i)
    {
        CHECK (near_to (world.at (crates[std::size_t(i)]).position.y, 0.5f + float(i), 0.1f));
        CHECK (near_to (world.at (crates[std::size_t(i)]).position.x, 0.f, 0.1f));
    }

    CHECK (world.physics.get_body_count  () == 6);
    CHECK (world.physics.get_awake_count () == 0);
}

TEST (removing_the_support_wakes_what_was_on_it)
{
    Physics_World world;

    world.floor ();
    const Entity bottom = world.crate ({ 0.f, 0.5f, 0.f });
    const Entity top    = world.crate ({ 0.f, 1.5f, 0.f });

    world.step (300);
    CHECK (world.physics.get_awake_count () == 0);

    world.registry.destroy (bottom);
    world.step (120);

    CHECK (world.physics.get_body_count () == 1);
    CHECK (near_to (world.at (top).position.y, 0.5f));
}

TEST (writing_the_transform_teleports_and_stops_the_body)
{
    Physics_World world;

    const Entity crate = world.crate ({ 0.f, 0.f, 0.f });

    world.step (60);                                    // falling at about 10 m/s
    world.at (crate).position = { 5.f, 20.f, 0.f };
    world.step (3);

    CHECK (near_to (world.at (crate).position.x, 5.f));
    CHECK (near_to (world.at (crate).position.y, 20.f, 0.1f));
}

TEST (kinematic_body_ignores_gravity_and_pushes)
{
    Physics_World world;

    world.floor ();
    const Entity crate  = world.crate ({ 1.2f, 0.5f, 0.f });
    const Entity pusher = world.crate ({ 0.f,  0.5f, 0.f });
    world.registry.get< Rigid_Body >(pusher).is_kinematic = true;

    for (int i = 0; i < 60; ++i)
    {
        world.at (pusher).position.x += 2.f * frame;
        world.step ();
    }

    CHECK (near_to (world.at (pusher).position.x, 2.f));
    CHECK (near_to (world.at (pusher).position.y, 0.5f));
    CHECK (world.at (crate).position.x > 2.9f);
}

// Together with Collision_System

TEST (character_pushes_a_body_and_is_kept_out_of_it)
{
    Physics_World world;

    world.floor ();
    const Entity crate     = world.crate ({ 1.f, 0.5f, 0.f });
    const Entity character = world.box   ({ 0.f, 0.75f, 0.f }, { 0.3f, 0.75f, 0.3f }, false);

    for (int i = 0; i < 60; ++i)
    {
        world.at (character).position.x += 3.f * frame;
        world.step ();
    }

    CHECK (world.at (crate).position.x > 2.f);
    CHECK (world.at (character).position.x + 0.3f < world.at (crate).position.x - 0.5f + 0.05f);
}

TEST (character_stands_on_a_body)
{
    Physics_World world;

    world.floor ();
    const Entity crate     = world.crate ({ 0.f, 0.5f, 0.f });
    const Entity character = world.box   ({ 0.2f, 1.75f, 0.f }, { 0.3f, 0.75f, 0.3f }, false);

    float lowest = 10.f;

    for (int i = 0; i < 120; ++i)
    {
        world.at (character).position.y -= 0.006f;      // one frame of gravity, as Player_Controller applies it
        world.step ();
        lowest = std::min (lowest, world.at (character).position.y);
    }

    CHECK (lowest > 1.70f);
    CHECK (world.registry.get< Box_Collider >(character).last_push.y > 0.f);
    CHECK (near_to (world.at (crate).position.x, 0.f, 0.05f));
    CHECK (near_to (world.at (crate).position.y, 0.5f, 0.05f));
}

TEST (body_reports_each_contact_once)
{
    Physics_World world;

    const Entity floor = world.floor ();
    const Entity crate = world.crate ({ 0.f, 1.f, 0.f });

    world.step (240);

    CHECK (world.contacts.size () == 1);
    CHECK (world.contacts[0].a == floor);
    CHECK (world.contacts[0].b == crate);
    CHECK (world.contacts[0].normal.y < -0.99f);        // from b (crate) towards a (floor)
}

TEST (body_enters_and_leaves_a_trigger)
{
    Physics_World world;

    world.box   ({ 0.f, 0.f, 0.f }, glm::vec3(1.f), true, true);
    world.crate ({ 0.f, 4.f, 0.f });

    world.step (180);

    CHECK (world.enters == 1);
    CHECK (world.exits  == 1);
    CHECK (world.contacts.empty ());                    // it fell through: triggers do not block
}
