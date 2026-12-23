// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Test_Framework.hpp"

#include <components/Box_Collider.hpp>
#include <components/Character.hpp>
#include <components/Joint.hpp>
#include <components/Rigid_Body.hpp>
#include <components/Shape_Collider.hpp>
#include <components/Transform.hpp>
#include <core/Project.hpp>
#include <ecs/Registry.hpp>
#include <events/Collision_Events.hpp>
#include <events/Event_Bus.hpp>
#include <renderer/Mesh.hpp>
#include <systems/Collision_System.hpp>
#include <systems/Physics_System.hpp>
#include <systems/Transform_System.hpp>

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>

#include <cmath>
#include <memory>
#include <vector>

using namespace engine;

namespace
{

    struct World
    {
        Registry         registry;
        Event_Bus        events;
        Transform_System transforms { registry };
        Physics_System   physics    { registry, events, transforms };
        Collision_System collisions { registry, events, transforms };

        int enters = 0, exits = 0, broken = 0;
        std::vector< Collision_Enter > contacts;

        World ()
        {
            events.subscribe< Trigger_Enter   >([this] (const Trigger_Enter   & ) { ++enters; });
            events.subscribe< Trigger_Exit    >([this] (const Trigger_Exit    & ) { ++exits;  });
            events.subscribe< Joint_Broken    >([this] (const Joint_Broken    & ) { ++broken; });
            events.subscribe< Collision_Enter >([this] (const Collision_Enter & event) { contacts.push_back (event); });
        }

        Entity box (const glm::vec3 & position, const glm::vec3 & half, const glm::quat & rotation = { 1.f, 0.f, 0.f, 0.f })
        {
            const Entity entity = registry.create ();
            Transform & transform = registry.add< Transform >(entity);
            transform.position = position;
            transform.rotation = rotation;
            registry.add< Box_Collider >(entity).half_extents = half;
            return entity;
        }

        Entity shape (const glm::vec3 & position, Shape kind, float radius = 0.5f, float height = 1.f)
        {
            const Entity entity = registry.create ();
            registry.add< Transform >(entity).position = position;
            Shape_Collider & collider = registry.add< Shape_Collider >(entity);
            collider.shape  = kind;
            collider.radius = radius;
            collider.height = height;
            return entity;
        }

        Entity floor () { return box ({ 0.f, -0.5f, 0.f }, { 40.f, 0.5f, 40.f }); }

        Entity walker (const glm::vec3 & position)
        {
            const Entity entity = registry.create ();
            registry.add< Transform >(entity).position = position;
            registry.add< Character >(entity);
            return entity;
        }

        void step (int frames = 1)
        {
            for (int i = 0; i < frames; ++i)
            {
                transforms.update  ();
                physics   .execute (1.f / 60.f);
                collisions.execute (1.f / 60.f);
                events    .dispatch ();
            }
        }

        /// Walks along X.
        void walk (Entity entity, float speed, int frames)
        {
            for (int i = 0; i < frames; ++i) { registry.get< Character >(entity).velocity.x = speed; step (); }
        }

        glm::vec3 & at (Entity entity) { return registry.get< Transform >(entity).position; }
    };

    bool near_to (float a, float b, float tolerance = 0.04f) { return std::abs (a - b) < tolerance; }

    glm::quat tilt (float degrees) { return glm::angleAxis (glm::radians (degrees), glm::vec3(0.f, 0.f, 1.f)); }

    /// A square of two triangles that goes up from x = 0 to x = 10.
    std::shared_ptr< Mesh > hill (float height)
    {
        Mesh_Geometry geometry;
        geometry.points  = { { 0.f, 0.f, -5.f }, { 10.f, height, -5.f }, { 10.f, height, 5.f }, { 0.f, 0.f, 5.f } };
        geometry.indices = { 0, 2, 1, 0, 3, 2 };
        return std::make_shared< Mesh >(std::move(geometry));
    }

}

// Shapes

