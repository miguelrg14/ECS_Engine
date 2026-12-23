// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "editor/Theme.hpp"

#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <glm/vec2.hpp>
#include <glm/vector_relational.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <stdexcept>

namespace engine
{

    namespace
    {

        glm::vec3 hex (std::uint32_t color)
        {
            return glm::vec3(float(color >> 16 & 255u), float(color >> 8 & 255u), float(color & 255u)) / 255.f;
        }

        /// Amount of light, as the eye sees it.
        float luminance (const glm::vec3 & color)
        {
            const auto linear = [] (float value) { return value <= 0.04045f ? value / 12.92f : std::pow ((value + 0.055f) / 1.055f, 2.4f); };

            return 0.2126f * linear (color.r) + 0.7152f * linear (color.g) + 0.0722f * linear (color.b);
        }

        /// As it is after being written in the file, so that a saved theme is the one that was checked.
        glm::vec3 rounded (const glm::vec3 & color) { return glm::floor (glm::clamp (color, 0.f, 1.f) * 255.f + 0.5f) / 255.f; }

        constexpr std::size_t light_theme = 5;              // Candy, in get_themes

        /// A colour by how light it looks (0 to 1), how strong it is and its angle of hue (OKLCH).
        /// What the screen cannot show loses strength until it can.
        glm::vec3 from_oklch (float lightness, float chroma, float degrees)
        {
            const float angle = glm::radians (degrees);

            for (;;)
            {
                const float a = chroma * std::cos (angle), b = chroma * std::sin (angle);

                const auto cube = [] (float value) { return value * value * value; };

                const float l = cube (lightness + 0.3963377774f * a + 0.2158037573f * b);
                const float m = cube (lightness - 0.1055613458f * a - 0.0638541728f * b);
                const float s = cube (lightness - 0.0894841775f * a - 1.2914855480f * b);

                const glm::vec3 linear
                (
                     4.0767416621f * l - 3.3077115913f * m + 0.2309699292f * s,
                    -1.2684380046f * l + 2.6097574011f * m - 0.3413193965f * s,
                    -0.0041960863f * l - 0.7034186147f * m + 1.7076147010f * s
                );

                const bool fits = glm::all (glm::greaterThanEqual (linear, glm::vec3(-0.001f))) && glm::all (glm::lessThanEqual (linear, glm::vec3(1.001f)));

                if (fits || chroma < 0.002f)
                {
                    const auto screen = [] (float value)
                    {
                        value = std::clamp (value, 0.f, 1.f);
                        return value <= 0.0031308f ? 12.92f * value : 1.055f * std::pow (value, 1.f / 2.4f) - 0.055f;
                    };

                    return { screen (linear.r), screen (linear.g), screen (linear.b) };
                }

                chroma -= 0.002f;
            }
        }

        /// The angle of hue of a colour in OKLab.
        float hue_angle (const glm::vec3 & color)
        {
            const auto linear = [] (float value) { return value <= 0.04045f ? value / 12.92f : std::pow ((value + 0.055f) / 1.055f, 2.4f); };

            const float r = linear (color.r), g = linear (color.g), b = linear (color.b);

            const float l = std::cbrt (0.4122214708f * r + 0.5363325363f * g + 0.0514459929f * b);
            const float m = std::cbrt (0.2119034982f * r + 0.6806995451f * g + 0.1073969566f * b);
            const float s = std::cbrt (0.0883024619f * r + 0.2817188376f * g + 0.6299787005f * b);

            const float to_red    = 1.9779984951f * l - 2.4285922050f * m + 0.4505937099f * s;
            const float to_yellow = 0.0259040371f * l + 0.7827717662f * m - 0.8086757660f * s;

            return glm::degrees (std::atan2 (to_yellow, to_red));
        }

        /// The eight tints for a theme around a colour: each keeps its own hue, pulled a little
        /// towards that one. A grey colour leaves them where they are and softer.
        std::array< glm::vec3, tint_count > make_tints (float hue, float saturation, bool light)
        {
            constexpr float hues[tint_count] { 20.f, 55.f, 92.f, 150.f, 195.f, 255.f, 300.f, 350.f };

            std::array< glm::vec3, tint_count > tints;

            for (std::size_t i = 0; i < tint_count; ++i)
            {
                const float away  = std::remainder (hue - hues[i], 360.f);                      // the short way round
                const float angle = hues[i] + std::clamp (away * 0.15f, -14.f, 14.f) * saturation;

                const float lightness = light ? (i == 2 ? 0.56f : 0.54f) : (i == 2 ? 0.86f : 0.76f);
                const float chroma    = (light ? 0.13f : 0.11f) + (light ? 0.07f : 0.06f) * saturation;

                tints[i] = rounded (from_oklch (lightness, chroma, angle));
            }

            return tints;
        }

