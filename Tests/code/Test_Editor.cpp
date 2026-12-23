// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Test_Framework.hpp"

#include <components.hpp>
#include <core/Kernel.hpp>
#include <editor/Gizmo.hpp>
#include <scene/Scene.hpp>
#include <scene/Type_Registry.hpp>
#include <systems/Raycast.hpp>
#include <systems/Transform_System.hpp>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cmath>
#include <string>

using namespace engine;

namespace
{

    bool near (const glm::vec3 & a, const glm::vec3 & b) { return glm::distance (a, b) < 1e-3f; }

    const Oriented_Box unit_box { glm::vec3(0.f), glm::mat3(1.f), glm::vec3(0.5f) };

    class Counter final : public Task
    {
    public:

        int      times = 0;
        Kernel * kernel;
        int      stop_at;

        Counter (int priority, Kernel * given_kernel = nullptr, int given_stop = 0) : Task ("Counter", priority), kernel(given_kernel), stop_at(given_stop) {}

        void execute (float ) override
        {
            ++times;
            if (!kernel) return;
            if (times == 3) kernel->set_simulation_running (false);
            if (times == 6) kernel->step_simulation ();
            if (times == stop_at) kernel->stop ();
        }
    };

}

TEST (ray_finds_the_face_it_enters_through)
{
    const auto hit = intersect ({ { 3.f, 0.2f, 0.f }, { -1.f, 0.f, 0.f } }, unit_box);

    CHECK (hit.has_value ());
    CHECK (std::abs (hit->distance - 2.5f) < 1e-5f);
    CHECK (near (hit->point,  { 0.5f, 0.2f, 0.f }));
    CHECK (near (hit->normal, { 1.f,  0.f,  0.f }));

    CHECK (!intersect ({ { 3.f, 0.7f, 0.f }, { -1.f, 0.f, 0.f } }, unit_box));     // over it
    CHECK (!intersect ({ { 3.f, 0.f,  0.f }, {  1.f, 0.f, 0.f } }, unit_box));     // away from it
    CHECK ( intersect ({ { 0.f, 0.f,  0.f }, {  1.f, 0.f, 0.f } }, unit_box)->distance == 0.f);
}

TEST (ray_respects_the_rotation_of_the_box)
{
    Oriented_Box turned = unit_box;
    turned.axes = glm::mat3_cast (glm::angleAxis (glm::radians (45.f), glm::vec3(0.f, 1.f, 0.f)));

    // The corner of the turned box reaches 0.707.
    const auto hit = intersect ({ { 3.f, 0.f, 0.f }, { -1.f, 0.f, 0.f } }, turned);

    CHECK (hit && std::abs (hit->distance - (3.f - std::sqrt (0.5f))) < 1e-4f);
}

TEST (raycast_returns_the_nearest_solid)
{
    Registry registry;

    const auto box_at = [&registry] (float x)
    {
        const Entity entity = registry.create ();
        registry.add< Transform >(entity).position.x = x;
        return std::pair< Entity, Box_Collider & >(entity, registry.add< Box_Collider >(entity));
    };

    const auto [far_box, far_collider] = box_at (10.f);
    const auto [near_box, near_collider] = box_at (5.f);
    registry.get< Box_Collider >(near_box).is_static = false;
    registry.get< Box_Collider >(far_box ).is_static = true;
    const auto [trigger, trigger_collider] = box_at (3.f);
    registry.get< Box_Collider >(trigger).is_trigger = true;

    Transform_System (registry).update ();

    const Ray ray { glm::vec3(0.f), glm::vec3(1.f, 0.f, 0.f) };

    CHECK (raycast (registry, ray, 100.f)->entity == near_box);
    CHECK (raycast (registry, ray, 100.f, near_box)->entity == far_box);
    CHECK (raycast (registry, ray, 100.f, null_entity, true)->entity == far_box);
    CHECK (!raycast (registry, ray, 4.f));

    // A body moves even if its collider is marked as static, as it is by default.
    registry.add< Rigid_Body >(far_box);
    CHECK (!raycast (registry, ray, 100.f, null_entity, true));
    CHECK (raycast (registry, ray, 100.f, near_box)->entity == far_box);
}