TEST (shapes_rest_at_their_own_height)
{
    World world;
    world.floor ();

    const Entity ball    = world.shape ({ 0.f, 2.f, 0.f }, Shape::sphere,   0.4f);
    const Entity can     = world.shape ({ 3.f, 2.f, 0.f }, Shape::cylinder, 0.5f, 0.8f);
    const Entity capsule = world.shape ({ 6.f, 2.f, 0.f }, Shape::capsule,  0.3f, 1.6f);

    for (const Entity entity : { ball, can, capsule }) world.registry.add< Rigid_Body >(entity);
    world.registry.get< Rigid_Body >(capsule).is_upright = true;

    world.step (240);

    CHECK (near_to (world.at (ball).y,    0.4f));
    CHECK (near_to (world.at (can).y,     0.4f));
    CHECK (near_to (world.at (capsule).y, 0.8f));
}

TEST (shape_ball_rolls_down_a_mesh)
{
    World world;

    const Entity ground = world.shape ({ 0.f, 0.f, 0.f }, Shape::mesh);
    world.registry.get< Shape_Collider >(ground).mesh = hill (4.f);

    const Entity ball = world.shape ({ 8.f, 4.f, 0.f }, Shape::sphere, 0.3f);
    world.registry.add< Rigid_Body >(ball);

    world.step (90);

    CHECK (world.at (ball).x < 7.f);
    CHECK (near_to (world.at (ball).y, world.at (ball).x * 0.4f + 0.3f, 0.12f));        // on it, not through it
}

TEST (shape_hull_keeps_its_transform_at_the_origin_of_the_mesh)
{
    World world;
    world.floor ();

    // A block whose origin is in a corner of its base.
    Mesh_Geometry block;
    for (int i = 0; i < 8; ++i) block.points.push_back ({ float(i & 1), float((i >> 1) & 1), float((i >> 2) & 1) });
    block.indices = { 0, 1, 2, 1, 3, 2, 4, 5, 6, 5, 7, 6 };

    const Entity entity = world.shape ({ 0.f, 1.f, 0.f }, Shape::hull);
    world.registry.get< Shape_Collider >(entity).mesh = std::make_shared< Mesh >(std::move(block));
    world.registry.add< Rigid_Body >(entity);

    world.step (180);

    CHECK (near_to (world.at (entity).y, 0.f, 0.06f));
    CHECK (near_to (world.at (entity).x, 0.f, 0.06f));
}

TEST (shape_trigger_ignores_its_empty_corners)
{
    World world;

    const Entity zone = world.shape ({ 0.f, 0.f, 0.f }, Shape::sphere, 1.f);
    world.registry.get< Shape_Collider >(zone).is_trigger = true;

    const Entity box = world.box ({ 1.05f, 1.05f, 0.f }, glm::vec3(0.2f));              // inside its box, not inside the ball

    world.step ();
    CHECK (world.enters == 0);

    world.at (box) = { 0.8f, 0.f, 0.f };
    world.step ();
    CHECK (world.enters == 1);

    world.at (box) = { 5.f, 0.f, 0.f };
    world.step ();
    CHECK (world.exits == 1);
}

// Layers

TEST (layers_let_bodies_through)
{
    Collision_Layers layers;
    layers.names[1] = "Ghosts";
    layers.set_collide (0, 1, false);

    World world;
    world.physics   .set_layers (&layers);
    world.collisions.set_layers (&layers);
    world.floor ();

    const Entity solid = world.shape ({ 0.f, 1.f, 0.f }, Shape::sphere), ghost = world.shape ({ 3.f, 1.f, 0.f }, Shape::sphere);
    world.registry.add< Rigid_Body >(solid);
    world.registry.add< Rigid_Body >(ghost);
    world.registry.get< Shape_Collider >(ghost).layer = 1;

    world.step (120);

    CHECK (near_to (world.at (solid).y, 0.5f));
    CHECK (world.at (ghost).y < -2.f);

    // The rules can change while it runs.

    world.at (ghost) = { 3.f, 1.f, 0.f };
    layers.set_collide (0, 1, true);
    world.step (120);

    CHECK (near_to (world.at (ghost).y, 0.5f));
}

TEST (layers_are_saved_with_the_project)
{
    Project project;
    project.layers.names[2] = "Player";
    project.layers.names[5] = "Debris";
    project.layers.set_collide (2, 5, false);
    project.layers.set_collide (5, 5, false);

    const Project copy = Project::from_text (project.to_text ());

    CHECK (copy.layers == project.layers);
    CHECK (copy.layers.find ("Debris") == 5 && copy.layers.find ("Nobody") == -1);
}

// Queries

