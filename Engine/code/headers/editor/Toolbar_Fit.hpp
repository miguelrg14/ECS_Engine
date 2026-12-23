// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

namespace engine
{

    /// What fits in the toolbar. The rest goes to a menu with three dots at the right.
    struct Toolbar_Fit
    {
        bool  play_text = true, windows = true, history = true, options = true;

        float left_end    = 0.f;            // where the tools at the left end
        float play_x      = 0.f;            // of the button of Play and the ones after it
        float play_width  = 0.f;            // of the button of Play
        float group_width = 0.f;            // of Play and the ones after it
        float right_x     = 0.f;            // of what is at the right

        bool has_more () const { return !windows || !history || !options; }
    };

    /// `side` is the one of a button with an icon and `gap` the space between two of them.
    Toolbar_Fit fit_toolbar (float width, float em, float side, float gap);

}
