// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "scripting/Script_Value.hpp"

#include <chrono>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace engine
{

    class Audio;
    class Event_Bus;
    class Input;
    class Physics_System;
    class Registry;
    class Resource_Manager;
    class Scene;
    class Script_System;
    class Type_Registry;

    /// The scripts of a project that are Lua files: it reads them, runs them inside limits and reads
    /// them again when they change. It has to live longer than the scripts that use it.
    class Lua_Runtime
    {
    public:

        /// What the scripts can reach.
        /// What scripts reach. The last three can be null: then what needs them does nothing.
        struct Services
        {
            Registry            & registry;
            Event_Bus           & events;
            const Type_Registry & types;
            Scene               & scene;
            const Input         & input;
            Script_System       & scripts;
            Resource_Manager    * resources = nullptr;
            Physics_System      * physics   = nullptr;
            Audio               * audio     = nullptr;
        };

        struct State;                                       // private to the sources of the engine

    private:

        std::unique_ptr< State > state;

        friend class Lua_Script;

    public:

        explicit Lua_Runtime (std::string assets_folder);
       ~Lua_Runtime ();

        Lua_Runtime (const Lua_Runtime & ) = delete;
        Lua_Runtime & operator = (const Lua_Runtime & ) = delete;

        void connect (const Services & services);

        /// Reads and runs the file the first time. Empty if it cannot be used.
        const std::vector< Script_Field > & fields_of (const std::string & file);

        /// Why the file, as it is now, cannot be used, in plain words. Empty if it can.
        const std::string & problem_of (const std::string & file);

        /// The files that were read again since the last call, with or without success.
        std::vector< std::string > reload_changed ();

        /// The limit of time of each call. Off in a finished game.
        void set_watched (bool value);

        /// How long one call of a script can take before it is stopped: a second.
        void                      set_time_limit (std::chrono::milliseconds value);
        std::chrono::milliseconds get_time_limit () const;

        /// How much all the scripts together can hold: 256 MB.
        void        set_memory_limit (std::size_t bytes);
        std::size_t get_memory_limit () const;

        /// The scene that a script has asked to load, once.
        std::optional< std::string > take_scene ();

        /// What `time ()` says goes on while the game runs.
        void advance (float delta_time);

        std::size_t get_memory () const;

        /// What one file of the project is costing.
        struct Cost
        {
            std::string file;
            std::size_t objects      = 0;               // that are running it
            float       milliseconds = 0.f;             // in the last frame, all of them together
        };

        /// One for each file that has been read, in the order of their names.
        std::vector< Cost > get_costs () const;

        /// Every name that the engine gives to scripts: "find", "input.is_down", "self:after",
        /// "object.name", "vec:length", "on_update"... Not the ones of the libraries of Lua.
        std::vector< std::string > get_names () const;
    };

}
