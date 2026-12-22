// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "systems/Audio_System.hpp"

#include "audio/Audio.hpp"
#include "components/Audio_Source.hpp"
#include "components/Camera_Component.hpp"
#include "components/Transform.hpp"
#include "core/Kernel.hpp"

#include <glm/geometric.hpp>

namespace engine
{

    Audio_System::Audio_System (Registry & given_registry, Audio & given_audio, const Kernel & given_kernel)
    :
        System ("Audio_System", Priority::audio, given_registry),
        audio  (given_audio ),
        kernel (given_kernel)
    {
        reads< Transform, Camera_Component, Audio_Source >();
    }

    void Audio_System::execute (float )
    {
        if (!audio.is_available ()) return;

        audio.set_paused (!kernel.is_simulation_running ());

        registry.view< Transform, Camera_Component >().each ([this] (const Transform & transform, const Camera_Component & camera)
        {
            if (camera.active) audio.set_listener (transform.get_world_position (), glm::normalize (glm::vec3(transform.world[0])));
        });

        for (auto & [entity, voice] : playing) voice.seen = false;

        registry.view< Transform, Audio_Source >().each ([this] (Entity entity, const Transform & transform, const Audio_Source & source)
        {
            if (!source.sound) return;

            const Mixer::Settings settings { source.volume, source.pitch, true, source.in_world, transform.get_world_position (), source.radius };

            const auto found = playing.find (entity);

            if (found != playing.end () && found->second.sound == source.sound.get ())
            {
                found->second.seen = true;
                audio.change (found->second.id, settings);
                return;
            }

            if (found != playing.end ()) audio.stop (found->second.id);

            playing[entity] = { audio.play (source.sound, settings), source.sound.get (), true };
        });

        std::erase_if (playing, [this] (const auto & entry)
        {
            if (!entry.second.seen) audio.stop (entry.second.id);
            return !entry.second.seen;
        });
    }

}