TEST (ray_through_screen_goes_where_the_camera_looks)
{
    const glm::mat4 view       = glm::lookAt (glm::vec3(0.f, 2.f, 5.f), glm::vec3(0.f, 2.f, 0.f), glm::vec3(0.f, 1.f, 0.f));
    const glm::mat4 projection = glm::perspective (glm::radians (90.f), 1.f, 0.1f, 100.f);

    CHECK (near (ray_through_screen ({ 0.5f, 0.5f }, view, projection).direction, { 0.f, 0.f, -1.f }));
    CHECK (near (ray_through_screen ({ 1.0f, 0.5f }, view, projection).direction, glm::normalize (glm::vec3(1.f, 0.f, -1.f))));
    CHECK (ray_through_screen ({ 0.5f, 0.f }, view, projection).direction.y > 0.5f);        // top of the screen
}

TEST (gizmo_follows_the_mouse_along_the_axis)
{
    const Ray ray { { 2.f, 5.f, 3.f }, glm::normalize (glm::vec3(0.f, -5.f, -3.f)) };

    // The ray passes over the X axis at x = 2.
    CHECK (std::abs (*Gizmo::closest_on_line (ray, glm::vec3(0.f), { 1.f, 0.f, 0.f }) - 2.f) < 1e-3f);
    CHECK (!Gizmo::closest_on_line ({ { 0.f, 1.f, 0.f }, { 1.f, 0.f, 0.f } }, glm::vec3(0.f), { 1.f, 0.f, 0.f }));

    CHECK (near (*Gizmo::hit_plane (ray, glm::vec3(0.f), { 0.f, 1.f, 0.f }), { 2.f, 0.f, 0.f }));
    CHECK (!Gizmo::hit_plane ({ { 0.f, 1.f, 0.f }, { 0.f, 1.f, 0.f } }, glm::vec3(0.f), { 0.f, 1.f, 0.f }));
}

TEST (kernel_pauses_only_the_simulation)
{
    Kernel  kernel;
    Counter always (10, &kernel, 10);
    Counter game   (20);

    game.set_simulation (true);
    kernel.add (always);
    kernel.add (game);
    kernel.run ();

    // Runs in frames 1 and 2 and in the step asked for in frame 6; the switch in frame 3 counts from the next one.
    CHECK (always.times == 10);
    CHECK (game.times == 4);
}

TEST (duplicate_copies_the_branch_and_keeps_outside_references)
{
    Registry      registry;
    Event_Bus     events;
    Type_Registry types;
    register_engine_types (types);
    Scene scene (registry, events, types);

    const auto named = [&registry] (const char * name, Entity parent)
    {
        const Entity entity = registry.create ();
        registry.add< Name      >(entity, name);
        registry.add< Transform >(entity).parent = parent;
        return entity;
    };

    const Entity house = named ("House", null_entity);
    const Entity table = named ("Table", house);
    named ("Lamp", table);

    const Entity copy = scene.duplicate (table);

    CHECK (registry.alive_count () == 5);
    CHECK (registry.get< Transform >(copy).parent == house);
    CHECK (children_of (registry, copy).size () == 1);
    CHECK (children_of (registry, house).size () == 2);

    CHECK (scene.entity_at (scene.address_of (copy)) == copy);
    CHECK (scene.address_of (null_entity).empty ());
}

