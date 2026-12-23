// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Game_Types.hpp"

#include "Game_Components.hpp"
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

void register_game_types (engine::Type_Registry & types)
{
    types.component< Game_State >("Game_State");
    types.tag      < Orb        >("Orb");
    types.tag      < Drone      >("Drone");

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
