// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "audio/Mixer.hpp"

#include <memory>

namespace engine
{

    /// A sound that repeats for as long as the entity exists: an engine, a fire, the music.
    /// For a sound that happens once, use Script::play_sound.
    struct Audio_Source
    {
        std::shared_ptr< Sound > sound;

        float volume   = 1.f;
        float pitch    = 1.f;
        bool  in_world = true;          // comes from the entity; false: the same everywhere
        float radius   = 12.f;          // silent beyond it
    };

}