TEST (set_parent_keeps_the_place_in_the_world)
{
    Registry registry;

    const Entity parent = registry.create ();
    const Entity child  = registry.create ();

    Transform & base = registry.add< Transform >(parent);
    base.position = { 4.f, 0.f, 1.f };
    base.rotation = glm::angleAxis (glm::radians (90.f), glm::vec3(0.f, 1.f, 0.f));
    base.scale    = glm::vec3(2.f);

    registry.add< Transform >(child).position = { 1.f, 2.f, 3.f };

    Transform_System transforms (registry);
    transforms.update ();

    set_parent (registry, child, parent);
    transforms.update ();

    CHECK (registry.get< Transform >(child).parent == parent);
    CHECK (near (registry.get< Transform >(child).get_world_position (), { 1.f, 2.f, 3.f }));
    CHECK (near (registry.get< Transform >(child).scale, glm::vec3(0.5f)));

    set_parent (registry, parent, child);                       // a loop: refused
    CHECK (registry.get< Transform >(parent).parent == null_entity);
}

TEST (what_is_selected_together_follows_the_handles)
{
    const auto near = [] (const glm::vec3 & a, const glm::vec3 & b) { return glm::distance (a, b) < 1e-4f; };

    const glm::mat4 world (1.f);

    Transform leader, other;
    leader.position = { 1.f, 0.f, 0.f };
    other .position = { 3.f, 0.f, 0.f };
    other .scale    = glm::vec3(2.f);

    Transform moved = leader;
    moved.position.y = 5.f;
    CHECK (near (Gizmo::follow (leader, moved, world, other, world).position, { 3.f, 5.f, 0.f }));

    // It turns around the one that has the handles.

    Transform turned = leader;
    turned.set_euler_degrees ({ 0.f, 90.f, 0.f });

    const Transform around = Gizmo::follow (leader, turned, world, other, world);
    CHECK (near (around.position, { 1.f, 0.f, -2.f }));
    CHECK (near (around.get_forward (), { -1.f, 0.f, 0.f }));
    CHECK (near (around.scale, glm::vec3(2.f)));

    Transform grown = leader;
    grown.scale = glm::vec3(3.f);

    const Transform bigger = Gizmo::follow (leader, grown, world, other, world);
    CHECK (near (bigger.position, { 7.f, 0.f, 0.f }));
    CHECK (near (bigger.scale, glm::vec3(6.f)));

    // Inside a parent that is turned, the place in the world is the same.

    Transform parent;
    parent.set_euler_degrees ({ 0.f, 90.f, 0.f });
    parent.position = { 0.f, 0.f, 4.f };

    const glm::mat4 inside = parent.get_local_matrix ();

    Transform child = other;
    child.position = glm::vec3(glm::inverse (inside) * glm::vec4(3.f, 0.f, 0.f, 1.f));

    const Transform result = Gizmo::follow (leader, turned, world, child, inside);
    CHECK (near (glm::vec3(inside * glm::vec4(result.position, 1.f)), { 1.f, 0.f, -2.f }));
}

TEST (changes_are_given_to_what_is_selected_together)
{
    Registry      registry;
    Event_Bus     events;
    Type_Registry types;
    register_engine_types (types);
    Scene scene (registry, events, types);

    std::vector< Entity > entities;

    for (int i = 0; i < 3; ++i)
    {
        entities.push_back (registry.create ());
        registry.add< Transform >(entities.back ()).position = { float(i), float(i), 0.f };
        if (i < 2) registry.add< Rigid_Body >(entities.back ()).friction = float(i);
    }

    const std::string before = scene.values_of (entities[0]);

    registry.get< Transform  >(entities[0]).position.y = 8.f;
    registry.get< Rigid_Body >(entities[0]).mass       = 5.f;

    scene.share_changes (entities[0], before, entities);

    CHECK (registry.get< Transform  >(entities[2]).position == glm::vec3(2.f, 8.f, 0.f));      // only that axis
    CHECK (registry.get< Rigid_Body >(entities[1]).mass     == 5.f);
    CHECK (registry.get< Rigid_Body >(entities[1]).friction == 1.f);
    CHECK (!registry.has< Rigid_Body >(entities[2]));
}
