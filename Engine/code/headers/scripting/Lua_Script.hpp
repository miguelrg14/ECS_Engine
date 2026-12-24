// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "scripting/Lua_Runtime.hpp"
#include "scripting/Script.hpp"

#include <functional>
#include <string>
#include <vector>

struct lua_State;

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

        struct Timer    { int function; float left; float period; };      // period 0: only once
        struct Waiting  { int thread;   lua_State * state; float left; }; // of self:run
        struct Listener { std::string event; int function; };

        std::vector< Timer    > timers;
        std::vector< Waiting  > waiting;
        std::vector< Listener > listeners;
        bool                    fresh    = false;           // on_create or on_reload ran in this pass: waits start in the next one
        bool                    reloaded = false;           // the file was read again: on_reload is owed
        unsigned                cleared = 0;                // times that they have been forgotten
        Entity                  holder = null_entity;       // of its table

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

        // For the runtime. The numbers are references kept inside its state.

        Entity get_holder () const { return holder; }

        void add_timer    (int function, float seconds, bool repeats);
        /// Runs a coroutine of self:run until it waits or ends. `thread` is the reference of `state`.
        void go_on (int thread, lua_State * state, int arguments);
        void add_listener (std::string event, int function);

        /// Before something is told to it from outside: on_create runs first. False if it does not run.
        bool wake (Entity entity);

        /// Calls `function` if the file has it. `push` leaves the arguments and says how many.
        void callback (const char * function, const std::function< int (lua_State *) > & push);

        /// To what self:on asked to hear that. `push` leaves the event.
        void hear (const std::string & event, const std::function< void (lua_State *) > & push);

        /// Its table, made now if another script asks for it before on_create. False if it cannot.
        bool push_table (Entity entity);

    private:

        void tick  (float delta_time);                  // the timers and what is waiting
        void clear_tasks     ();
        void clear_listeners ();
        void attempt (const std::function< void () > & work);

        Script_Class & script_class ();             // of the file
        bool sync    ();                            // false if the file cannot be used
        void start   ();
        void catch_up ();                           // on_reload, after the file was read again
        void call    (const char * function, const float * delta_time);
        void create  (Entity entity);               // its table
        void release ();
        void pull    ();                            // from the table to the slots
        void push    (const Slot & slot);
        void fail    (const std::string & message);
    };

}