        constexpr const char * tint_names[tint_count] { "red", "orange", "yellow", "green", "teal", "blue", "violet", "pink" };

        const glm::vec3 white (1.f), black (0.f);

        std::string to_hex (const glm::vec3 & color)
        {
            const glm::vec3 value = rounded (color) * 255.f;

            char text[8];
            std::snprintf (text, sizeof(text), "#%02X%02X%02X", int(value.r + 0.5f), int(value.g + 0.5f), int(value.b + 0.5f));
            return text;
        }

        glm::vec3 from_hex (const nlohmann::json & value)
        {
            const std::string text = value.is_string () ? value.get< std::string > () : std::string();

            if (text.size () != 7 || text[0] != '#' || text.find_first_not_of ("0123456789abcdefABCDEF", 1) != std::string::npos)
            {
                throw std::runtime_error ("A colour of the theme is not written as #RRGGBB: " + value.dump ());
            }

            return hex (std::uint32_t(std::stoul (text.substr (1), nullptr, 16)));
        }

        /// `hue` goes from 0 to 1 around the wheel.
        glm::vec3 from_hsv (float hue, float saturation, float value)
        {
            const float turn = (hue - std::floor (hue)) * 6.f;

            const auto channel = [&] (float shift)
            {
                const float place = std::fmod (turn + shift, 6.f);
                return value - value * saturation * std::clamp (std::min (place, 4.f - place), 0.f, 1.f);
            };

            return { channel (5.f), channel (3.f), channel (1.f) };
        }

        glm::vec2 hue_and_saturation (const glm::vec3 & color)
        {
            const float high = std::max ({ color.r, color.g, color.b }), low = std::min ({ color.r, color.g, color.b }), range = high - low;

            if (range < 0.001f) return { 0.f, 0.f };

            const float turn = high == color.r ? (color.g - color.b) / range : high == color.g ? (color.b - color.r) / range + 2.f : (color.r - color.g) / range + 4.f;

            return { turn / 6.f, range / high };
        }

        /// A step of 2 % of every channel towards another colour. It is never lost when rounding.
        void move_towards (glm::vec3 & color, const glm::vec3 & target) { color = rounded (color + glm::clamp (target - color, -0.02f, 0.02f)); }

        template< typename Enough >
        void move_until (glm::vec3 & color, const glm::vec3 & target, Enough enough)
        {
            for (int step = 0; step < 50 && !enough (); ++step) move_towards (color, target);
        }

        float contrast_over (const glm::vec3 & color) { return compute_contrast (choose_text_color (color), color); }

        /// The worst contrast of the text of the menus over the left end of the gradient.
        float left_of_gradient (const Theme & theme)
        {
            const glm::vec3 front = choose_text_color (theme.gradient[0]);

            float worst = 21.f;

            for (const float place : { 0.f, 0.05f, 0.1f, 0.15f, 0.2f }) worst = std::min (worst, compute_contrast (front, theme.along_gradient (place)));

            return worst;
        }

        float right_of_gradient (const Theme & theme) { return compute_contrast (choose_text_color (theme.gradient[2]), theme.along_gradient (0.97f)); }

        float closest_tints (const Theme & theme)
        {
            float closest = 10.f;

            for (std::size_t a = 0; a < tint_count; ++a)
            {
                for (std::size_t b = a + 1; b < tint_count; ++b) closest = std::min (closest, glm::distance (theme.tints[a], theme.tints[b]));
            }

            return closest;
        }

    }

    glm::vec3 Theme::along_gradient (float place) const
    {
        const float scaled = std::clamp (place, 0.f, 1.f) * 2.f;

        return scaled < 1.f ? glm::mix (gradient[0], gradient[1], scaled) : glm::mix (gradient[1], gradient[2], scaled - 1.f);
    }

    bool Theme::is_light () const { return luminance (window) > 0.4f; }

