// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "scripting/Script.hpp"
#include "audio/Audio.hpp"
#include "components/Scene_Tags.hpp"
#include "resources/Resource_Manager.hpp"
#include "scene/Scene.hpp"
#include "systems/Script_System.hpp"

namespace engine
{

    Script::~Script ()
    {
        // The event bus outlives the registry that owns the scripts (see Application).
        if (event_bus)
        {
            for (Subscription & subscription : subscriptions) event_bus->unsubscribe (subscription);
        }
    }

    const std::string & Script::get_file () const
    {
        static const std::string none;
        return none;
    }

    Physics_System * Script::physics () const { return owner ? owner->physics : nullptr; }

    Entity Script::spawn (const std::string & prefab) const
    {
        if (!owner || !owner->scene) return null_entity;

        const Entity root = owner->scene->instantiate (prefab);
        registry ().add< Transient >(root);
        return root;
    }

    void Script::play_sound (const std::string & path, float volume, float pitch) const
    {
        if (!owner || !owner->audio || !resources ()) return;

        owner->audio->play (resources ()->sound (path), { .volume = volume, .pitch = pitch });
    }

    void Script::play_sound_at (const std::string & path, const glm::vec3 & position, float volume, float pitch) const
    {
        if (!owner || !owner->audio || !resources ()) return;

        owner->audio->play (resources ()->sound (path), { .volume = volume, .pitch = pitch, .in_world = true, .position = position });
    }

    void Script::destroy (Entity target) const
    {
        if (owner) owner->request_destroy (target == null_entity ? self : target);
    }

}
