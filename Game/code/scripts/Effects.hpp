// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <Engine.hpp>

/// Sounds and particles of the game. It only listens to events, so the rest of the
/// scripts work the same without it.
class Effects final : public engine::Script
{
    float time       = 0.f;
    float last_knock = 0.f;

public:

    void reflect (engine::Archive & ) {}

    void on_create ()                 override;
    void on_update (float delta_time) override { time += delta_time; }

private:

    void burst (const char * prefab, const glm::vec3 & position) const;
    void knock (const engine::Collision_Enter & event);
};