    const std::vector< Theme > & get_themes ()
    {
        // Every theme has its own tints, made to go with its surfaces. They keep their order and
        // their meaning: red, orange, yellow, green, teal, blue, violet, pink. Chosen in OKLCH,
        // so that inside a theme none of them shines more than the others (yellow, a bit).
        static const std::vector< Theme > themes
        {
            // name, deep, window, raised, text, dim, accent, gradient
            // tints
            { "Genesis", hex (0x0B071C), hex (0x17122E), hex (0x2F2556), hex (0xF2EFFE), hex (0xADA5D6), hex (0x9E80FF), { hex (0x5528DB), hex (0xDC248E), hex (0xFE9C48) },
              { hex (0xFE677E), hex (0xFE9C53), hex (0xFAD03E), hex (0x56DC85), hex (0x16D9D4), hex (0x67AAFF), hex (0xB18BFF), hex (0xFC76CD) } },

            { "Lagoon", hex (0x001620), hex (0x002631), hex (0x004352), hex (0xECFAFD), hex (0x8FBBC7), hex (0x2AD9C7), { hex (0x0251C2), hex (0x00B5B3), hex (0xA9E85E) },
              { hex (0xFA7C77), hex (0xFBA95B), hex (0xEEDD6C), hex (0x82E27D), hex (0x3ADCCD), hex (0x4EB6F3), hex (0xA09CF3), hex (0xF688BB) } },

            { "Aurora", hex (0x070A22), hex (0x0B1933), hex (0x02403D), hex (0xE8F9F8), hex (0x82B8C6), hex (0x34E4B1), { hex (0x2239A1), hex (0x04B9D2), hex (0x54F08D) },
              { hex (0xF5688A), hex (0xF9A275), hex (0xE9E882), hex (0x45DD8E), hex (0x47DEEE), hex (0x689CFE), hex (0xBC88F4), hex (0xF08CDB) } },

            { "Ember", hex (0x1E0611), hex (0x310F1C), hex (0x561E2E), hex (0xFEF0EC), hex (0xD3A5A7), hex (0xFF8559), { hex (0xA80C5F), hex (0xF75125), hex (0xFFC846) },
              { hex (0xFF5352), hex (0xFE9045), hex (0xFFCD56), hex (0x97CE67), hex (0x61D4CA), hex (0x79A8F6), hex (0xCA7EE1), hex (0xFF7BB1) } },

            { "Jungle", hex (0x02150A), hex (0x0A2514), hex (0x1D4324), hex (0xEFFBED), hex (0x9FC09F), hex (0x86E15C), { hex (0x005E49), hex (0x68C23A), hex (0xFEDC54) },
              { hex (0xFA6349), hex (0xFA9B1D), hex (0xFBDA37), hex (0x76DA4E), hex (0x5AD3B2), hex (0x57BAEA), hex (0xB392E3), hex (0xFA82A6) } },

            { "Candy", hex (0xF0D6EE), hex (0xFEF8FC), hex (0xF5DEF5), hex (0x361A4C), hex (0x795A8C), hex (0xCA2D8E), { hex (0x7CB4FC), hex (0xFF8ACF), hex (0xFEC675) },
              { hex (0xD01840), hex (0xB45002), hex (0x8C6800), hex (0x067E3F), hex (0x067B80), hex (0x2D66D8), hex (0x7C42D3), hex (0xC41C83) } },

            { "Studio", hex (0x0E0F17), hex (0x1A1D27), hex (0x303649), hex (0xF1F3F8), hex (0xA5ACBF), hex (0x58BAF5), { hex (0x353453), hex (0x415D9F), hex (0x49C1EA) },
              { hex (0xEB8182), hex (0xECA56F), hex (0xEBD47D), hex (0x7ED09C), hex (0x77CFCF), hex (0x76AFEE), hex (0xAD9AE6), hex (0xE792BE) } },
        };

        return themes;
    }

    float compute_contrast (const glm::vec3 & a, const glm::vec3 & b)
    {
        const float light = luminance (a), other = luminance (b);

        return (std::max (light, other) + 0.05f) / (std::min (light, other) + 0.05f);
    }

    glm::vec3 choose_text_color (const glm::vec3 & background)
    {
        const glm::vec3 dark (0.06f, 0.04f, 0.10f), light (1.f);

        return compute_contrast (background, light) >= compute_contrast (background, dark) ? light : dark;
    }

