// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "System.hpp"
#include "events/Event_Bus.hpp"

#include <vector>

namespace engine
{

    class Audio;
    class Input;
    class Lua_Runtime;
    class Resource_Manager;
    class Physics_System;
    class Scene;
    class Window;

    /// Runs every Script of every Script_Component: on_create the first time,
    /// then on_update each frame.
    ///
    /// The entities are listed before running any script, so scripts may create
    /// entities and bind scripts (they start next frame) or destroy entities
    /// through Script::destroy (applied at the end of the pass).
    class Script_System final : public System
    {
        friend class Script;

        Event_Bus        & events;
        const Input      & input;
        Window           * window;
        Resource_Manager * resources;
        Scene            * scene = nullptr;
        Audio            * audio = nullptr;
        Physics_System   * physics = nullptr;
        Lua_Runtime      * lua = nullptr;

        std::vector< Entity > snapshot;
        std::vector< Entity > to_destroy;

    public:

        Script_System (Registry & registry, Event_Bus & events, const Input & input,
                       Window * window = nullptr, Resource_Manager * resources = nullptr);

        /// Lets scripts spawn prefabs.
        void set_scene (Scene & given_scene) { scene = &given_scene; }

        /// Lets scripts play sounds.
        void set_audio (Audio & given_audio) { audio = &given_audio; }

        /// Lets scripts ask what is around and push bodies.
        void set_physics (Physics_System & given_physics) { physics = &given_physics; }
        void set_lua     (Lua_Runtime      & given_lua    ) { lua     = &given_lua;     }

        /// Gives a script what it needs and calls its on_create, if it has not been done.
        void prepare (Script & script, Entity entity);

        /// The object and what is under it go away at the end of the pass.
        void request_destroy (Entity entity);

        void execute  (float delta_time) override;

        /// Calls on_destroy on every created script (the game is ending).
        void finalize () override;

    private:

        void destroy_requested ();
    };

}
