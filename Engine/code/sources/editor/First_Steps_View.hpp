// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "editor/First_Steps.hpp"
#include "editor/Workspace.hpp"

#include <string>
#include <vector>

namespace engine
{

    /// The window that welcomes: the projects, the scenes of this one and what there is to try.
    class First_Steps_View
    {
        Editor_Services & services;
        Workspace       & workspace;

        std::vector< std::string > scenes;          // from the assets folder, read when it appears
        std::vector< Workspace::Recent_Project > recent;

        bool shows = false;

    public:

        First_Steps_View (Editor_Services & given_services, Workspace & given_workspace) : services (given_services), workspace (given_workspace) {}

        void open () { shows = true; }
        void draw ();

    private:

        void draw_header   ();

        void draw_projects ();
        void draw_steps    ();
    };

}
