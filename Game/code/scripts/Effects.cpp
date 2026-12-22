// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Effects.hpp"

#include "../Game_Events.hpp"

#include <algorithm>

using namespace engine;

void Effects::on_create ()
{
    subscribe< Jumped >([this] (const Jumped & ) { play_sound ("sounds/jump.wav", 0.35f); });

    subscribe< Landed >([this] (const Landed & event)
    {
        if (event.impact_speed < 3.f) return;               // a step down, not a jump

        play_sound ("sounds/land.wav", std::min (event.impact_speed * 0.07f, 0.9f));
        burst      ("prefabs/dust.json", registry ().get< Transform >(event.entity).position);
    });

    subscribe< Orb_Collected >([this] (const Orb_Collected & event)
    {
        // Each orb sounds a bit higher than the one before.
        play_sound ("sounds/orb.wav", 0.6f, 1.f + 0.08f * float(event.collected - 1));
        burst      ("prefabs/orb_burst.json", event.position);
    });

    subscribe< Player_Caught   >([this] (const Player_Caught   & )       { play_sound ("sounds/caught.wav", 0.6f); });
    subscribe< Round_Over      >([this] (const Round_Over      & event) { play_sound (event.won ? "sounds/win.wav" : "sounds/lose.wav", 0.7f); });
    subscribe< Collision_Enter >([this] (const Collision_Enter & event) { knock (event); });
}

void Effects::burst (const char * prefab, const glm::vec3 & position) const
{
    const Entity effect = spawn (prefab);

    if (registry ().valid (effect)) registry ().get< Transform >(effect).position = position;
}

void Effects::knock (const Collision_Enter & event)
{
    // The tower settles when it is built, and a fall is dozens of contacts: neither needs a sound for each.
    if (time < 2.f || time - last_knock < 0.05f || event.impact_speed < 0.8f) return;

    for (const Entity body : { event.a, event.b })
    {
        if (!registry ().valid (body) || !registry ().has< Rigid_Body >(body)) continue;

        const float volume = std::min (event.impact_speed * 0.12f, 0.8f);

        play_sound_at ("sounds/knock.wav", registry ().get< Transform >(body).position, volume, 0.85f + 0.3f * volume);
        last_knock = time;
        return;
    }
}
