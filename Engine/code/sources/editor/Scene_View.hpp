// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "editor/Workspace.hpp"
#include "renderer/Render_Target.hpp"

namespace engine
{

    /// The scene inside a window of the editor. What is dragged from the assets is dropped here.
    class Scene_View
    {
        Editor_Services & services;
        Workspace       & workspace;

        Color_Target target;
        int          wanted_width  = 0;             // of the window, in pixels
        int          wanted_height = 0;

    public:

        Scene_View (Editor_Services & given_services, Workspace & given_workspace)
        :
            services (given_services ),
            workspace(given_workspace)
        {
        }

        void draw (bool & open, float delta_time);

        /// The last image over the whole screen.
        void draw_over_screen () const;

        /// After everything is on the screen: changing the size empties the image.
        void apply_size ();

        /// The next frame goes to the image, with the size it had.
        void prepare ();

    private:

        void draw_options ();
    };

}
