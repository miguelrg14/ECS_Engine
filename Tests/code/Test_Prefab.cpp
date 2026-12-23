// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Test_Framework.hpp"

#include <components.hpp>
#include <core/Color.hpp>
#include <scene/Scene.hpp>
#include <scene/Type_Registry.hpp>
#include <scripting/Script_Component.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <string>

using namespace engine;

namespace
{

    class Guard final : public Script
    {
    public:

        Entity target = null_entity;
        float  speed  = 1.f;
        float  sight  = 5.f;

        void reflect (Archive & archive)
        {
            archive.entity ("target", target);
            archive.field  ("speed",  speed);
            archive.field  ("sight",  sight);
        }
    };

    struct World
    {
        Registry      registry;
        Event_Bus     events;
        Type_Registry types;
        Scene         scene { registry, events, types };

        World ()
        {
            register_engine_types (types);
            types.script< Guard >("Guard");
        }

        Entity named (const std::string & name, Entity parent = null_entity)
        {
            const Entity entity = registry.create ();
            registry.add< Name      >(entity, name);
            registry.add< Transform >(entity).parent = parent;
            return entity;
        }

        Entity find (const std::string & name) const { return scene.find (name); }

        Guard & guard (Entity entity) { return static_cast< Guard & >(*registry.get< Script_Component >(entity).scripts.front ()); }

        void reload () { scene.from_text (scene.to_text ()); }

        std::size_t count (const std::string & text) const
        {
            const std::string all = scene.to_text ();
            std::size_t       times = 0;
            for (std::size_t at = all.find (text); at != std::string::npos; at = all.find (text, at + 1)) ++times;
            return times;
        }
    };

    const char * const car_path    = "test_car.json";
    const char * const street_path = "test_street.json";

    /// A car with a body, which has a light inside, and a wheel. The script of the car looks at the wheel.
    struct Car_File
    {
        explicit Car_File (float mass = 2.f)
        {
            World source;
            const Entity car   = source.named ("Car");
            const Entity body  = source.named ("Body", car);
            const Entity wheel = source.named ("Wheel", car);
            source.named ("Lamp", body);
            source.registry.add< Rigid_Body   >(car).mass = mass;
            source.registry.add< Box_Collider >(wheel);
            source.registry.add< Script_Component >(car).scripts.push_back (std::make_unique< Guard >());
            source.guard (car).target = wheel;
            source.scene.save_prefab (car, car_path);
        }

        ~Car_File () { std::remove (car_path); }
    };

    /// A street with two cars. The second one is lighter.
    struct Street_File
    {
        Street_File ()
        {
            World source;
            const Entity street = source.named ("Street");
            for (const float mass : { 2.f, 1.f })
            {
                const Entity car = source.scene.instantiate (car_path);
                source.registry.get< Transform  >(car).parent = street;
                source.registry.get< Rigid_Body >(car).mass   = mass;
            }
            source.scene.save_prefab (street, street_path);
        }

        ~Street_File () { std::remove (street_path); }
    };

    bool has (const std::vector< std::string > & list, const char * text) { return std::ranges::find (list, text) != list.end (); }

    /// An emitter as it was written before there were curves.
    const char * const old_emitter = "\"size_start\": 0.18, \"size_end\": 0.55, \"color_start\": [1.0, 0.8, 0.3], \"color_end\": [1.0, 0.3, 0.1], \"opacity\": 0.4";

    const char * const spark_path = "test_spark.json";

    /// A prefab with an emitter of that time.
    struct Old_Spark_File
    {
        Old_Spark_File ()
        {
            std::ofstream (spark_path) << "{ \"entities\": [ { \"id\": 0, \"components\": { \"Name\": { \"value\": \"Spark\" }, \"Particle_Emitter\": {" << old_emitter << "} } } ] }";
        }

        ~Old_Spark_File () { std::remove (spark_path); }
    };

