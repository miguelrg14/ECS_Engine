// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <array>
#include <cstddef>
#include <string>
#include <vector>

#include <glm/vec3.hpp>

namespace engine
{

    /// The colours that tell things apart in the editor: every panel, kind of component and kind
    /// of asset has one of these, the same everywhere. Each theme gives them its own tone.
    enum class Tint { red, orange, yellow, green, teal, blue, violet, pink };

    constexpr std::size_t tint_count = 8;

    /// Colours of the editor, from 0 to 1.
    struct Theme
    {
        std::string name;

        glm::vec3 deep;                                     // behind the windows
        glm::vec3 window;
        glm::vec3 raised;                                   // buttons and fields
        glm::vec3 text;
        glm::vec3 dim;                                      // text that matters less
        glm::vec3 accent;                                   // selected, active

        std::array< glm::vec3, 3 >          gradient;       // of the bar at the top and of what is highlighted
        std::array< glm::vec3, tint_count > tints;

        const glm::vec3 & get (Tint tint) const { return tints[std::size_t(tint)]; }

        /// 0 is the left end of the gradient and 1 the right one.
        glm::vec3 along_gradient (float place) const;

        bool is_light () const;
    };

    const std::vector< Theme > & get_themes ();

    /// From 1 (the same colour) to 21 (black on white), as in the accessibility guidelines (WCAG).
    /// Text needs 4.5 to be read well.
    float compute_contrast (const glm::vec3 & a, const glm::vec3 & b);

    /// Black or white, the one that is read better on that colour.
    glm::vec3 choose_text_color (const glm::vec3 & background);

    // ---- Themes of the user

    /// Something of a theme that cannot be read well, in words for who is making it.
    struct Theme_Problem
    {
        std::string text;
        float       contrast;                               // what it has
        float       needed;
    };

    /// As the file of a theme: the colours as "#RRGGBB".
    std::string to_text (const Theme & theme);

    /// Throws if it is not a theme. What is missing comes from Genesis, or from Candy if the window is light.
    Theme theme_from_text (const std::string & text);

    /// A whole theme around one colour. Its text can always be read.
    Theme make_theme (const std::string & name, const glm::vec3 & color, bool light);

    std::vector< Theme_Problem > find_problems (const Theme & theme);

    /// The nearest theme with no problems. One that has none is not touched.
    Theme fix_contrast (Theme theme);

}
