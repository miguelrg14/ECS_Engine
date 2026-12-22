// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "core/Profiler.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <utility>

namespace engine
{

    Profiler::Span::Span (std::string_view given_name, std::int64_t given_begin, std::int64_t given_end, int given_depth)
    :
        begin(given_begin),
        end  (given_end  ),
        depth(given_depth)
    {
        given_name.copy (name.data (), name.size () - 1);           // the last one stays 0
    }

    Profiler & Profiler::get ()
    {
        static Profiler profiler;
        return profiler;
    }

    std::int64_t Profiler::now ()
    {
        return std::chrono::duration_cast< std::chrono::nanoseconds >(std::chrono::steady_clock::now ().time_since_epoch ()).count ();
    }

    Profiler::Thread_Log & Profiler::thread_log ()
    {
        thread_local const std::shared_ptr< Thread_Log > log = []
        {
            auto       created = std::make_shared< Thread_Log >();
            Profiler & self    = get ();

            const std::scoped_lock lock (self.mutex);
            self.threads.push_back (created);
            return created;
        } ();

        return *log;
    }

    void Profiler::name_thread (const std::string & name)
    {
        Thread_Log & log = thread_log ();

        const std::scoped_lock lock (log.mutex);
        log.name = name;
    }

    const char * Profiler::current_name ()
    {
        return get ().is_recording () ? thread_log ().current : nullptr;
    }

    void Profiler::set_recording (bool value)
    {
        if (value == is_recording ()) return;

        frame_begin = 0;                            // what is left of this frame is not a whole one
        recording.store (value, std::memory_order_relaxed);
    }

    void Profiler::new_frame ()
    {
        if (!is_recording ()) return;

        const std::int64_t time = now ();

        Frame frame { ++frame_number, frame_begin, time, {} };

        {
            const std::scoped_lock lock (mutex);

            // Nobody else has it: its thread has ended.
            std::erase_if (threads, [] (const std::shared_ptr< Thread_Log > & log) { return log.use_count () == 1 && log->spans.empty (); });

            for (const std::shared_ptr< Thread_Log > & log : threads)
            {
                const std::scoped_lock log_lock (log->mutex);

                // A thread without a name appears only when it has done something.
                if (log->name.empty () && log->spans.empty ()) continue;

                frame.lanes.push_back ({ log->name.empty () ? "Thread" : log->name, std::exchange (log->spans, {}) });
            }
        }

        std::ranges::stable_sort (frame.lanes, [] (const Lane & a, const Lane & b)
        {
            return std::pair (a.name != "Main", a.name) < std::pair (b.name != "Main", b.name);
        });

        // They are written when they end: the inner ones first.
        for (Lane & lane : frame.lanes)
        {
            std::ranges::sort (lane.spans, [] (const Span & a, const Span & b) { return std::pair (a.begin, a.depth) < std::pair (b.begin, b.depth); });
        }

        if (std::exchange (frame_begin, time) == 0) return;

        const bool is_spike = spike_limit > 0.f && frame.get_milliseconds () > spike_limit;

        frames.push_back (std::move(frame));
        if (frames.size () > max_frames) frames.pop_front ();

        if (is_spike) set_recording (false);
    }

    void Profiler::add_lane (std::uint64_t number, Lane lane)
    {
        const auto frame = std::ranges::find (frames, number, &Frame::number);

        if (frame != frames.end ()) frame->lanes.push_back (std::move(lane));
    }

    std::string Profiler::to_trace () const
    {
        std::vector< std::string > lanes;           // place of each one in every frame
        std::string                events;
        char                       text[256];

        const auto escaped = [] (std::string_view name)
        {
            std::string result;
            for (const char c : name) { if (c == '"' || c == '\\') result += '\\'; result += static_cast< unsigned char >(c) < 32 ? ' ' : c; }
            return result;
        };

        const std::int64_t start = frames.empty () ? 0 : frames.front ().begin;

        for (const Frame & frame : frames)
        {
            for (const Lane & lane : frame.lanes)
            {
                auto place = std::ranges::find (lanes, lane.name);
                if (place == lanes.end ()) place = lanes.insert (lanes.end (), lane.name);

                for (const Span & span : lane.spans)
                {
                    // Microseconds, as the format asks for.
                    std::snprintf (text, sizeof(text), "{\"name\":\"%s\",\"ph\":\"X\",\"pid\":1,\"tid\":%d,\"ts\":%.3f,\"dur\":%.3f},\n",
                                   escaped (span.name.data ()).c_str (), int(place - lanes.begin ()), double(span.begin - start) * 1e-3, double(span.end - span.begin) * 1e-3);
                    events += text;
                }
            }
        }

        for (std::size_t i = 0; i < lanes.size (); ++i)
        {
            events += "{\"name\":\"thread_name\",\"ph\":\"M\",\"pid\":1,\"tid\":" + std::to_string (i) + ",\"args\":{\"name\":\"" + escaped (lanes[i]) + "\"}},\n";
        }

        if (!events.empty ()) events.erase (events.size () - 2, 1);         // the last comma

        return "{\"traceEvents\":[\n" + events + "]}\n";
    }

    Profile_Scope::Profile_Scope (const char * given_name)
    {
        if (!given_name || !Profiler::get ().is_recording ()) return;

        log      = &Profiler::thread_log ();
        name     = given_name;
        previous = std::exchange (log->current, name);
        ++log->depth;
        begin    = Profiler::now ();
    }

    Profile_Scope::~Profile_Scope ()
    {
        if (!log) return;

        const std::int64_t end = Profiler::now ();

        log->current = previous;
        --log->depth;

        const std::scoped_lock lock (log->mutex);
        log->spans.emplace_back (name, begin, end, log->depth);
    }

}