TEST (query_ray_finds_the_real_shape)
{
    World world;
    const Entity ball = world.shape ({ 5.f, 0.f, 0.f }, Shape::sphere, 1.f);
    world.transforms.update ();

    const auto hit = world.physics.raycast ({ { 0.f, 0.f, 0.f }, { 1.f, 0.f, 0.f } }, 20.f);

    CHECK (hit && hit->entity == ball && near_to (hit->distance, 4.f) && near_to (hit->normal.x, -1.f));
    CHECK (!world.physics.raycast ({ { 0.f, 0.9f, 0.9f }, { 1.f, 0.f, 0.f } }, 20.f));   // the corner of its box

    Query_Filter filter;
    filter.ignored = ball;
    CHECK (!world.physics.raycast ({ { 0.f, 0.f, 0.f }, { 1.f, 0.f, 0.f } }, 20.f, filter));

    filter = {};
    filter.layers = 0b10;
    CHECK (!world.physics.raycast ({ { 0.f, 0.f, 0.f }, { 1.f, 0.f, 0.f } }, 20.f, filter));
}

TEST (query_shapes_sweep_and_overlap)
{
    World world;
    const Entity wall = world.box ({ 5.f, 0.f, 0.f }, { 0.5f, 2.f, 2.f });
    const Entity post = world.shape ({ 0.f, 0.f, 3.f }, Shape::capsule, 0.5f, 3.f);
    world.transforms.update ();

    const auto hit = world.physics.sweep (Query_Shape::sphere (0.5f), { { 0.f, 0.f, 0.f }, { 1.f, 0.f, 0.f } }, 10.f);

    CHECK (hit && hit->entity == wall && near_to (hit->distance, 4.f, 0.06f));
    CHECK (world.physics.overlap (Query_Shape::sphere (1.f), { 0.f, 0.f, 0.f }).empty ());

    const auto found = world.physics.overlap (Query_Shape::box ({ 6.f, 1.f, 6.f }), { 0.f, 0.f, 0.f });
    CHECK (found.size () == 2 && found[0] == wall && found[1] == post);
}

TEST (query_before_the_first_frame_finds_everything_in_its_place)
{
    World world;
    world.physics.set_gravity ({ 0.f, 0.f, 0.f });

    const Entity ball = world.shape ({ 7.f, 3.f, 0.f }, Shape::sphere);
    world.registry.add< Rigid_Body >(ball);
    world.registry.add< Joint      >(ball);

    CHECK (world.physics.raycast ({ { 0.f, 3.f, 0.f }, { 1.f, 0.f, 0.f } }, 20.f));

    world.step (30);
    CHECK (glm::distance (world.at (ball), { 7.f, 3.f, 0.f }) < 0.01f);
}

TEST (query_push_moves_a_new_body)
{
    World world;
    const Entity ball = world.shape ({ 0.f, 0.f, 0.f }, Shape::sphere);
    world.registry.add< Rigid_Body >(ball).mass = 2.f;
    world.physics.set_gravity ({ 0.f, 0.f, 0.f });

    world.physics.push (ball, { 4.f, 0.f, 0.f });           // it is not in the world yet
    world.step (60);

    CHECK (near_to (world.physics.get_velocity (ball).x, 2.f));
    CHECK (near_to (world.at (ball).x, 2.f, 0.1f));
}

// Joints

TEST (joint_ball_swings_around_its_point)
{
    World world;
    const Entity weight = world.shape ({ 2.f, 5.f, 0.f }, Shape::sphere, 0.2f);
    world.registry.add< Rigid_Body >(weight);
    world.registry.add< Joint      >(weight).anchor = { -2.f, 0.f, 0.f };       // the world, at (0, 5, 0)

    float lowest = 5.f, worst = 0.f;

    for (int i = 0; i < 120; ++i)
    {
        world.step ();
        worst  = std::max (worst, std::abs (glm::distance (world.at (weight), { 0.f, 5.f, 0.f }) - 2.f));
        lowest = std::min (lowest, world.at (weight).y);
    }

    CHECK (worst < 0.1f);
    CHECK (near_to (lowest, 3.f, 0.15f));
    CHECK (world.physics.get_joint_count () == 1);
}