    /// The text of a scene with the list that follows that name replaced by another field.
    std::string replace_list (std::string text, const std::string & name, const std::string & with)
    {
        const std::size_t from = text.find ('"' + name + "\": [");

        if (from == std::string::npos) return {};

        std::size_t at = text.find ('[', from);

        for (int depth = 0; at < text.size (); ++at)
        {
            if (text[at] == '[') ++depth;
            if (text[at] == ']' && --depth == 0) break;
        }

        return text.replace (from, at + 1 - from, with);
    }

}

TEST (prefab_copy_without_changes_only_has_its_path)
{
    const Car_File file;
    World world;
    world.scene.instantiate (car_path);

    CHECK (world.count ("components") == 1);
    CHECK (world.count ("parts")      == 0);
    CHECK (world.count ("Transform")  == 0);

    world.reload ();

    CHECK (world.registry.alive_count () == 4);
    CHECK (world.guard (world.find ("Car")).target == world.find ("Wheel"));
}

TEST (prefab_parts_keep_their_changes)
{
    const Car_File file;
    World world;
    world.scene.instantiate (car_path);

    world.registry.get< Transform    >(world.find ("Wheel")).position.x   = 3.f;
    world.registry.get< Box_Collider >(world.find ("Wheel")).is_trigger   = true;
    world.registry.get< Name         >(world.find ("Lamp")).value         = "Headlight";

    CHECK (world.count ("half_extents") == 0);              // only the fields that changed

    world.reload ();

    CHECK (world.registry.get< Transform    >(world.find ("Wheel")).position.x == 3.f);
    CHECK (world.registry.get< Box_Collider >(world.find ("Wheel")).is_trigger);
    CHECK (world.find ("Headlight") != null_entity);
    CHECK (world.registry.get< Transform >(world.find ("Headlight")).parent == world.find ("Body"));
}

TEST (prefab_changes_survive_when_the_prefab_changes)
{
    World world;
    std::string text;

    {
        const Car_File file (2.f);
        world.scene.instantiate (car_path);
        world.registry.get< Transform >(world.find ("Wheel")).position.x = 3.f;
        world.guard (world.find ("Car")).speed = 9.f;
        text = world.scene.to_text ();
    }

    const Car_File heavier (8.f);
    world.scene.from_text (text);

    CHECK (world.registry.get< Rigid_Body >(world.find ("Car")).mass == 8.f);
    CHECK (world.registry.get< Transform  >(world.find ("Wheel")).position.x == 3.f);
    CHECK (world.guard (world.find ("Car")).speed == 9.f);
    CHECK (world.guard (world.find ("Car")).target == world.find ("Wheel"));
    CHECK (text.find ("sight") == std::string::npos);
}

TEST (prefab_remembers_what_was_removed_and_added)
{
    const Car_File file;
    World world;
    const Entity car = world.scene.instantiate (car_path);

    destroy_branch (world.registry, world.find ("Body"));                          // the lamp goes with it
    world.registry.remove< Box_Collider >(world.find ("Wheel"));
    world.registry.add< Velocity >(world.find ("Wheel"));

    const Entity driver = world.named ("Driver", world.find ("Wheel"));
    world.guard (car).target = driver;

    CHECK (world.count ("removed_parts") == 1);

    world.reload ();

    CHECK (world.registry.alive_count () == 3);
    CHECK (world.find ("Body") == null_entity && world.find ("Lamp") == null_entity);
    CHECK (!world.registry.has< Box_Collider >(world.find ("Wheel")));
    CHECK (world.registry.has< Velocity >(world.find ("Wheel")));
    CHECK (world.registry.get< Transform >(world.find ("Driver")).parent == world.find ("Wheel"));
    CHECK (world.guard (world.find ("Car")).target == world.find ("Driver"));

    const std::string text = world.scene.to_text ();
    world.reload ();
    CHECK (world.scene.to_text () == text);
}

TEST (prefab_reference_can_be_emptied)
{
    const Car_File file;
    World world;
    world.guard (world.scene.instantiate (car_path)).target = null_entity;

    world.reload ();

    CHECK (world.guard (world.find ("Car")).target == null_entity);
}

