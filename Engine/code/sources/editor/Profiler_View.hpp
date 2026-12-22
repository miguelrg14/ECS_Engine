// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "core/Profiler.hpp"

#include <cstdint>
#include <string>

namespace engine
{

    /// The last frames as bars, and what every thread and the graphics card did in one of them.
    class Profiler_View
    {
        bool          started    = false;           // the first time it is shown, it starts recording
        std::uint64_t selected   = 0;               // number of the frame
        bool          follow     = true;            // the last one, while recording
        double        next_frame = 0.0;             // when to change to a newer one

        float zoom   = 1.f;                         // 1: the whole frame
        float scroll = 0.f;                         // left edge, 0..1 of the frame

    public:

        void draw ();

    private:

        const Profiler::Frame * choose_frame  ();
        void                    draw_history  (const Profiler::Frame * frame);
        void                    draw_timeline (const Profiler::Frame & frame);
        void                    draw_tooltip  (const Profiler::Lane & lane, const Profiler::Span & span) const;
    };

}
