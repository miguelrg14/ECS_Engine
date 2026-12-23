// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Test_Framework.hpp"

#include <components.hpp>
#include <core/Color.hpp>
#include <core/Curve.hpp>
#include <core/Gradient.hpp>
#include <scene/Scene.hpp>
#include <scene/Type_Registry.hpp>

#include <glm/common.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <cmath>

using namespace engine;

namespace
{

    bool near (float a, float b) { return std::abs (a - b) < 1e-4f; }

    bool near (const glm::vec3 & a, const glm::vec3 & b) { return near (a.x, b.x) && near (a.y, b.y) && near (a.z, b.z); }

    /// A scene with one emitter.
    struct Curve_World
    {
        Registry      registry;
        Event_Bus     events;
        Type_Registry types;
        Scene         scene { registry, events, types };

        Curve_World () { register_engine_types (types); }

        Particle_Emitter & add ()
        {
            const Entity entity = registry.create ();
            registry.add< Name >(entity, "Spark");
            return registry.add< Particle_Emitter >(entity);
        }

        const Particle_Emitter & get () { return registry.get< Particle_Emitter >(scene.find ("Spark")); }
    };

}

TEST(a_line_is_the_same_as_mixing)
{
    const Curve line = Curve::line (0.12f, 0.55f);

    for (int i = 0; i <= 20; ++i)
    {
        const float t = float(i) / 20.f;
        CHECK(near (line.evaluate (t), glm::mix (0.12f, 0.55f, t)));
    }
}

TEST(a_smooth_curve_does_not_go_beyond_its_keys)
{
    const Curve curve ({ { 0.f, 0.f }, { 0.1f, 1.f }, { 0.9f, 1.05f }, { 1.f, 0.2f } });

    float before = curve.evaluate (0.f);

    for (int i = 1; i <= 100; ++i)
    {
        const float t = float(i) * 0.009f;                  // only the part that rises
        CHECK(curve.evaluate (t) >= before - 1e-5f);
        CHECK(curve.evaluate (t) <= 1.05f + 1e-5f);
        before = curve.evaluate (t);
    }
}

TEST(a_step_keeps_its_value_until_the_next_key)
{
    const Curve curve ({ { 0.f, 2.f, Curve::Shape::step }, { 0.5f, 5.f, Curve::Shape::step }, { 1.f, 1.f } });

    CHECK(curve.evaluate (0.f)    == 2.f);
    CHECK(curve.evaluate (0.499f) == 2.f);
    CHECK(curve.evaluate (0.5f)   == 5.f);
    CHECK(curve.evaluate (0.999f) == 5.f);
    CHECK(curve.evaluate (1.f)    == 1.f);
}

TEST(keys_are_sorted_and_stay_between_0_and_1)
{
    const Curve curve ({ { 3.f, 1.f }, { -2.f, 4.f }, { 1.f, 2.f }, { 0.5f, 3.f } });
    const auto & keys = curve.get_keys ();

    CHECK(keys.size () == 4);
    CHECK(keys.front ().time == 0.f && keys.front ().value == 4.f);
    CHECK(keys.back  ().time == 1.f);

    for (std::size_t i = 1; i < keys.size (); ++i) CHECK(keys[i].time - keys[i - 1].time >= Curve::nearest_key * 0.99f);

    const Curve crowded (std::vector< Curve::Key > (100, { 1.f, 1.f }));

    CHECK(crowded.get_keys ().size () == Curve::most_keys);
    CHECK(crowded.get_keys ().front ().time >= 0.f && crowded.get_keys ().back ().time <= 1.f);
}

TEST(a_curve_always_has_a_key)
{
    Curve curve (std::vector< Curve::Key > {});

    CHECK(curve.get_keys ().size () == 1);

    curve = Curve (0.7f);

    CHECK(curve.evaluate (0.f) == 0.7f && curve.evaluate (0.5f) == 0.7f && curve.evaluate (1.f) == 0.7f);

    curve.set_ends (0.2f, 0.4f);

    CHECK(curve == Curve::line (0.2f, 0.4f));
}

TEST(a_gradient_mixes_light_and_not_the_numbers_of_the_picker)
{
    const glm::vec3 red (1.f, 0.f, 0.f), green (0.f, 0.5f, 0.f);
    const Gradient  gradient ({ { 0.f, red }, { 1.f, green } }, { { 0.f, 1.f } });

    CHECK(near (glm::vec3(gradient.evaluate (0.5f)), (to_linear (red) + to_linear (green)) * 0.5f));
    CHECK(near (to_picker (to_linear (green)), green));
}

TEST(colour_and_opacity_have_their_own_stops)
{
    const Gradient gradient ({ { 0.5f, glm::vec3(1.f) } }, { { 0.f, 0.f }, { 0.25f, 1.f }, { 1.f, 0.5f } });

    CHECK(near (gradient.evaluate (0.125f).w, 0.5f));
    CHECK(near (gradient.evaluate (0.25f ).w, 1.f ));
    CHECK(near (gradient.evaluate (1.f   ).w, 0.5f));
    CHECK(near (glm::vec3(gradient.evaluate (0.f)), glm::vec3(1.f)));

    Gradient changed = gradient;
    changed.set_end_colors (glm::vec3(1.f, 0.f, 0.f), glm::vec3(0.f, 0.f, 1.f));

    CHECK(changed.get_colors ().size () == 2);
    CHECK(changed.get_opacities () == gradient.get_opacities ());
}

TEST(presets_keep_the_range_of_the_curve)
{
    for (int i = 0; i < int(Curve_Preset::count); ++i)
    {
        const auto preset      = Curve_Preset(i);
        const auto [low, high] = make_curve (preset, 0.2f, 0.9f).get_range ();

        CHECK(near (high, 0.9f));
        CHECK(near (low, preset == Curve_Preset::constant ? 0.9f : 0.2f));
    }

    for (int i = 0; i < int(Gradient_Preset::count); ++i) CHECK(!make_gradient (Gradient_Preset(i)).get_colors ().empty ());
}

TEST(curves_and_gradients_go_to_json_and_back)
{
    const Curve curve ({ { 0.f, 0.1f, Curve::Shape::free, 0.f, 2.5f }, { 0.3f, 0.7f, Curve::Shape::step }, { 0.6f, 0.4f }, { 1.f, 1.5f, Curve::Shape::straight } });

    Curve_World world;
    Particle_Emitter & emitter = world.add ();
    emitter.size  = curve;
    emitter.color = make_gradient (Gradient_Preset::fire);

    const std::string text = world.scene.to_text ();
    world.scene.from_text (text);

    CHECK(world.get ().size  == curve);
    CHECK(world.get ().color == make_gradient (Gradient_Preset::fire));
    CHECK(world.scene.to_text () == text);
}

TEST(a_key_is_written_in_one_line)
{
    Curve_World world;
    world.add ().size = Curve ({ { 0.f, 0.25f, Curve::Shape::straight }, { 1.f, 0.5f } });

    const std::string text = world.scene.to_text ();

    CHECK(text.find ("[0.0,0.25,\"straight\"]") != std::string::npos);
    CHECK(text.find ("[1.0,0.5]") != std::string::npos);
}
