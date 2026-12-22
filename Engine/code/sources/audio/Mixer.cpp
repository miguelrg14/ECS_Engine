// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "audio/Mixer.hpp"

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <utility>

namespace engine
{

    Mixer::Voice_Id Mixer::play (std::shared_ptr< const Sound > sound, const Settings & settings)
    {
        if (!sound || sound->samples.empty () || voices.size () >= max_voices) return 0;

        voices.push_back ({ ++last_id, std::move(sound), settings });

        return last_id;
    }

    void Mixer::stop (Voice_Id id)
    {
        std::erase_if (voices, [id] (const Voice & voice) { return voice.id == id; });
    }

    void Mixer::change (Voice_Id id, const Settings & settings)
    {
        const auto voice = std::ranges::find (voices, id, &Voice::id);

        if (voice != voices.end ()) voice->settings = settings;
    }

    bool Mixer::is_playing (Voice_Id id) const
    {
        return id != 0 && std::ranges::find (voices, id, &Voice::id) != voices.end ();
    }

    void Mixer::compute_gains (const Settings & settings, float & left, float & right) const
    {
        left = right = settings.volume * volume;

        if (!settings.in_world) return;

        const glm::vec3 away     = settings.position - ears;
        const float     distance = glm::length (away);
        const float     fall     = glm::clamp (1.f - distance / std::max (settings.radius, 0.01f), 0.f, 1.f);

        // Something very near is not on either side.
        const float side = distance > 0.f ? glm::dot (away / distance, ears_right) * std::min (distance, 1.f) : 0.f;

        // The sum of the powers stays the same from one side to the other.
        left  *= fall * fall * std::sqrt (0.5f * (1.f - side));
        right *= fall * fall * std::sqrt (0.5f * (1.f + side));
    }

    void Mixer::mix (float * output, std::size_t frames)
    {
        std::fill (output, output + frames * 2, 0.f);

        for (Voice & voice : voices)
        {
            const std::vector< float > & samples = voice.sound->samples;

            float left, right;
            compute_gains (voice.settings, left, right);

            if (voice.left < 0.f) { voice.left = left; voice.right = right; }

            // The volume goes from the old value to the new one along the block: a jump would click.
            const float left_step  = (left  - voice.left ) / float(frames);
            const float right_step = (right - voice.right) / float(frames);

            const double step = double(std::max (voice.settings.pitch, 0.01f));
            const double size = double(samples.size ());

            for (std::size_t i = 0; i < frames; ++i)
            {
                if (voice.cursor >= size)
                {
                    if (!voice.settings.loop) break;
                    voice.cursor = std::fmod (voice.cursor, size);
                }

                const auto  first  = std::size_t(voice.cursor);
                const auto  second = first + 1 < samples.size () ? first + 1 : voice.settings.loop ? 0 : first;
                const float value  = glm::mix (samples[first], samples[second], float(voice.cursor - double(first)));

                voice.left  += left_step;
                voice.right += right_step;

                output[i * 2    ] += value * voice.left;
                output[i * 2 + 1] += value * voice.right;

                voice.cursor += step;
            }

            voice.left  = left;
            voice.right = right;
        }

        std::erase_if (voices, [] (const Voice & voice) { return !voice.settings.loop && voice.cursor >= double(voice.sound->samples.size ()); });

        // Many sounds at once bend towards the limit instead of being cut.
        for (std::size_t i = 0; i < frames * 2; ++i) output[i] = std::tanh (output[i]);
    }

}
