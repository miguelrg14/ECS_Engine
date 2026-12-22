// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Test_Framework.hpp"

#include <components.hpp>
#include <core/Input.hpp>
#include <scene/Scene.hpp>
#include <scene/Type_Registry.hpp>
#include <systems/Script_System.hpp>

#include <cstdio>
#include <stdexcept>
#include <string>

using namespace engine;

namespace
{

    class Follower final : public Script
    {
    public:

        Entity target = null_entity;
        float  speed  = 1.f;

        void reflect (Archive & archive)
        {
            archive.entity ("target", target);
            archive.field  ("speed",  speed);
        }
    };

    struct Scene_World
    {
        Registry      registry;
        Event_Bus     events;
        Type_Registry types;
        Scene         scene { registry, events, types };

        Scene_World ()
        {
            register_engine_types (types);
            types.script< Follower >("Follower");
        }

        Entity named (const std::string & name, Entity parent = null_entity)
        {
            const Entity entity = registry.create ();
            registry.add< Name      >(entity, name);
            registry.add< Transform >(entity).parent = parent;
            return entity;
        }
    };

    /// Prefab file of a parent and a child, removed at the end of the test.
    struct Prefab_File
    {
        const char * path = "test_prefab.json";

        explicit Prefab_File (float mass = 2.f)
        {
            Scene_World source;
            const Entity root = source.named ("Robot");
            source.registry.add< Rigid_Body >(root).mass = mass;
            source.named ("Arm", root);
            source.scene.save_prefab (root, path);
        }

        ~Prefab_File () { std::remove (path); }
    };

}

TEST (scene_round_trip_keeps_components_and_text)
{
    Scene_World world;

    const Entity box = world.named ("Box");
    world.registry.get< Transform >(box).position = { 0.1f, -2.f, 3.3f };
    world.registry.add< Velocity     >(box, glm::vec3(1.f, 0.f, 0.f), glm::vec3(0.f));
    world.registry.add< Box_Collider >(box).is_static = false;

    const std::string text = world.scene.to_text ();

    Scene_World copy;
    copy.scene.from_text (text);

    const Entity loaded = copy.scene.find ("Box");

    CHECK (copy.registry.alive_count () == 1);
    CHECK (copy.registry.get< Transform    >(loaded).position == glm::vec3(0.1f, -2.f, 3.3f));
    CHECK (copy.registry.get< Velocity     >(loaded).linear.x == 1.f);
    CHECK (!copy.registry.get< Box_Collider >(loaded).is_static);
    CHECK (!copy.registry.has< Rigid_Body >(loaded));
    CHECK (copy.scene.to_text () == text);
    CHECK (text.find ("0.1,") != std::string::npos);        // not 0.10000000149
}

TEST (scene_entity_references_survive_loading)
{
    Scene_World world;

    world.registry.destroy (world.registry.create ());      // handles no longer match the ids of the file

    // The script and the child come before what they refer to.
    const Entity follower = world.named ("Follower");
    const Entity child    = world.named ("Child");
    const Entity target   = world.named ("Target");

    world.registry.get< Transform        >(child).parent = target;
    world.registry.add< Script_Component >(follower).bind< Follower >().target = target;

    world.scene.from_text (world.scene.to_text ());

    CHECK (!world.registry.valid (target));

    const Entity new_target = world.scene.find ("Target");
    auto & scripts = world.registry.get< Script_Component >(world.scene.find ("Follower")).scripts;

    CHECK (world.registry.get< Transform >(world.scene.find ("Child")).parent == new_target);
    CHECK (scripts.size () == 1);
    CHECK (dynamic_cast< Follower & >(*scripts[0]).target == new_target);
}

TEST (scene_leaves_transient_branches_out)
{
    Scene_World world;

    world.named ("Kept");
    const Entity bullet = world.named ("Bullet");
    world.registry.add< Transient >(bullet);
    world.named ("Trail", bullet);

    world.scene.from_text (world.scene.to_text ());

    CHECK (world.registry.alive_count () == 1);
    CHECK (world.scene.find ("Kept") != null_entity);
}

