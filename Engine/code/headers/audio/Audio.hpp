// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "Mixer.hpp"

#include <SDL.h>

namespace engine
{

    /// The sound card. SDL asks for samples from a thread of its own, so every access to the
    /// mixer takes the lock of the device. On a computer without audio everything does nothing.
    class Audio
    {
        Mixer             mixer;
        SDL_AudioDeviceID device = 0;
        bool              muted  = false;
        float             volume = 0.7f;

    public:

        Audio ();
       ~Audio ();

        Audio (const Audio & ) = delete;
        Audio & operator = (const Audio & ) = delete;

        Mixer::Voice_Id play         (std::shared_ptr< const Sound > sound, const Mixer::Settings & settings = {});
        void            stop         (Mixer::Voice_Id id);
        void            change       (Mixer::Voice_Id id, const Mixer::Settings & settings);
        void            set_listener (const glm::vec3 & position, const glm::vec3 & right);

        void            set_volume   (float value);
        void            set_muted    (bool value);
        void            set_paused   (bool value);

        bool            is_available () const { return device != 0; }
        bool            is_muted     () const { return muted;  }
        float           get_volume   () const { return volume; }

    private:

        static void SDLCALL fill (void * self, Uint8 * stream, int bytes);
    };

}
