// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Game_Types.hpp"

#include "Game_Components.hpp"
#include "Game_Events.hpp"
#include "scripts/Bob.hpp"
#include "scripts/Companion.hpp"
#include "scripts/Crate_Tower.hpp"
#include "scripts/Effects.hpp"
#include "scripts/Fly_Camera.hpp"
#include "scripts/Follow_Camera.hpp"
#include "scripts/Game_Rules.hpp"
#include "scripts/Hud.hpp"
#include "scripts/Patrol.hpp"
#include "scripts/Player_Controller.hpp"
#include "scripts/Squash_And_Stretch.hpp"

static void reflect (engine::Archive & archive, Game_State & state)
{
    archive.field ("time_limit", state.time_limit);         // the rest is the state of the round
}

// The state of the round, that is not saved but that a script can show.
static void reflect_state (engine::Archive & archive, Game_State & state)
{
    archive.field   ("collected",    state.collected);
    archive.field   ("total",        state.total);
    archive.field   ("elapsed",      state.elapsed);
    engine::choose  (archive, "round", state.round, { "playing", "won", "lost" });
    archive.field   ("invulnerable", state.invulnerable);
}

static void reflect (engine::Archive & archive, Jumped & event)
{
    archive.entity ("entity", event.entity);
}

static void reflect (engine::Archive & archive, Landed & event)
{
    archive.entity ("entity",       event.entity);
    archive.field  ("impact_speed", event.impact_speed);
}

static void reflect (engine::Archive & archive, Orb_Collected & event)
{
    archive.field ("collected", event.collected);
    archive.field ("total",     event.total);
    archive.field ("position",  event.position);
}

static void reflect (engine::Archive & archive, Player_Caught & event)
{
    archive.entity ("drone", event.drone);
}

static void reflect (engine::Archive & archive, Round_Over & event)
{
    archive.field ("won",     event.won);
    archive.field ("seconds", event.seconds);
}

void register_game_types (engine::Type_Registry & types)
{
    types.component< Game_State >("Game_State");
    types.tag      < Orb        >("Orb");
    types.tag      < Drone      >("Drone");

    types.with_state< Game_State > ("Game_State", reflect_state);

    types.event< Jumped        > ("jumped");
    types.event< Landed        > ("landed");
    types.event< Orb_Collected > ("orb_collected");
    types.event< Player_Caught > ("player_caught");
    types.event< Round_Over    > ("round_over");

    types.script< Bob                >("Bob");
    types.script< Companion          >("Companion");
    types.script< Crate_Tower        >("Crate_Tower");
    types.script< Effects            >("Effects");
    types.script< Fly_Camera         >("Fly_Camera");
    types.script< Follow_Camera      >("Follow_Camera");
    types.script< Game_Rules         >("Game_Rules");
    types.script< Hud                >("Hud");
    types.script< Patrol             >("Patrol");
    types.script< Player_Controller  >("Player_Controller");
    types.script< Squash_And_Stretch >("Squash_And_Stretch");
}
