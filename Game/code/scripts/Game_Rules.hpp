// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <Engine.hpp>
#include <vector>

/// The round: collect every orb before the time runs out; touching a drone
/// sends the player back to the start. R starts a new round.
///
/// Lives on the "Game" entity next to its Game_State. It learns what happens
/// only through events (Trigger_Enter from the collision system) and announces
/// results with Orb_Collected, Player_Caught and Round_Over.
class Game_Rules final : public engine::Script
{
    engine::Entity player = engine::null_entity;
    glm::vec3      start { 0.f };

    std::vector< glm::vec3 > orb_positions;

    std::vector< engine::Entity > orbs;

public:

    void reflect (engine::Archive & archive)
    {
        archive.entity ("player",        player);
        archive.field  ("start",         start);
        archive.field  ("orb_positions", orb_positions);
    }

    void on_create ()                 override;
    void on_update (float delta_time) override;

private:

    void start_round ();
    void on_trigger  (const engine::Trigger_Enter & event);
    void finish      (bool won);
};
