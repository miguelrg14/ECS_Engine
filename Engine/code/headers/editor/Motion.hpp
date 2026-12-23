// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <cstdint>
#include <unordered_map>

namespace engine
{

    // How things move in the editor, without Dear ImGui.

    /// Nearer to the goal, the same at any frame rate. `speed` is per second.
    float approach (float value, float goal, float delta_time, float speed);

    /// Things that have just been found or made, which shine for a moment.
    class Pulses
    {
        std::unordered_map< std::uint64_t, float > ages;       // in seconds

    public:

        static constexpr float life = 0.9f;

        void  start  (std::uint64_t what) { ages[what] = 0.f; }

        /// 1 when it starts, 0 when it has ended or never did.
        float get    (std::uint64_t what) const;
        void  update (float delta_time);
    };

}
