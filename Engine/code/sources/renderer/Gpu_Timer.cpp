// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "renderer/Gpu_Timer.hpp"

#include <glad/glad.h>

#include <algorithm>
#include <utility>

namespace engine
{

    Gpu_Timer::~Gpu_Timer ()
    {
        for (const Frame & frame : frames)
        {
            for (const Mark & mark : frame.marks) { free_queries.push_back (mark.begin); free_queries.push_back (mark.end); }
        }

        std::erase (free_queries, 0u);

        if (!free_queries.empty ()) glDeleteQueries (GLsizei(free_queries.size ()), free_queries.data ());
    }

    std::uint32_t Gpu_Timer::take_query ()
    {
        if (free_queries.empty ())
        {
            free_queries.resize (32);
            glGenQueries (GLsizei(free_queries.size ()), free_queries.data ());
        }

        const std::uint32_t query = free_queries.back ();
        free_queries.pop_back ();
        return query;
    }

    void Gpu_Timer::begin_frame ()
    {
        can_mark = false;

        // The oldest one is the next of the ring.
        for (std::size_t i = 1; i <= frames.size (); ++i)
        {
            if (!collect (frames[(current + i) % frames.size ()])) break;
        }

        const bool was_measuring = std::exchange (measuring, Profiler::get ().is_recording ());

        depth = 0;

        if (!measuring) return;

        Frame & next = frames[(current + 1) % frames.size ()];

        if (!next.marks.empty ()) return;                 // the card is too far behind: this one is not measured

        current = (current + 1) % frames.size ();

        next.number = Profiler::get ().get_frame_number () + 1;           // the number it will get when it ends
        can_mark    = true;

        if (was_measuring) return;

        // Asking for the time makes the program wait for the card, so it is done only once.
        GLint64 card_time = 0;
        glGetInteger64v (GL_TIMESTAMP, &card_time);

        offset = Profiler::now () - card_time;
    }

    int Gpu_Timer::begin (const char * name)
    {
        if (!can_mark) return -1;

        const std::uint32_t query = take_query ();
        glQueryCounter (query, GL_TIMESTAMP);

        frames[current].marks.push_back ({ name, query, 0, depth++, Profiler::now () });

        return int(frames[current].marks.size ()) - 1;
    }

    void Gpu_Timer::end (int mark)
    {
        if (mark < 0) return;

        const std::uint32_t query = take_query ();
        glQueryCounter (query, GL_TIMESTAMP);

        frames[current].marks[std::size_t(mark)].end = query;
        --depth;
    }

    bool Gpu_Timer::collect (Frame & frame)
    {
        if (frame.marks.empty ()) return true;

        for (const Mark & mark : frame.marks)
        {
            GLint ready = GL_FALSE;
            glGetQueryObjectiv (mark.end, GL_QUERY_RESULT_AVAILABLE, &ready);
            if (!ready) return false;
        }

        std::vector< std::pair< std::int64_t, std::int64_t > > times;

        for (const Mark & mark : frame.marks)
        {
            GLuint64 begin = 0, end = 0;
            glGetQueryObjectui64v (mark.begin, GL_QUERY_RESULT, &begin);
            glGetQueryObjectui64v (mark.end,   GL_QUERY_RESULT, &end);

            times.emplace_back (std::int64_t(begin), std::int64_t(end));

            // The clocks drift apart slowly. The card cannot start something before it is asked to.
            offset = std::max (offset, mark.asked - times.back ().first);
        }

        Profiler::Lane lane { "GPU", {} };

        for (std::size_t i = 0; i < times.size (); ++i)
        {
            const Mark & mark = frame.marks[i];

            lane.spans.emplace_back (mark.name, times[i].first + offset, times[i].second + offset, mark.depth);

            free_queries.push_back (mark.begin);
            free_queries.push_back (mark.end);
        }

        frame.marks.clear ();

        Profiler::get ().add_lane (frame.number, std::move(lane));

        return true;
    }

}