    // ------------------------------------------------------------------------
    // Themes of the user

    std::string to_text (const Theme & theme)
    {
        nlohmann::ordered_json file
        {
            { "name",   theme.name            },
            { "deep",   to_hex (theme.deep)   },
            { "window", to_hex (theme.window) },
            { "raised", to_hex (theme.raised) },
            { "text",   to_hex (theme.text)   },
            { "dim",    to_hex (theme.dim)    },
            { "accent", to_hex (theme.accent) },
        };

        for (const glm::vec3 & color : theme.gradient) file["gradient"].push_back (to_hex (color));

        for (std::size_t i = 0; i < tint_count; ++i) file["tints"][tint_names[i]] = to_hex (theme.tints[i]);

        return file.dump (4, ' ', false, nlohmann::ordered_json::error_handler_t::replace);
    }

    Theme theme_from_text (const std::string & text)
    {
        const nlohmann::json file = nlohmann::json::parse (text);

        if (!file.is_object ()) throw std::runtime_error ("The theme is not an object");

        const bool light = file.contains ("window") && Theme{ {}, {}, from_hex (file["window"]), {}, {}, {}, {}, {}, {} }.is_light ();

        Theme theme = get_themes ()[light ? light_theme : 0];   // Candy or Genesis

        theme.name = file.contains ("name") && file["name"].is_string () ? file["name"].get< std::string > () : "";

        if (theme.name.empty ()) theme.name = "Theme";

        const auto read = [] (const nlohmann::json & object, const char * name, glm::vec3 & color)
        {
            if (object.contains (name)) color = from_hex (object[name]);
        };

        read (file, "deep",   theme.deep);
        read (file, "window", theme.window);
        read (file, "raised", theme.raised);
        read (file, "text",   theme.text);
        read (file, "dim",    theme.dim);
        read (file, "accent", theme.accent);

        if (file.contains ("gradient"))
        {
            const nlohmann::json & gradient = file["gradient"];

            if (!gradient.is_array () || gradient.size () > 3) throw std::runtime_error ("The gradient of the theme is three colours");

            for (std::size_t i = 0; i < gradient.size (); ++i) theme.gradient[i] = from_hex (gradient[i]);
        }

        if (file.contains ("tints"))
        {
            if (!file["tints"].is_object ()) throw std::runtime_error ("The tints of the theme are colours by name");

            for (std::size_t i = 0; i < tint_count; ++i) read (file["tints"], tint_names[i], theme.tints[i]);
        }

        return theme;
    }

    std::vector< Theme_Problem > find_problems (const Theme & theme)
    {
        std::vector< Theme_Problem > problems;

        const auto need = [&problems] (float contrast, float needed, std::string text)
        {
            if (contrast < needed) problems.push_back ({ std::move(text), contrast, needed });
        };

        need (compute_contrast (theme.text,   theme.window), 7.f,  "The text is hard to read on the windows");
        need (compute_contrast (theme.text,   theme.raised), 4.5f, "The text is hard to read on buttons and fields");
        need (compute_contrast (theme.dim,    theme.window), 4.5f, "The soft text is hard to read on the windows");
        need (compute_contrast (theme.accent, theme.window), 3.f,  "What is selected would not be seen: the accent is like the windows");

        for (std::size_t i = 0; i < tint_count; ++i)
        {
            const std::string name = tint_names[i];

            need (compute_contrast (theme.tints[i], theme.window), 3.f,  "The " + name + " icons are hard to see on the windows");
            need (contrast_over (theme.tints[i]),                  4.5f, "The text on the " + name + " buttons is hard to read");
        }

        need (left_of_gradient  (theme), 4.5f, "The menus are hard to read over the start of the gradient");
        need (right_of_gradient (theme), 4.5f, "The name of the scene is hard to read over the end of the gradient");

        // Not a contrast: how far the two most alike are.
        if (const float closest = closest_tints (theme); closest <= 0.1f) problems.push_back ({ "Two of the tints are almost the same colour", closest, 0.1f });

        return problems;
    }

