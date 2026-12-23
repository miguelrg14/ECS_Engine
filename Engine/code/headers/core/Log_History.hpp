// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <SDL.h>

#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

namespace engine
{

    /// Keeps the last messages of the log, to show them inside the program. While it lives
    /// they still go where SDL sends them. Any thread can write.
    class Log_History
    {
    public:

        static constexpr std::size_t max_entries = 1000;

        enum class Level { info, warning, error, command };

        struct Entry
        {
            Level       level;
            std::string text;
            unsigned    count = 1;              // times in a row
            std::uint64_t version = 0;          // of the last time it was written
        };

    private:

        mutable std::mutex     mutex;
        std::deque< Entry >    entries;
        std::uint64_t          version  = 0;
        SDL_LogOutputFunction  previous = nullptr;
        void                 * previous_data = nullptr;

    public:

        Log_History ();
       ~Log_History ();

        Log_History (const Log_History & ) = delete;
        Log_History & operator = (const Log_History & ) = delete;

        void add   (Level level, const std::string & text);
        void clear ();

        std::vector< Entry > get_entries () const;

        /// Changes with every message.
        std::uint64_t        get_version () const;

    private:

        static void SDLCALL receive (void * self, int category, SDL_LogPriority priority, const char * message);
    };

}
