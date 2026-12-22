// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "System.hpp"

namespace engine
{

    struct Animator;

    /// Advances every Animator and leaves in it the matrices of its bones. The vertices are
    /// moved by the GPU, when the Renderer draws them.
    class Animation_System final : public System
    {
    public:

        explicit Animation_System (Registry & registry);

        void execute (float delta_time) override;

        /// One Animator. It only touches that component, so several can be updated at once.
        static void update (Animator & animator, float delta_time);
    };

}