TEST (joint_hinge_has_limits_and_a_motor)
{
    World world;
    world.physics.set_gravity ({ 0.f, 0.f, 0.f });

    const Entity door = world.box ({ 1.f, 0.f, 0.f }, { 1.f, 1.f, 0.05f });
    world.registry.add< Rigid_Body >(door);

    Joint & joint = world.registry.add< Joint >(door);
    joint.type        = Joint_Type::hinge;
    joint.anchor      = { -1.f, 0.f, 0.f };
    joint.has_limits  = true;
    joint.min         = -60.f;
    joint.max         = 60.f;
    joint.motor_speed = 90.f;
    joint.motor_force = 50.f;

    world.step (30);

    const auto angle = [&] { return glm::degrees (glm::eulerAngles (world.registry.get< Transform >(door).rotation).y); };

    CHECK (angle () > 20.f);                                // the way of the right hand around the axis
    world.step (120);
    CHECK (near_to (angle (), 60.f, 4.f));
    CHECK (near_to (glm::length (world.at (door)), 1.f, 0.05f));
}

TEST (joint_slider_only_moves_along_its_axis)
{
    World world;

    const Entity lift = world.box ({ 0.f, 0.f, 0.f }, glm::vec3(0.5f));
    world.registry.add< Rigid_Body >(lift);

    Joint & joint = world.registry.add< Joint >(lift);
    joint.type        = Joint_Type::slider;
    joint.has_limits  = true;
    joint.min         = 0.f;
    joint.max         = 3.f;
    joint.motor_speed = 2.f;
    joint.motor_force = 100.f;

    world.step (60);
    CHECK (world.at (lift).y > 1.2f);
    world.step (120);
    CHECK (near_to (world.at (lift).y, 3.f, 0.1f));
    CHECK (near_to (world.at (lift).x, 0.f) && near_to (world.at (lift).z, 0.f));
}

TEST (joint_breaks_with_too_much_weight)
{
    World world;
    const Entity beam = world.box ({ 0.f, 5.f, 0.f }, glm::vec3(0.2f));

    const auto hang = [&] (float mass)
    {
        const Entity weight = world.shape ({ 0.f, 4.f, 0.f }, Shape::sphere, 0.2f);
        world.registry.add< Rigid_Body >(weight).mass = mass;
        Joint & joint = world.registry.add< Joint >(weight);
        joint.other       = beam;
        joint.anchor      = { 0.f, 1.f, 0.f };
        joint.break_force = 50.f;
        return weight;
    };

    const Entity light = hang (1.f);
    world.step (60);
    CHECK (world.broken == 0 && near_to (world.at (light).y, 4.f, 0.05f));

    const Entity heavy = hang (20.f);
    world.step (60);
    CHECK (world.broken == 1);
    CHECK (!world.registry.has< Joint >(heavy) && world.at (heavy).y < 2.f);
}

// Characters

TEST (character_falls_and_stands)
{
    World world;
    const Entity floor = world.floor (), entity = world.walker ({ 0.f, 2.f, 0.f });

    float landing = 0.f;
    for (int i = 0; i < 60; ++i) { world.step (); landing = std::max (landing, world.registry.get< Character >(entity).landing_speed); }

    const Character & character = world.registry.get< Character >(entity);

    CHECK (character.is_grounded && character.ground == floor);
    CHECK (near_to (world.at (entity).y, 0.f, 0.025f));
    CHECK (near_to (landing, std::sqrt (2.f * 22.f * 2.f), 0.6f));
    CHECK (world.contacts.size () == 1);                    // one landing, not one for each frame
}

TEST (character_jumps_and_hits_its_head)
{
    World world;
    world.floor ();
    const Entity entity = world.walker ({ 0.f, 0.f, 0.f });
    world.step (5);

    const auto highest = [&]
    {
        world.registry.get< Character >(entity).velocity.y = 8.f;
        float top = 0.f;
        for (int i = 0; i < 60; ++i) { world.step (); top = std::max (top, world.at (entity).y); }
        return top;
    };

    CHECK (near_to (highest (), 8.f * 8.f / 44.f, 0.12f));

    world.box ({ 0.f, 2.5f, 0.f }, { 1.f, 0.4f, 1.f });     // its bottom is at 2.1, and the head at 1.6
    CHECK (near_to (highest (), 0.5f, 0.05f));
    CHECK (world.registry.get< Character >(entity).is_grounded);
}

