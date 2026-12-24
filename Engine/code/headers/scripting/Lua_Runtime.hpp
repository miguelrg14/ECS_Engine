// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "scripting/Script_Value.hpp"

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace engine
{

    class Input;
    class Registry;

    /// The scripts of a project that are Lua files: it reads them, runs them inside limits and reads
    /// them again when they change. It has to live longer than the scripts that use it.
    class Lua_Runtime
    {
    public:

        /// What the scripts can reach.
        struct Services
        {
            Registry    & registry;
            const Input & input;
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

        /// What `time ()` says goes on while the game runs.
        void advance (float delta_time);

        std::size_t get_memory () const;
    };

}