TEST (prefab_inside_a_prefab_keeps_changes_at_both_levels)
{
    const Car_File    car;
    const Street_File street;
    World world;
    const Entity root = world.scene.instantiate (street_path);

    const auto cars = children_of (world.registry, root);

    CHECK (world.registry.alive_count () == 9);
    CHECK (cars.size () == 2);
    CHECK (world.registry.get< Rigid_Body >(cars[0]).mass + world.registry.get< Rigid_Body >(cars[1]).mass == 3.f);

    for (const Entity part : children_of (world.registry, cars[1])) world.registry.get< Name >(part).value += " B";

    CHECK (world.scene.entity_at (world.scene.address_of (world.find ("Wheel B"))) == world.find ("Wheel B"));

    world.reload ();

    CHECK (world.registry.alive_count () == 9);
    CHECK (world.find ("Wheel") != null_entity && world.find ("Wheel B") != null_entity);
    CHECK (world.registry.get< Transform >(world.find ("Wheel B")).parent == world.registry.get< Transform >(world.find ("Body B")).parent);
}

TEST (prefab_copy_is_duplicated_with_its_changes)
{
    const Car_File file;
    World world;
    const Entity car = world.scene.instantiate (car_path);
    world.registry.get< Transform >(world.find ("Wheel")).position.x = 3.f;
    world.named ("Driver", world.find ("Wheel"));

    const Entity copy = world.scene.duplicate (car);

    CHECK (world.registry.alive_count () == 10);
    CHECK (world.registry.has< Prefab_Instance >(copy));

    // Everything it refers to is its own, not of the first one.

    const Entity wheel = world.guard (copy).target;

    CHECK (world.registry.get< Transform >(wheel).parent == copy);
    CHECK (world.registry.get< Transform >(wheel).position.x == 3.f);
    CHECK (children_of (world.registry, wheel).size () == 1);

    // A part alone is copied as something new inside the same copy.

    const Entity part = world.scene.duplicate (wheel);

    CHECK (world.registry.get< Transform >(part).parent == copy);
    CHECK (!world.registry.has< Prefab_Part >(part));

    world.reload ();
    CHECK (world.registry.alive_count () == 12);
}

TEST (prefab_receives_the_changes_of_a_copy)
{
    const Car_File file (2.f);
    World world;
    const Entity first  = world.scene.instantiate (car_path);
    const Entity second = world.scene.instantiate (car_path);
    const Entity third  = world.scene.instantiate (car_path);

    world.registry.get< Name       >(first ).value      = "First";
    world.registry.get< Name       >(second).value      = "Second";
    world.registry.get< Name       >(third ).value      = "Third";
    world.registry.get< Transform  >(first ).position.x = 5.f;
    world.registry.get< Rigid_Body >(first ).mass       = 7.f;
    world.registry.get< Rigid_Body >(third ).mass       = 1.f;           // a change of its own
    world.named ("Driver", world.guard (first).target);

    CHECK (world.scene.make_prefab (first, car_path));

    CHECK (world.registry.alive_count () == 15);
    CHECK (world.registry.get< Rigid_Body >(world.find ("First" )).mass == 7.f);
    CHECK (world.registry.get< Rigid_Body >(world.find ("Second")).mass == 7.f);
    CHECK (world.registry.get< Rigid_Body >(world.find ("Third" )).mass == 1.f);
    CHECK (world.registry.get< Transform  >(world.find ("First" )).position.x == 5.f);
    CHECK (world.registry.get< Transform  >(world.find ("Second")).position.x == 0.f);
    CHECK (world.count ("mass")   == 1);
    CHECK (world.count ("Driver") == 0);                                    // it is in the prefab now

    World other;
    const Entity fresh = other.scene.instantiate (car_path);
    CHECK (other.registry.get< Name >(fresh).value == "Car");
    CHECK (other.registry.get< Transform >(fresh).position.x == 0.f);
    CHECK (other.registry.alive_count () == 5);
}

