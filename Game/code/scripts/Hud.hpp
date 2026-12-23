// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <Engine.hpp>

/// Writes the score, the time and the result of the round in the interface of the scene.
/// It only reads Game_State: how everything looks is decided in the editor.
class Hud final : public engine::Script
{
    engine::Entity game     = engine::null_entity;          // the one with the Game_State

    engine::Entity orbs     = engine::null_entity;
    engine::Entity time     = engine::null_entity;
    engine::Entity time_bar = engine::null_entity;
    engine::Entity message  = engine::null_entity;
    engine::Entity hint     = engine::null_entity;

    engine::Entity result   = engine::null_entity;          // the canvas that appears at the end
    engine::Entity title    = engine::null_entity;
    engine::Entity detail   = engine::null_entity;

public:

    void reflect (engine::Archive & archive)
    {
        archive.entity ("game",     game);
        archive.entity ("orbs",     orbs);
        archive.entity ("time",     time);
        archive.entity ("time_bar", time_bar);
        archive.entity ("message",  message);
        archive.entity ("hint",     hint);
        archive.entity ("result",   result);
        archive.entity ("title",    title);
        archive.entity ("detail",   detail);
    }

    void on_update (float delta_time) override;

private:

    void write (engine::Entity text, const std::string & value, const glm::vec3 & color) const;
};
