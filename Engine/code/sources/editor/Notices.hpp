// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "editor/Icons.hpp"
#include "editor/Theme.hpp"

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace engine
{

    /// Small messages that come into a corner of the editor and leave on their own.
    class Notices
    {
    public:

        struct Notice
        {
            Icon        icon;
            Tint        tint;
            std::string text;
            std::function< void () > on_click;              // empty: pressing it opens the console
            float       age   = 0.f;                        // in seconds
            unsigned    count = 1;                          // times that it was said
        };

        static constexpr std::size_t most    = 4;
        static constexpr float       life    = 4.5f;
        static constexpr float       arrival = 0.2f;
        static constexpr float       leaving = 0.6f;

    private:

        std::vector< Notice > notices;                      // the newest last

    public:

        /// The same text again only counts, and stays longer.
        void add (Icon icon, Tint tint, std::string text, std::function< void () > on_click = {});

        /// Makes them older and forgets the ones whose time has passed.
        void update (float delta_time);

        /// Inside a frame of ImGui. True if one without something of its own to do was pressed.
        bool draw (bool less_motion);

        static float opacity_at (float age);
        static float slide_at   (float age);                // 1 is outside, 0 in its place

        const std::vector< Notice > & get_all () const { return notices; }
    };

}
