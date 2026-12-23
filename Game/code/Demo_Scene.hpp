// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <Engine.hpp>
#include <memory>
#include <vector>

/// Loads the demo level (assets/scenes/arena.json) and handles the keys that affect the whole program.
/// The game itself is made of the scripts and components named in that file:
///
/// - Game_Rules          round, score and timer (on the "Game" entity, with Game_State).
/// - Player_Controller   moves and jumps the player, publishes Jumped / Landed.
/// - Squash_And_Stretch  reacts to those events on the player.
/// - Patrol + Bob        drones flying their routes; orbs floating.
/// - Crate_Tower         stack of rigid bodies that the player can knock down.
/// - Follow_Camera       third-person camera; Fly_Camera free debug camera (Tab switches).
///
/// Walls, crates and platforms are just Box_Colliders: Collision_System keeps
/// the player out of them and reports orbs and drones as Trigger_Enter events.
/// The tower's crates also have a Rigid_Body: Physics_System simulates them.
class Demo_Scene final : public engine::Task
{
    engine::Application & application;

    engine::Entity follow_camera = engine::null_entity;
    engine::Entity fly_camera    = engine::null_entity;
    engine::Entity light_pivot   = engine::null_entity;
    engine::Entity sun           = engine::null_entity;
    engine::Entity game          = engine::null_entity;

    std::vector< engine::Entity > crowd;
    std::vector< std::shared_ptr< engine::Material > > crowd_materials;

    engine::Subscription landed_subscription;
    engine::Subscription loaded_subscription;

    float title_timer = 0.f;
    float hud_width   = 0.f;

public:

    explicit Demo_Scene (engine::Application & application);

    void initialize ()                 override;
    void execute    (float delta_time) override;
    void finalize   ()                 override;

private:

    void find_entities ();
    void switch_camera ();
    void toggle_crowd  ();
    void handle_input  (float delta_time);
    void update_title  ();
    void draw_hud      ();
    void add_debug_ui  ();
};
