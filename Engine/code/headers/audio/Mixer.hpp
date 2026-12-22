// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <glm/vec3.hpp>

namespace engine
{

    /// Samples of a sound: one channel, at Mixer::rate, from -1 to 1.
    struct Sound
    {
        std::vector< float > samples;

        /// Any WAV file. Throws std::runtime_error if it cannot be read.
        static std::shared_ptr< Sound > from_file (const std::string & path);
    };

    /// Adds up the sounds that are playing into one stereo signal. It knows nothing about the
    /// sound card (see Audio), so it can be tested without one.
    class Mixer
    {
    public:

        static constexpr int rate = 48000;

        /// Identifies a sound that is playing. It is never reused; 0 is none.
        using Voice_Id = std::uint32_t;

        struct Settings
        {
            float     volume   = 1.f;
            float     pitch    = 1.f;               // also the speed
            bool      loop     = false;
            bool      in_world = false;             // false: the same in both ears, at any distance
            glm::vec3 position { 0.f };
            float     radius   = 20.f;              // silent beyond it
        };

    private:

        struct Voice
        {
            Voice_Id                       id;
            std::shared_ptr< const Sound > sound;
            Settings                       settings;
            double                         cursor = 0.0;            // in samples
            float                          left   = -1.f;           // volume of the last block; -1: none yet
            float                          right  = -1.f;
        };

        std::vector< Voice > voices;
        Voice_Id             last_id = 0;
        float                volume  = 1.f;
        glm::vec3            ears       { 0.f };
        glm::vec3            ears_right { 1.f, 0.f, 0.f };

    public:

        static constexpr std::size_t max_voices = 48;

        /// 0 when too many sounds are playing.
        Voice_Id play         (std::shared_ptr< const Sound > sound, const Settings & settings);
        void     stop         (Voice_Id id);
        void     change       (Voice_Id id, const Settings & settings);
        bool     is_playing   (Voice_Id id) const;

        /// Where the listener is and which way its right ear points.
        void     set_listener (const glm::vec3 & position, const glm::vec3 & right) { ears = position; ears_right = right; }
        void     set_volume   (float value) { volume = value; }

        /// Writes `frames` pairs of samples, left and right.
        void     mix          (float * output, std::size_t frames);

        std::size_t get_voice_count () const { return voices.size (); }

    private:

        void compute_gains (const Settings & settings, float & left, float & right) const;
    };

}