TEST (character_goes_up_steps_but_not_walls)
{
    World world;
    world.floor ();
    for (int i = 0; i < 4; ++i) world.box ({ 2.f + float(i) * 0.4f + 2.f, 0.15f * float(i + 1), 0.f }, { 2.f, 0.15f * float(i + 1), 2.f });

    const Entity entity = world.walker ({ 0.f, 0.f, 0.f });
    world.walk (entity, 4.f, 75);

    CHECK (near_to (world.at (entity).y, 1.2f, 0.05f));
    CHECK (world.at (entity).x > 4.f);

    // And down again, without leaving the floor.

    bool always_down = true;
    for (int i = 0; i < 75; ++i) { world.walk (entity, -4.f, 1); always_down = always_down && world.registry.get< Character >(entity).is_grounded; }

    CHECK (always_down && near_to (world.at (entity).y, 0.f, 0.03f));

    World other;
    other.floor ();
    other.box ({ 3.f, 0.3f, 0.f }, { 1.f, 0.3f, 2.f });     // twice as high as it can
    const Entity blocked = other.walker ({ 0.f, 0.f, 0.f });
    other.walk (blocked, 4.f, 60);

    CHECK (near_to (other.at (blocked).x, 1.7f, 0.05f) && near_to (other.at (blocked).y, 0.f));
}

TEST (character_walks_on_slopes_and_slides_down_steep_ones)
{
    for (const float degrees : { 30.f, 65.f })
    {
        World world;
        world.floor ();
        world.box ({ 6.f, 0.f, 0.f }, { 8.f, 0.2f, 3.f }, tilt (degrees));

        const Entity entity = world.walker ({ 0.f, 0.f, 0.f });
        world.at (entity).x = 4.5f;                         // the slope comes out of the floor at 5.6

        const float before = world.at (entity).x;
        world.walk (entity, 4.f, 60);

        if (degrees < 50.f) CHECK (world.at (entity).y > 1.5f && world.registry.get< Character >(entity).is_grounded);
        else                CHECK (world.at (entity).y < 0.6f && world.at (entity).x < before + 1.8f);
    }
}

TEST (character_rides_what_moves_under_it)
{
    World world;
    const Entity lift   = world.box ({ 0.f, 0.f, 0.f }, { 2.f, 0.2f, 2.f });
    const Entity entity = world.walker ({ 0.5f, 0.2f, 0.f });
    world.step (3);

    for (int i = 0; i < 60; ++i)
    {
        world.at (lift) += glm::vec3(0.05f, 0.02f, 0.f);
        world.step ();
        CHECK (world.registry.get< Character >(entity).is_grounded);
    }

    CHECK (near_to (world.at (entity).x, 3.5f, 0.06f));
    CHECK (near_to (world.at (entity).y, 1.4f, 0.04f));
}

TEST (character_pushes_light_bodies)
{
    World world;
    world.floor ();
    const Entity crate = world.box ({ 1.5f, 0.5f, 0.f }, glm::vec3(0.5f));
    world.registry.add< Rigid_Body >(crate);

    const Entity entity = world.walker ({ 0.f, 0.f, 0.f });
    world.walk (entity, 3.f, 120);

    CHECK (world.at (crate).x > 2.5f);
    CHECK (world.at (crate).x - world.at (entity).x > 0.7f);            // never inside it
    CHECK (near_to (world.at (entity).y, 0.f, 0.03f));                  // nor on it
}

TEST (character_enters_triggers)
{
    World world;
    world.floor ();
    const Entity zone = world.box ({ 3.f, 0.5f, 0.f }, glm::vec3(0.5f));
    world.registry.get< Box_Collider >(zone).is_trigger = true;

    const Entity entity = world.walker ({ 0.f, 0.f, 0.f });
    world.walk (entity, 4.f, 120);

    CHECK (world.enters >= 1 && world.exits == 1);
    CHECK (world.at (entity).x > 7.f);
}

TEST (character_leaves_what_moves_into_it)
{
    World world;
    world.floor ();
    const Entity entity = world.walker ({ 0.f, 0.f, 0.f });
    const Entity wall   = world.box    ({ -2.f, 1.f, 0.f }, { 0.5f, 1.f, 3.f });

    for (int i = 0; i < 60; ++i) { world.at (wall).x += 0.05f; world.step (); }

    CHECK (near_to (world.at (entity).x, 1.f + 0.5f + 0.3f, 0.05f));
}
