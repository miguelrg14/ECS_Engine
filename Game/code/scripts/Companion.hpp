// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <Engine.hpp>

/// An animal that follows the target: it walks, runs when it falls behind and sits
/// looking around when it is near. The animation goes to the child that has the Animator.
class Companion final : public engine::Script
{
    engine::Entity target       = engine::null_entity;
    engine::Entity body         = engine::null_entity;

    float          near_distance = 1.8f;        // stops here
    float          run_distance  = 4.5f;        // runs from here
    float          walk_speed    = 2.2f;
    float          run_speed     = 7.f;

    float          speed         = 0.f;
    bool           moving        = false;

public:

    void reflect (engine::Archive & archive)
    {
        archive.entity ("target",        target);
        archive.field  ("near_distance", near_distance);
        archive.field  ("run_distance",  run_distance);
        archive.field  ("walk_speed",    walk_speed);
        archive.field  ("run_speed",     run_speed);
    }

    void on_create ()                 override;
    void on_update (float delta_time) override;
};
