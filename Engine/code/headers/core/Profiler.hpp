// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace engine
{

    /// Writes down what each thread does in each frame, and when.
    ///
    /// Code is measured with a Profile_Scope. While nothing is being recorded, one costs
    /// the reading of a flag. There is one profiler for the whole program, like the log.
    ///
    /// Each thread writes in a list of its own. new_frame, in the main thread, collects them:
    /// a span belongs to the frame in which it ends.
    class Profiler
    {
    public:

        static constexpr std::size_t max_frames = 300;

        struct Span
        {
            std::array< char, 32 > name {};             // copied: a system can be gone when its time is read
            std::int64_t           begin = 0;           // nanoseconds, as in now ()
            std::int64_t           end   = 0;
            int                    depth = 0;           // spans of the same lane around this one

            Span () = default;
            Span (std::string_view name, std::int64_t begin, std::int64_t end, int depth);

            float get_milliseconds () const { return float(end - begin) * 1e-6f; }
        };

        /// One thread, or the graphics card.
        struct Lane
        {
            std::string         name;
            std::vector< Span > spans;
        };

        struct Frame
        {
            std::uint64_t       number = 0;
            std::int64_t        begin  = 0;
            std::int64_t        end    = 0;
            std::vector< Lane > lanes;                  // the main thread first

            float get_milliseconds () const { return float(end - begin) * 1e-6f; }
        };

        /// What a thread has written since the last frame. Only Profile_Scope uses it.
        struct Thread_Log
        {
            std::mutex          mutex;                  // protects name and spans
            std::string         name;
            std::vector< Span > spans;
            int                 depth   = 0;
            const char        * current = nullptr;      // innermost scope
        };

    private:

        std::atomic< bool >                           recording { false };
        std::mutex                                    mutex;                // protects threads
        std::vector< std::shared_ptr< Thread_Log > >  threads;

        std::deque< Frame > frames;                                         // only for the main thread, from here on
        std::uint64_t       frame_number = 0;
        std::int64_t        frame_begin  = 0;                               // 0: the first one has not started
        float               spike_limit  = 0.f;

    public:

        static Profiler   & get ();
        static std::int64_t now ();                     // nanoseconds

        /// How this thread is called in the frames.
        static void         name_thread (const std::string & name);

        /// The innermost scope open in this thread, or nullptr.
        static const char * current_name ();

        static Thread_Log & thread_log ();

    public:

        /// Starting again keeps the frames there are. Stopping leaves them to be looked at.
        void set_recording (bool value);
        bool is_recording  () const { return recording.load (std::memory_order_relaxed); }

        /// Stops recording after a frame longer than this, so that it can be looked at. 0: never.
        void  set_spike_limit (float milliseconds) { spike_limit = milliseconds; }
        float get_spike_limit () const             { return spike_limit; }

        /// Ends a frame and starts the next one. The Kernel calls it.
        void new_frame ();

        /// Number of the frame being recorded, for add_lane.
        std::uint64_t get_frame_number () const { return frame_number; }

        /// For times that are known some frames later, as those of the graphics card. Does nothing
        /// if that frame is not kept any more.
        void add_lane (std::uint64_t frame_number, Lane lane);

        const std::deque< Frame > & get_frames () const { return frames; }
        void clear () { frames.clear (); }

        /// The frames as a trace that https://ui.perfetto.dev and chrome://tracing can open.
        std::string to_trace () const;
    };

    /// Measures from here to the end of the block.
    ///
    ///     const Profile_Scope scope ("Culling");
    ///
    /// The name has to live until then: a literal, or the name of a task.
    class Profile_Scope
    {
        Profiler::Thread_Log * log      = nullptr;      // nullptr: not recording
        const char           * name     = nullptr;
        const char           * previous = nullptr;
        std::int64_t           begin    = 0;

    public:

        /// A null name measures nothing.
        explicit Profile_Scope (const char * name);
       ~Profile_Scope ();

        Profile_Scope (const Profile_Scope & ) = delete;
        Profile_Scope & operator = (const Profile_Scope & ) = delete;
    };

}
