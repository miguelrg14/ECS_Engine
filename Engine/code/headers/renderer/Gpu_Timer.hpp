// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "core/Profiler.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace engine
{

    /// Measures how long the graphics card takes with each part of a frame, and gives it to
    /// the Profiler as one more lane.
    ///
    /// The card works some frames behind. Its times are asked for when they are ready, so
    /// measuring does not make the program wait. Does nothing while the profiler is not recording.
    class Gpu_Timer
    {
        struct Mark
        {
            const char  * name;
            std::uint32_t begin;                // queries
            std::uint32_t end;
            int           depth;
            std::int64_t  asked;                // when the program sent it
        };

        struct Frame
        {
            std::uint64_t       number = 0;
            std::vector< Mark > marks;
        };

        std::array< Frame, 5 >       frames;
        std::size_t                  current   = 0;
        bool                         measuring = false;     // the profiler is recording
        bool                         can_mark  = false;     // and there is room for this frame
        int                          depth     = 0;
        std::int64_t                 offset    = 0;         // from the clock of the card to that of the program
        std::vector< std::uint32_t > free_queries;

    public:

        Gpu_Timer () = default;
       ~Gpu_Timer ();

        Gpu_Timer (const Gpu_Timer & ) = delete;
        Gpu_Timer & operator = (const Gpu_Timer & ) = delete;

        /// Gives the profiler the frames that are ready and starts another one.
        void begin_frame ();

        /// Returns the place of the mark, for end, or -1.
        int  begin       (const char * name);
        void end         (int mark);

    private:

        std::uint32_t take_query ();
        bool          collect    (Frame & frame);           // false: not ready yet
    };

    /// Measures from here to the end of the block, in the processor and in the card.
    class Gpu_Scope
    {
        Profile_Scope   cpu;
        Gpu_Timer     & timer;
        int             mark;

    public:

        /// The name has to be a literal: it is read some frames later.
        Gpu_Scope (Gpu_Timer & given_timer, const char * name) : cpu(name), timer(given_timer), mark(timer.begin (name)) {}
       ~Gpu_Scope () { timer.end (mark); }

        Gpu_Scope (const Gpu_Scope & ) = delete;
        Gpu_Scope & operator = (const Gpu_Scope & ) = delete;
    };

}
