// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "core/Code_Place.hpp"
#include "core/Log_History.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

struct ImGuiInputTextCallbackData;

namespace engine
{

    class Console;

    /// The log, with a line to write commands: Tab completes, the arrows bring back the previous ones.
    class Console_View
    {
        Console     & console;
        Log_History & log;

        std::function< void (const Code_Place &) > open_place;

        std::vector< Log_History::Entry > entries;          // copy of the log
        std::uint64_t                     version = 0;

        char        line   [256] {};
        char        filter [64]  {};
        std::array< bool,     4 > hidden {};                // by level
        std::array< unsigned, 4 > counts {};

        int         history_place = -1;                     // -1: the line being written
        bool        to_the_end    = true;

    public:

        /// `open_place` is called when a message that names a line of a file is clicked.
        Console_View (Console & given_console, Log_History & given_log, std::function< void (const Code_Place &) > given_open_place)
        :
            console (given_console), log (given_log), open_place (std::move(given_open_place))
        {
        }

        void draw (bool take_keyboard);

    private:

        void draw_log ();
        int  on_key   (ImGuiInputTextCallbackData & data);
    };

}
