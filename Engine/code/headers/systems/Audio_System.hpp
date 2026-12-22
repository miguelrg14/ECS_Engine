// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "System.hpp"
#include "audio/Mixer.hpp"

#include <unordered_map>

namespace engine
{

    class Audio;
    class Kernel;

    /// Puts the listener where the active camera is and keeps one voice playing per
    /// Audio_Source. The sound stops with the game when it is paused or being edited.
    class Audio_System final : public System
    {
        struct Playing
        {
            Mixer::Voice_Id id;
            const Sound   * sound;
            bool            seen;           // its entity still exists
        };

        Audio        & audio;
        const Kernel & kernel;

        std::unordered_map< Entity, Playing > playing;

    public:

        Audio_System (Registry & registry, Audio & audio, const Kernel & kernel);

        void execute (float delta_time) override;
    };

}
