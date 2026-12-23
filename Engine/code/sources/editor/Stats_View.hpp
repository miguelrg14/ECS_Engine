// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "editor/Workspace.hpp"

#include <array>
#include <cstddef>

namespace engine
{

    /// Frame rate, what there is in the scene, and the time that each system takes.
    class Stats_View
    {
        Editor_Services & services;

        std::array< float, 160 > frame_times {};            // milliseconds
        std::size_t              frame_index = 0;

    public:

        explicit Stats_View (Editor_Services & given_services) : services (given_services) {}

        /// Every frame, also when the window is closed.
        void add_frame (float delta_time);

        void draw      (bool & open);

    private:

        void draw_graph () const;
    };

}