TEST (scene_rejects_broken_text_and_keeps_the_entities)
{
    Scene_World world;
    world.named ("Still here");

    bool thrown = false;
    try { world.scene.from_text ("{ \"entities\": ["); } catch (const std::runtime_error & ) { thrown = true; }

    CHECK (thrown);
    CHECK (world.scene.find ("Still here") != null_entity);
}

TEST (scene_ignores_unknown_types_and_missing_fields)
{
    Scene_World world;

    world.scene.from_text (R"({ "entities": [ { "id": 7, "components": { "Jetpack": {}, "Rigid_Body": { "mass": 5 } } } ] })");

    CHECK (world.registry.alive_count () == 1);

    world.registry.view< Rigid_Body >().each ([] (Rigid_Body & body)
    {
        CHECK (body.mass     == 5.f);
        CHECK (body.friction == Rigid_Body{}.friction);
    });
}

TEST (scene_announces_that_it_was_loaded)
{
    Scene_World world;

    int times = 0;
    world.events.subscribe< Scene_Loaded >([&times] (const Scene_Loaded & ) { ++times; });
    world.scene.from_text (world.scene.to_text ());

    CHECK (times == 1);
}

TEST (prefab_copies_are_independent)
{
    const Prefab_File file;
    Scene_World world;

    const Entity first  = world.scene.instantiate (file.path);
    const Entity second = world.scene.instantiate (file.path);

    CHECK (world.registry.alive_count () == 4);
    CHECK (children_of (world.registry, first ).size () == 1);
    CHECK (children_of (world.registry, second).size () == 1);

    world.registry.get< Rigid_Body >(first).mass = 9.f;

    CHECK (world.registry.get< Rigid_Body >(second).mass == 2.f);
}

TEST (scene_stores_only_what_differs_from_the_prefab)
{
    Scene_World world;
    std::string text;

    {
        const Prefab_File file (2.f);

        const Entity robot = world.scene.instantiate (file.path);
        world.registry.get< Transform >(robot).position.x = 4.f;

        text = world.scene.to_text ();

        CHECK (text.find ("test_prefab.json") != std::string::npos);
        CHECK (text.find ("position") != std::string::npos);
        CHECK (text.find ("mass")     == std::string::npos);
        CHECK (text.find ("Arm")      == std::string::npos);
    }

    const Prefab_File edited (8.f);                         // the prefab changes; the scene does not

    world.scene.from_text (text);

    const Entity robot = world.scene.find ("Robot");

    CHECK (world.registry.alive_count () == 2);
    CHECK (world.registry.get< Transform  >(robot).position.x == 4.f);
    CHECK (world.registry.get< Rigid_Body >(robot).mass == 8.f);
}

TEST (destroy_branch_takes_every_descendant)
{
    Scene_World world;

    const Entity root  = world.named ("Root");
    const Entity child = world.named ("Child", root);
    world.named ("Grandchild", child);
    const Entity other = world.named ("Other");

    destroy_branch (world.registry, root);

    CHECK (world.registry.alive_count () == 1);
    CHECK (world.registry.valid (other));
}

TEST (scene_keeps_its_environment)
{
    Scene_World world;

    Environment_Component & saved = world.registry.add< Environment_Component >(world.registry.create ());
    saved.environment.physical_sky    = false;
    saved.environment.bloom           = 0.2f;
    saved.environment.shadow_distance = 45.f;
    saved.environment.show_cascades   = true;               // a debug view: not part of the scene
    saved.fog.enabled                 = false;
    saved.fog.color                   = { 0.1f, 0.2f, 0.3f };

    Scene_World copy;
    copy.scene.from_text (world.scene.to_text ());

    int count = 0;

    copy.registry.view< Environment_Component >().each ([&count] (const Environment_Component & loaded)
    {
        ++count;
        CHECK (!loaded.environment.physical_sky);
        CHECK (loaded.environment.bloom           == 0.2f);
        CHECK (loaded.environment.shadow_distance == 45.f);
        CHECK (!loaded.environment.show_cascades);
        CHECK (!loaded.fog.enabled);
        CHECK (loaded.fog.color == glm::vec3(0.1f, 0.2f, 0.3f));
    });

    CHECK (count == 1);
}