    Theme make_theme (const std::string & name, const glm::vec3 & color, bool light)
    {
        const glm::vec2 base = hue_and_saturation (color);
        const float     hue  = base.x;
        const glm::vec3 pure = from_hsv (hue, base.y, 1.f);

        const auto mixed = [&pure] (const glm::vec3 & ground, float amount) { return rounded (glm::mix (ground, pure, amount)); };

        Theme theme;

        theme.name   = name;
        theme.deep   = light ? mixed ({ 0.93f, 0.93f, 0.95f }, 0.16f) : mixed ({ 0.030f, 0.030f, 0.045f }, 0.05f);
        theme.window = light ? mixed ({ 0.99f, 0.99f, 1.00f }, 0.04f) : mixed ({ 0.070f, 0.070f, 0.095f }, 0.08f);
        theme.raised = light ? mixed ({ 0.95f, 0.95f, 0.96f }, 0.13f) : mixed ({ 0.140f, 0.140f, 0.185f }, 0.18f);
        theme.text   = light ? mixed ({ 0.13f, 0.09f, 0.17f }, 0.12f) : mixed ({ 0.950f, 0.950f, 0.970f }, 0.06f);
        theme.dim    = rounded (glm::mix (theme.text, theme.window, 0.35f));
        theme.accent = rounded (color);
        theme.tints  = make_tints (hue_angle (rounded (color)), base.y, light);

        const float saturation = base.y * (light ? 0.55f : 0.8f), value = light ? 1.f : 0.72f;

        for (std::size_t i = 0; i < theme.gradient.size (); ++i)
        {
            theme.gradient[i] = rounded (from_hsv (hue + (float(i) - 1.f) / 9.f, saturation, value));       // 40 degrees apart
        }

        return fix_contrast (theme);
    }

    Theme fix_contrast (Theme theme)
    {
        if (find_problems (theme).empty ()) return theme;

        for (glm::vec3 * each : { &theme.deep, &theme.window, &theme.raised, &theme.text, &theme.dim, &theme.accent }) *each = rounded (*each);
        for (glm::vec3 & each : theme.gradient) each = rounded (each);
        for (glm::vec3 & each : theme.tints)    each = rounded (each);

        // The end of the scale where the text goes: white on a dark window, black on a light one.

        const bool      dark = compute_contrast (white, theme.window) >= compute_contrast (black, theme.window);
        const glm::vec3 end  = dark ? white : black, far = dark ? black : white;

        const auto text_can = [&end] (const glm::vec3 & background, float needed) { return compute_contrast (end, background) >= needed; };

        // With a window in the middle of the scale no text could be read: the backgrounds move away.

        for (int step = 0; step < 50 && !text_can (theme.window, 7.2f); ++step)
        {
            move_towards (theme.deep,   far);
            move_towards (theme.window, far);
            move_towards (theme.raised, far);
        }

        move_until (theme.raised, far, [&] { return text_can (theme.raised, 4.6f); });
        move_until (theme.text,   end, [&] { return compute_contrast (theme.text, theme.window) >= 7.f && compute_contrast (theme.text, theme.raised) >= 4.5f; });
        move_until (theme.dim,    end, [&] { return compute_contrast (theme.dim,    theme.window) >= 4.5f; });
        move_until (theme.accent, end, [&] { return compute_contrast (theme.accent, theme.window) >= 3.f; });

        for (glm::vec3 & tint : theme.tints)
        {
            move_until (tint, end, [&] { return compute_contrast (tint, theme.window) >= 3.f && contrast_over (tint) >= 4.5f; });
        }

        // The colour of the text over each end is decided once, and that end moves away from it.

        const auto away_from_text = [] (const glm::vec3 & color) { return choose_text_color (color) == white ? black : white; };

        const glm::vec3 left = away_from_text (theme.gradient[0]);

        for (int step = 0; step < 50 && left_of_gradient (theme) < 4.5f; ++step)
        {
            move_towards (theme.gradient[0], left);
            move_towards (theme.gradient[1], left);
        }

        const glm::vec3 right = away_from_text (theme.gradient[2]);

        move_until (theme.gradient[2], right, [&] { return right_of_gradient (theme) >= 4.5f; });

        // What could not be fixed by moving colours comes from a theme that is known to be right.

        if (find_problems (theme).empty ()) return theme;

        theme.tints = get_themes ()[dark ? 0 : light_theme].tints;

        if (find_problems (theme).empty ()) return theme;

        Theme known = get_themes ()[dark ? 0 : light_theme];
        known.name  = theme.name;
        return known;
    }

}
