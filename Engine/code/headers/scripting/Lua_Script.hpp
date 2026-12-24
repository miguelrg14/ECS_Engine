// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "scripting/Lua_Runtime.hpp"
#include "scripting/Script.hpp"

#include <string>
#include <vector>

namespace engine
{

    struct Script_Class;

    /// A script that is a file, "scripts/door.lua", on one object. Its values are here while the game is
    /// stopped; once it runs, they are in its table of Lua.
    class Lua_Script final : public Script
    {
        struct Slot
        {
            Script_Field field;
            Script_Value value;
        };

        Lua_Runtime       & runtime;
        std::string         file;
        std::vector< Slot > slots;
        Kept_Fields         kept;                   // the values, while the file cannot be read
        std::string         error;                  // why it stopped while running
        int                 version  = 0;           // of the file, the one that the slots are from
        Script_Class      * of_file  = nullptr;     // of the file: looked for once
        int                 instance = -2;          // its table, or none
        bool                started  = false;       // on_create has run
        bool                stopped  = false;

    public:

        Lua_Script (Lua_Runtime & runtime, std::string file);
       ~Lua_Script () override;

        void on_create  () override;
        void on_update  (float delta_time) override;
        void on_destroy () override;

        const std::string & get_file () const override { return file; }

        void reflect (Archive & archive);

        /// Nothing if there is no field with that name.
        Script_Value get_value (const std::string & field);

        /// What the card says: the mistake of the file, or the error that stopped this object.
        std::string get_problem ();

        bool is_stopped () const { return stopped; }

    private:

        Script_Class & script_class ();             // of the file
        bool sync    ();                            // false if the file cannot be used
        void start   ();
        void call    (const char * function, const float * delta_time);
        void create  ();                            // its table
        void release ();
        void pull    ();                            // from the table to the slots
        void push    (const Slot & slot);
        void fail    (const std::string & message);
    };

}