TEST (prefab_can_be_made_from_what_is_in_the_scene)
{
    const Car_File car;
    World world;
    const Entity street = world.named ("Street");
    const Entity inner  = world.scene.instantiate (car_path);
    world.registry.get< Transform >(inner).parent = street;
    world.registry.get< Rigid_Body >(inner).mass  = 4.f;

    CHECK (!world.scene.make_prefab (street, street_path));                 // nobody else had it: nothing is loaded again
    CHECK (world.registry.get< Prefab_Instance >(street).path == street_path);
    CHECK (world.count ("mass") == 0);

    world.reload ();
    CHECK (world.registry.alive_count () == 5);
    CHECK (world.registry.get< Rigid_Body >(world.find ("Car")).mass == 4.f);

    // A car with a street inside would never end.

    const Entity loose = world.scene.instantiate (car_path);
    const Entity more  = world.scene.instantiate (street_path);
    world.registry.get< Transform >(more).parent = loose;

    bool refused = false;
    try { world.scene.make_prefab (loose, car_path); } catch (const std::runtime_error & ) { refused = true; }
    CHECK (refused);

    std::remove (street_path);
}

TEST (prefab_changes_can_be_taken_back)
{
    const Car_File file (2.f);
    World world;
    const Entity car = world.scene.instantiate (car_path);
    world.registry.get< Transform  >(car).position.x = 5.f;
    world.registry.get< Transform  >(car).scale.x    = 2.f;
    world.registry.get< Rigid_Body >(car).mass       = 7.f;
    world.registry.get< Transform  >(world.find ("Wheel")).position.x = 3.f;
    world.named ("Driver", world.find ("Wheel"));
    destroy_branch (world.registry, world.find ("Body"));

    CHECK (has (world.scene.differences_of (car), "Rigid_Body"));
    CHECK (has (world.scene.differences_of (world.find ("Wheel")), "Transform"));
    CHECK (world.scene.differences_of (world.find ("Driver")).empty ());

    world.scene.revert_component (car, "Rigid_Body");
    CHECK (world.registry.get< Rigid_Body >(car).mass == 2.f);
    CHECK (!has (world.scene.differences_of (car), "Rigid_Body"));

    world.scene.revert_component (world.find ("Wheel"), "Transform");
    CHECK (world.registry.get< Transform >(world.find ("Wheel")).position.x == 0.f);
    CHECK (world.registry.get< Transform >(world.find ("Wheel")).parent == car);

    world.scene.revert_to_prefab (car);

    CHECK (world.registry.alive_count () == 4);
    CHECK (world.find ("Driver") == null_entity && world.find ("Lamp") != null_entity);
    CHECK (world.registry.get< Transform >(world.find ("Car")).position.x == 5.f);
    CHECK (world.registry.get< Transform >(world.find ("Car")).scale.x    == 1.f);
}

TEST (prefab_copy_can_become_normal_entities)
{
    const Car_File    car;
    const Street_File street;
    World world;
    const Entity root = world.scene.instantiate (street_path);

    world.scene.unpack (root);

    CHECK (!world.registry.has< Prefab_Instance >(root));
    CHECK (world.count (street_path) == 0);
    CHECK (world.count (car_path)    == 2);                                 // the cars are still copies

    world.reload ();
    CHECK (world.registry.alive_count () == 9);

    // The same happens to what is taken out of a copy.

    const Entity second = world.scene.instantiate (street_path);
    const Entity taken  = children_of (world.registry, second).front ();
    const auto   text   = world.registry.get< Rigid_Body >(taken).mass;
    set_parent (world.registry, taken, null_entity);
    world.registry.get< Name >(taken).value = "Taken";

    world.reload ();
    CHECK (world.registry.alive_count () == 18);
    CHECK (world.registry.get< Rigid_Body >(world.find ("Taken")).mass == text);
    CHECK (world.registry.has< Prefab_Instance >(world.find ("Taken")));
}

TEST (an_old_emitter_looks_the_same)
{
    World world;
    world.scene.from_text (std::string("{ \"entities\": [ { \"id\": 0, \"components\": { \"Name\": { \"value\": \"Dust\" }, \"Particle_Emitter\": {") + old_emitter + "} } } ] }");

    const Particle_Emitter & emitter = world.registry.get< Particle_Emitter >(world.find ("Dust"));

    CHECK (emitter.opacity == 0.4f);

    for (int i = 0; i <= 10; ++i)
    {
        const float     t     = float(i) / 10.f;
        const glm::vec3 color = glm::mix (to_linear ({ 1.f, 0.8f, 0.3f }), to_linear ({ 1.f, 0.3f, 0.1f }), t);
        const glm::vec4 found = emitter.color.evaluate (t);

        CHECK (std::abs (emitter.size.evaluate (t) - glm::mix (0.18f, 0.55f, t)) < 1e-5f);
        CHECK (glm::distance (glm::vec3(found), color) < 1e-5f);
        CHECK (std::abs (found.w - (1.f - t)) < 1e-5f);
    }
}

