// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include <glm/vec3.hpp>

namespace engine
{

    /// The colours that tell things apart in the editor: every panel, kind of component and kind
    /// of asset has one of these, the same everywhere. Each theme gives them its own tone.
    enum class Tint { red, orange, yellow, green, teal, blue, violet, pink };

    constexpr std::size_t tint_count = 8;

    constexpr std::size_t most_stops    = 8;                // of a gradient
    constexpr float       glass_opacity = 0.68f;            // of `deep`, under the text that is over the paint
    constexpr float       fill_opacity  = 0.28f;            // of the gradient, under the number of a slider

    /// The pill under the name of an object that is over the scene: dark in every theme.
    const glm::vec3       scene_label_color   = { 0.047f, 0.039f, 0.094f };
    constexpr float       scene_label_opacity = 0.69f;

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

        /// Of the bar at the top and of what is highlighted: from two to eight colours, left to right.
        std::vector< glm::vec3 >            gradient;
        std::array< glm::vec3, tint_count > tints;

        const glm::vec3 & get (Tint tint) const { return tints[std::size_t(tint)]; }

        /// 0 is the left end of the gradient and 1 the right one. Mixed as the eye sees it: it never goes through grey.
        glm::vec3 along_gradient (float place) const;

        bool is_light () const;
    };

    const std::vector< Theme > & get_themes ();

    /// From 1 (the same colour) to 21 (black on white), as in the accessibility guidelines (WCAG).
    /// Text needs 4.5 to be read well.
    float compute_contrast (const glm::vec3 & a, const glm::vec3 & b);

    /// Black or white, the one that is read better on that colour.
    glm::vec3 choose_text_color (const glm::vec3 & background);

    // ---- Colours that melt

    /// Between two colours, as strong as they are (OKLab).
    glm::vec3 mix_colors (const glm::vec3 & a, const glm::vec3 & b, float amount);

    /// `amount` of a colour over a surface. In a dark theme it keeps its hue and its strength: mixed as
    /// light does it would go grey, and a dim orange or yellow would look brown or olive, so those lean
    /// to red.
    glm::vec3 tone_over (const Theme & theme, const glm::vec3 & color, const glm::vec3 & ground, float amount);

    /// The tint after that one, the last one before the first.
    Tint next_tint (Tint tint);

    /// The tint into which a soft strip of this one goes: the next one, but from yellow to red, because a
    /// dim yellow and a dim green make olive.
    Tint fading_into (Tint tint);

    /// The colour into which a tint melts in buttons and tabs. The same tint if the text would be lost there.
    glm::vec3 melted (const Theme & theme, Tint tint);

    /// A tint for an icon over that pill: made lighter if the theme has it too dark to be seen there.
    glm::vec3 tint_over_scene (const Theme & theme, Tint tint);

    /// The worst contrast of the text over the glass, whatever the paint has behind.
    float contrast_on_glass (const Theme & theme);

    /// The same for the number of a slider.
    float contrast_on_slider (const Theme & theme);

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

    /// Throws if it is not a theme. What is missing comes from Reef, or from Pearl if the window is light.
    Theme theme_from_text (const std::string & text);

    /// A whole theme around one colour. Its text can always be read.
    Theme make_theme (const std::string & name, const glm::vec3 & color, bool light);

    std::vector< Theme_Problem > find_problems (const Theme & theme);

    /// The nearest theme with no problems. One that has none is not touched.
    Theme fix_contrast (Theme theme);

}
