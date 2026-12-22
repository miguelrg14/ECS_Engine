// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Test_Framework.hpp"

#include <audio/Mixer.hpp>
#include <components/Particle_Emitter.hpp>
#include <core/Input.hpp>
#include <systems/Particle_System.hpp>

#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

using namespace engine;

namespace
{

    std::shared_ptr< Sound > make_constant (std::size_t samples, float value)
    {
        auto sound = std::make_shared< Sound >();
        sound->samples.assign (samples, value);
        return sound;
    }

    bool close (float a, float b) { return std::abs (a - b) < 1e-3f; }

}

TEST (mixer_plays_a_sound_once_and_a_loop_forever)
{
    Mixer mixer;
    std::vector< float > output (200);

    const auto once = mixer.play (make_constant (50, 0.1f), {});
    const auto loop = mixer.play (make_constant (50, 0.1f), { .loop = true });

    mixer.mix (output.data (), 100);

    CHECK (close (output[0],   std::tanh (0.2f)));
    CHECK (close (output[199], std::tanh (0.1f)));
    CHECK (!mixer.is_playing (once));
    CHECK ( mixer.is_playing (loop));

    mixer.stop (loop);
    CHECK (mixer.get_voice_count () == 0);
}

TEST (mixer_places_sounds_in_the_world)
{
    Mixer mixer;
    std::vector< float > output (20);

    mixer.set_listener (glm::vec3(0.f), { 1.f, 0.f, 0.f });
    const auto voice = mixer.play (make_constant (1000, 0.5f), { .loop = true, .in_world = true, .position = { 2.f, 0.f, 0.f }, .radius = 10.f });

    mixer.mix (output.data (), 10);
    CHECK (output[1] > 0.2f);                       // on the right
    CHECK (std::abs (output[0]) < 1e-3f);

    mixer.change (voice, { .loop = true, .in_world = true, .position = { 0.f, 0.f, -20.f }, .radius = 10.f });
    mixer.mix (output.data (), 10);                 // fades along this block
    mixer.mix (output.data (), 10);
    CHECK (output[0] == 0.f && output[1] == 0.f);   // out of reach
}

TEST (mixer_pitch_changes_the_length_and_loud_sums_do_not_clip)
{
    Mixer mixer;
    std::vector< float > output (120);

    const auto fast = mixer.play (make_constant (100, 1.f), { .pitch = 2.f });
    for (int i = 0; i < 10; ++i) mixer.play (make_constant (100, 1.f), {});

    mixer.mix (output.data (), 60);

    CHECK (!mixer.is_playing (fast));
    CHECK (std::ranges::all_of (output, [] (float value) { return value <= 1.f; }));
}

TEST (mixer_has_a_limit_of_voices)
{
    Mixer mixer;
    for (std::size_t i = 0; i < Mixer::max_voices; ++i) CHECK (mixer.play (make_constant (10, 0.f), {}) != 0);

    CHECK (mixer.play (make_constant (10, 0.f), {}) == 0);
    CHECK (mixer.play (nullptr, {}) == 0);
}

TEST (particles_are_born_at_their_rate_and_die)
{
    Particle_Emitter emitter;
    emitter.rate     = 10.f;
    emitter.burst    = 5;
    emitter.lifetime = 0.5f;

    Particle_System::update (emitter, glm::mat4(1.f), 0.05f);
    CHECK (emitter.particles.size () == 5);         // half a particle is owed

    Particle_System::update (emitter, glm::mat4(1.f), 0.05f);
    CHECK (emitter.particles.size () == 6);

    emitter.rate = 0.f;
    for (int i = 0; i < 12; ++i) Particle_System::update (emitter, glm::mat4(1.f), 0.05f);
    CHECK (emitter.particles.empty ());
}

TEST (particles_leave_inside_the_cone_of_the_entity)
{
    Particle_Emitter emitter;
    emitter.rate   = 0.f;
    emitter.burst  = 200;
    emitter.spread = 20.f;

    // The entity lies down: its +Y points to +X of the world.
    const glm::mat4 world (glm::vec4(0.f, -1.f, 0.f, 0.f), glm::vec4(1.f, 0.f, 0.f, 0.f), glm::vec4(0.f, 0.f, 1.f, 0.f), glm::vec4(3.f, 0.f, 0.f, 1.f));

    Particle_System::update (emitter, world, 0.f);

    CHECK (emitter.particles.size () == 200);
    CHECK (std::ranges::all_of (emitter.particles, [] (const Particle & particle)
    {
        return glm::normalize (particle.velocity).x >= std::cos (glm::radians (20.1f)) && particle.position == glm::vec3(3.f, 0.f, 0.f);
    }));
}

TEST (dead_zone_ignores_the_centre_and_reaches_the_edge)
{
    CHECK (apply_dead_zone ({ 0.1f, 0.1f }, 0.2f) == glm::vec2(0.f));
    CHECK (close (apply_dead_zone ({ 1.f, 0.f }, 0.2f).x, 1.f));
    CHECK (close (apply_dead_zone ({ 0.6f, 0.f }, 0.2f).x, 0.5f));
    CHECK (close (glm::length (apply_dead_zone ({ 1.f, 1.f }, 0.2f)), 1.f));
}
