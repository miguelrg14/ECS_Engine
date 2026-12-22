// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace engine
{

    /// Commands that are written while the program runs. The engine adds its own and the game
    /// can add more:
    ///
    ///     console.add ({ "gravity", "<value>", "Changes the gravity",
    ///                    [&] (const Console::Arguments & arguments) { world.set_gravity (Console::to_float (arguments.at (0))); } });
    ///
    /// A command that throws only leaves its message in the log.
    class Console
    {
    public:

        using Arguments = std::vector< std::string >;

        struct Command
        {
            std::string name;
            std::string usage;                                              // arguments, for the help
            std::string help;
            std::function< void (const Arguments & arguments) > run;
            std::function< std::vector< std::string > () >      options;    // for the first argument; may be empty
        };

    private:

        std::vector< Command >     commands;            // sorted by name
        std::vector< std::string > pending;
        std::vector< std::string > history;

    public:

        /// Adds "help".
        Console ();

        /// Replaces the one with the same name, if there is one.
        void add (Command command);

        /// Runs a line now. False if there is no such command or it failed.
        bool execute (const std::string & line);

        /// Leaves a line for the next run_pending: a command can load another scene, which cannot
        /// happen in the middle of a system.
        void submit      (std::string line);
        void run_pending ();

        /// Whole lines that start with what is written so far.
        std::vector< std::string > complete (const std::string & line) const;

        const std::vector< Command     > & get_commands () const { return commands; }
        const std::vector< std::string > & get_history  () const { return history;  }          // the last one at the end

    public:

        /// Words separated by spaces; the ones between quotes can have spaces inside.
        static Arguments split (std::string_view line);

        /// They throw std::runtime_error if the text is something else.
        static float to_float (const std::string & text);
        static bool  to_bool  (const std::string & text);           // on, off, true, false, 1, 0

    private:

        const Command * find (std::string_view name) const;
    };

}