TEST (an_old_copy_that_changed_the_first_size_keeps_the_last_one)
{
    const Old_Spark_File file;

    World source;
    const Entity spark = source.scene.instantiate (spark_path);
    source.registry.get< Particle_Emitter >(spark).size.set_ends (0.5f, 0.55f);

    const std::string old = replace_list (source.scene.to_text (), "size", "\"size_start\": 0.5");

    CHECK (!old.empty ());

    World world;
    world.scene.from_text (old);

    const Particle_Emitter & emitter = world.registry.get< Particle_Emitter >(world.find ("Spark"));

    CHECK (emitter.size == Curve::line (0.5f, 0.55f));
}

TEST (an_old_prefab_is_not_different_from_its_copy)
{
    const Old_Spark_File file;

    World world;
    const Entity spark = world.scene.instantiate (spark_path);

    CHECK (world.scene.differences_of (spark).empty ());
    CHECK (world.count ("Particle_Emitter") == 0);

    world.reload ();

    CHECK (world.scene.differences_of (world.find ("Spark")).empty ());
}

TEST (changing_a_curve_only_saves_that_field)
{
    const Old_Spark_File file;

    World world;
    const Entity spark = world.scene.instantiate (spark_path);
    world.registry.get< Particle_Emitter >(spark).size = make_curve (Curve_Preset::bell, 0.f, 0.5f);

    CHECK (world.count ("\"size\"") == 1);
    CHECK (world.count ("\"color\"") == 0 && world.count ("\"opacity\"") == 0 && world.count ("\"rate\"") == 0);

    world.reload ();

    CHECK (world.registry.get< Particle_Emitter >(world.find ("Spark")).size == make_curve (Curve_Preset::bell, 0.f, 0.5f));
}

TEST (several_objects_receive_a_whole_curve)
{
    World world;

    const Entity first = world.named ("First"), second = world.named ("Second");
    world.registry.add< Particle_Emitter >(first);
    world.registry.add< Particle_Emitter >(second).size  = Curve (0.3f);
    world.registry.get< Particle_Emitter >(second).color = make_gradient (Gradient_Preset::ice);

    const std::string before = world.scene.values_of (first);

    world.registry.get< Particle_Emitter >(first).size = Curve::line (0.12f, 0.5f);
    world.scene.share_changes (first, before, { first, second });

    CHECK (world.registry.get< Particle_Emitter >(second).size  == Curve::line (0.12f, 0.5f));
    CHECK (world.registry.get< Particle_Emitter >(second).color == make_gradient (Gradient_Preset::ice));
}

TEST (a_curve_can_be_set_from_the_console)
{
    World world;

    const Entity spark = world.named ("Spark");
    world.registry.add< Particle_Emitter >(spark);

    // As the console gives it: without the quotes.
    world.scene.set_property (spark, "Particle_Emitter.size",  "[[0, 1, straight], [1, 1e-3, step]]");
    world.scene.set_property (spark, "Particle_Emitter.color", "{colors: [[0, 1, 0, 0]], opacity: [[0, 0.5]]}");

    const Particle_Emitter & emitter = world.registry.get< Particle_Emitter >(spark);

    CHECK (emitter.size.get_keys ().size () == 2);
    CHECK (emitter.size.get_keys ().back ().shape == Curve::Shape::step);
    CHECK (std::abs (emitter.size.get_keys ().back ().value - 0.001f) < 1e-6f);
    CHECK (emitter.color == Gradient ({ { 0.f, { 1.f, 0.f, 0.f } } }, { { 0.f, 0.5f } }));
}
