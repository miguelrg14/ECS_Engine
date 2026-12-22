// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "audio/Audio.hpp"

#include "core/Log.hpp"

#include <algorithm>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <utility>

namespace engine
{

    namespace
    {

        struct Lock
        {
            SDL_AudioDeviceID device;

            explicit Lock (SDL_AudioDeviceID given) : device(given) { SDL_LockAudioDevice (device); }
           ~Lock () { SDL_UnlockAudioDevice (device); }

            Lock (const Lock & ) = delete;
            Lock & operator = (const Lock & ) = delete;
        };

    }

    std::shared_ptr< Sound > Sound::from_file (const std::string & path)
    {
        SDL_AudioSpec format;
        Uint8       * bytes = nullptr;
        Uint32        size  = 0;

        if (!SDL_LoadWAV (path.c_str (), &format, &bytes, &size)) throw std::runtime_error ("Sound: cannot load '" + path + "': " + SDL_GetError ());

        SDL_AudioCVT conversion;

        if (SDL_BuildAudioCVT (&conversion, format.format, format.channels, format.freq, AUDIO_F32SYS, 1, Mixer::rate) < 0)
        {
            SDL_FreeWAV (bytes);
            throw std::runtime_error ("Sound: cannot convert '" + path + "': " + SDL_GetError ());
        }

        // SDL converts in place: the buffer has to hold the largest of the steps.
        std::vector< Uint8 > buffer (std::size_t(size) * std::size_t(conversion.len_mult));
        std::copy (bytes, bytes + size, buffer.begin ());
        SDL_FreeWAV (bytes);

        conversion.buf = buffer.data ();
        conversion.len = int(size);
        if (conversion.needed) SDL_ConvertAudio (&conversion); else conversion.len_cvt = int(size);

        const float * samples = reinterpret_cast< const float * >(buffer.data ());

        auto sound = std::make_shared< Sound >();
        sound->samples.assign (samples, samples + std::size_t(conversion.len_cvt) / sizeof(float));
        return sound;
    }

    Audio::Audio ()
    {
        if (SDL_InitSubSystem (SDL_INIT_AUDIO) != 0)
        {
            log_warning ("Audio: not available (%s)", SDL_GetError ());
            return;
        }

        SDL_AudioSpec wanted {};
        wanted.freq     = Mixer::rate;
        wanted.format   = AUDIO_F32SYS;
        wanted.channels = 2;
        wanted.samples  = 1024;                             // 21 ms
        wanted.callback = fill;
        wanted.userdata = this;

        // 0: SDL converts if the card does not work like this.
        device = SDL_OpenAudioDevice (nullptr, 0, &wanted, nullptr, 0);

        if (!device) { log_warning ("Audio: no device (%s)", SDL_GetError ()); return; }

        mixer.set_volume (volume);
        SDL_PauseAudioDevice (device, 0);
    }

    Audio::~Audio ()
    {
        if (device) SDL_CloseAudioDevice (device);          // waits for the callback to end

        if (SDL_WasInit (SDL_INIT_AUDIO)) SDL_QuitSubSystem (SDL_INIT_AUDIO);
    }

    void Audio::fill (void * self, Uint8 * stream, int bytes)
    {
        static_cast< Audio * >(self)->mixer.mix (reinterpret_cast< float * >(stream), std::size_t(bytes) / (2 * sizeof(float)));
    }

    Mixer::Voice_Id Audio::play (std::shared_ptr< const Sound > sound, const Mixer::Settings & settings)
    {
        if (!device) return 0;

        const Lock lock (device);
        return mixer.play (std::move(sound), settings);
    }

    void Audio::stop (Mixer::Voice_Id id)
    {
        if (!device) return;

        const Lock lock (device);
        mixer.stop (id);
    }

    void Audio::change (Mixer::Voice_Id id, const Mixer::Settings & settings)
    {
        if (!device) return;

        const Lock lock (device);
        mixer.change (id, settings);
    }

    void Audio::set_listener (const glm::vec3 & position, const glm::vec3 & right)
    {
        if (!device) return;

        const Lock lock (device);
        mixer.set_listener (position, right);
    }

    void Audio::set_volume (float value)
    {
        volume = value;

        if (!device) return;

        const Lock lock (device);
        mixer.set_volume (muted ? 0.f : volume);
    }

    void Audio::set_muted (bool value)
    {
        muted = value;
        set_volume (volume);
    }

    void Audio::set_paused (bool value)
    {
        if (device) SDL_PauseAudioDevice (device, value ? 1 : 0);
    }

}
