// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "editor/Toolbar_Fit.hpp"

#include <algorithm>
#include <cmath>

namespace engine
{

    Toolbar_Fit fit_toolbar (float width, float em, float side, float gap)
    {
        const float pad = std::floor (em * 0.5f);

        const auto buttons = [&] (int count) { return float(count) * side + float(count - 1) * gap; };

        Toolbar_Fit fit;

        // Given up in this order until it fits. Move, rotate, scale and Play always stay.

        for (int given_up = 0; given_up <= 4; ++given_up)
        {
            fit.play_text = given_up < 1;
            fit.windows   = given_up < 2;
            fit.history   = given_up < 3;
            fit.options   = given_up < 4;

            fit.play_width  = std::floor (em * (fit.play_text ? 6.f : 3.2f));
            fit.group_width = fit.play_width + (side + gap) * 3.f;

            const float left = buttons (3) + (fit.options ? em + buttons (3) : 0.f);

            float right = fit.has_more () ? side : 0.f;

            const auto add = [&] (float piece) { right += (right > 0.f ? (piece > side ? em : gap) : 0.f) + piece; };

            if (fit.windows) add (buttons (3));
            if (fit.history) add (buttons (3));

            fit.left_end = pad + left;
            fit.right_x  = width - pad - right;

            if (fit.left_end + em + fit.group_width + em <= fit.right_x) break;
        }

        // Play in the middle if there is room; if not, between the two ends.

        const float centered = std::floor ((width - fit.group_width) * 0.5f);
        const float first    = fit.left_end + em, last = fit.right_x - em - fit.group_width;

        fit.play_x = std::max (std::min (centered, last), first);

        return fit;
    }

}
