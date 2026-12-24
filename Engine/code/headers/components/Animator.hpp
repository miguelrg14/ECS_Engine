// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "animation/Animation_Player.hpp"
#include "animation/Model.hpp"

#include <memory>
#include <string>
#include <vector>

#include <glm/mat4x4.hpp>

namespace engine
{

    /// Moves the skeleton of the entity's mesh. The Mesh_Renderer has to use the mesh of the
    /// same model. With a `graph`, its parameters choose what plays:
    /// animator.player.set (*animator.graph, "speed", 3.f). Without one it plays `clip`: change it
    /// at any moment and Animation_System fades from the old one.
    struct Animator
    {
        std::shared_ptr< Model >           model;
        std::shared_ptr< Animation_Graph > graph;           // null or without layers: plays `clip`

        std::string clip;
        float       speed        = 1.f;
        float       fade_seconds = 0.25f;

        // Written by Animation_System.

        const Animation_Clip * playing       = nullptr;
        const Animation_Clip * previous      = nullptr;
        float                  time          = 0.f;
        float                  previous_time = 0.f;
        float                  fade          = 1.f;         // 1: the new clip only

        Animation_Player                       player;
        std::shared_ptr< const Graph_Binding > binding;
        std::vector< Animation_Player::Told >  told;        // events of this frame

        std::vector< glm::mat4 > bones;                     // empty until the first update
    };

}
