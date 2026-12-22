// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Game_Rules.hpp"

#include "../Game_Components.hpp"
#include "../Game_Events.hpp"

#include <algorithm>

using namespace engine;

void Game_Rules::on_create ()
{
    subscribe< Trigger_Enter >([this] (const Trigger_Enter & event) { on_trigger (event); });

    start_round ();
}

void Game_Rules::on_update (float delta_time)
{
    Game_State & state = get< Game_State >();

    if (input ().was_key_pressed (SDL_SCANCODE_R) || input ().was_pad_pressed (SDL_CONTROLLER_BUTTON_START)) start_round ();

    state.invulnerable = std::max (state.invulnerable - delta_time, 0.f);

    if (state.round != Round::playing) return;

    state.elapsed += delta_time;

    if (state.elapsed >= state.time_limit) finish (false);
}

void Game_Rules::start_round ()
{
    Registry   & world = registry ();
    Game_State & state = get< Game_State >();

    for (Entity orb : orbs) if (world.valid (orb)) world.destroy (orb);
    orbs.clear ();

    for (const glm::vec3 & position : orb_positions)
    {
        const Entity orb = spawn ("prefabs/orb.json");

        world.get< Transform >(orb).position = position;

        orbs.push_back (orb);
    }

    state = { .time_limit = state.time_limit };
    state.total = int(orbs.size ());

    world.get< Transform >(player).position = start;

    log_info ("Game_Rules: new round, %d orbs, %.0f seconds", state.total, double(state.time_limit));
}

void Game_Rules::on_trigger (const Trigger_Enter & event)
{
    Registry   & world = registry ();
    Game_State & state = get< Game_State >();

    if (event.other != player || !world.valid (event.trigger) || state.round != Round::playing) return;

    if (world.has< Orb >(event.trigger))
    {
        const glm::vec3 position = world.get< Transform >(event.trigger).position;

        destroy (event.trigger);
        ++state.collected;

        publish (Orb_Collected{ state.collected, state.total, position });
        log_info ("Game_Rules: orb %d / %d", state.collected, state.total);

        if (state.collected == state.total) finish (true);
    }
    else if (world.has< Drone >(event.trigger) && state.invulnerable <= 0.f)
    {
        world.get< Transform >(player).position = start;
        state.invulnerable = 1.5f;

        publish (Player_Caught{ event.trigger });
        log_info ("Game_Rules: caught by a drone, back to the start");
    }
}

void Game_Rules::finish (bool won)
{
    Game_State & state = get< Game_State >();

    state.round = won ? Round::won : Round::lost;

    publish (Round_Over{ won, state.elapsed });
    log_info ("Game_Rules: %s after %.1f s, %d / %d orbs", won ? "won" : "time is up", double(state.elapsed), state.collected, state.total);
}
