// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Test_Framework.hpp"

// Private parts of the editor.
#include "../../Engine/code/sources/editor/Look.hpp"
#include "../../Engine/code/sources/editor/World_View.hpp"

#include <components.hpp>
#include <core/Window.hpp>
#include <editor/Toolbar_Fit.hpp>
#include <editor/Icons.hpp>
#include <editor/Theme.hpp>
#include <editor/View_Area.hpp>

#include <glm/geometric.hpp>

#include <charconv>
#include <cmath>
#include <set>
#include <string>
#include <string_view>

using namespace engine;

TEST (contrast_goes_from_1_to_21)
{
    CHECK (std::abs (compute_contrast (glm::vec3(0.f), glm::vec3(1.f)) - 21.f) < 0.01f);
    CHECK (std::abs (compute_contrast (glm::vec3(1.f), glm::vec3(0.f)) - 21.f) < 0.01f);
    CHECK (std::abs (compute_contrast (glm::vec3(0.3f), glm::vec3(0.3f)) - 1.f) < 0.001f);
}

TEST (text_can_be_read_in_every_theme)
{
    for (const Theme & theme : get_themes ())
    {
        CHECK (compute_contrast (theme.text, theme.window) >= 7.f);
        CHECK (compute_contrast (theme.text, theme.raised) >= 4.5f);
        CHECK (compute_contrast (theme.dim,  theme.window) >= 4.5f);

        for (const glm::vec3 & tint : theme.tints)
        {
            CHECK (compute_contrast (tint, theme.window) >= 3.f);                       // icons
            CHECK (compute_contrast (choose_text_color (tint), tint) >= 4.5f);          // text over them
        }

        CHECK (find_problems (theme).empty ());
    }
}

TEST (folders_of_light_themes_are_gold_and_not_olive)
{
    for (const Theme & theme : get_themes ())
    {
        if (!theme.is_light ()) continue;

        const glm::vec3 gold = theme.get (Tint::yellow);

        // Olive has nearly as much green as red.
        CHECK (gold.g < gold.r * 0.75f && gold.b < gold.g * 0.5f);
        CHECK (compute_contrast (gold, theme.window) >= 3.f);
    }

    const Theme made = make_theme ("Made", { 0.3f, 0.5f, 0.9f }, true);

    CHECK (made.get (Tint::yellow).g < made.get (Tint::yellow).r * 0.8f);
}

TEST (icons_over_the_scene_can_be_seen_in_every_theme)
{
    // The pill over a white scene, the worst that can be behind it.
    const glm::vec3 behind = glm::mix (glm::vec3(1.f), scene_label_color, scene_label_opacity);

    for (const Theme & theme : get_themes ())
    {
        for (std::size_t i = 0; i < tint_count; ++i) CHECK (compute_contrast (tint_over_scene (theme, Tint(i)), behind) >= 3.f);
    }
}

TEST (menus_can_be_read_over_the_paint)
{
    // Whatever the paint has behind, the text is on glass.

    for (const Theme & theme : get_themes ())
    {
        CHECK (contrast_on_glass (theme) >= 4.5f);

        for (int i = 0; i <= 64; ++i)
        {
            const glm::vec3 color = theme.along_gradient (float(i) / 64.f);

            for (const glm::vec3 & painted : { color, color * color, glm::mix (color, glm::vec3(1.f), 0.5f) })
            {
                CHECK (compute_contrast (theme.text, glm::mix (painted, theme.deep, glass_opacity)) >= 4.5f);
            }
        }
    }
}

TEST (a_gradient_passes_through_its_stops)
{
    for (const Theme & theme : get_themes ())
    {
        const float last = float(theme.gradient.size () - 1);

        for (std::size_t i = 0; i < theme.gradient.size (); ++i)
        {
            CHECK (glm::distance (theme.along_gradient (float(i) / last), theme.gradient[i]) < 0.001f);
        }
    }
}

TEST (a_gradient_never_goes_through_grey)
{
    // How far a colour is from the grey that looks as light (OKLab).
    const auto strength = [] (const glm::vec3 & color)
    {
        const auto linear = [] (float value) { return value <= 0.04045f ? value / 12.92f : std::pow ((value + 0.055f) / 1.055f, 2.4f); };

        const float r = linear (color.r), g = linear (color.g), b = linear (color.b);

        const float l = std::cbrt (0.4122214708f * r + 0.5363325363f * g + 0.0514459929f * b);
        const float m = std::cbrt (0.2119034982f * r + 0.6806995451f * g + 0.1073969566f * b);
        const float s = std::cbrt (0.0883024619f * r + 0.2817188376f * g + 0.6299787005f * b);

        return std::hypot (1.9779984951f * l - 2.4285922050f * m + 0.4505937099f * s, 0.0259040371f * l + 0.7827717662f * m - 0.8086757660f * s);
    };

    for (const Theme & theme : get_themes ())
    {
        for (int i = 0; i <= 64; ++i) CHECK (strength (theme.along_gradient (float(i) / 64.f)) > 0.06f);
    }
}

TEST (a_theme_with_three_stops_still_loads)
{
    const Theme read = theme_from_text (R"({ "name": "Old", "gradient": [ "#5528DB", "#DC248E", "#FE9C48" ] })");

    CHECK (read.gradient.size () == 3u);
    CHECK (read.name == "Old");

    // With fewer than two, the one of the theme under it stays.
    CHECK (theme_from_text (R"({ "gradient": [ "#000000" ] })").gradient == get_themes ()[0].gradient);
    CHECK (theme_from_text (R"({ "gradient": [] })").gradient == get_themes ()[0].gradient);
}

TEST (a_theme_can_have_from_two_to_eight_stops)
{
    std::string colors = R"("#102030", "#405060")";

    for (std::size_t count = 2; count <= most_stops; ++count)
    {
        const Theme read = theme_from_text (R"({ "gradient": [ )" + colors + " ] }");

        CHECK (read.gradient.size () == count);
        CHECK (theme_from_text (to_text (read)).gradient.size () == count);

        colors += R"(, "#708090")";
    }

    bool thrown = false;

    try                              { theme_from_text (R"({ "gradient": [ )" + colors + " ] }"); }
    catch (const std::exception & )  { thrown = true; }

    CHECK (thrown);
}

TEST (the_number_of_a_slider_can_be_read_in_every_theme)
{
    for (const Theme & theme : get_themes ())
    {
        CHECK (contrast_on_slider (theme) >= 4.5f);

        for (int i = 0; i <= 64; ++i)
        {
            const glm::vec3 fill = tone_over (theme, theme.along_gradient (float(i) / 64.f), theme.raised, fill_opacity);

            CHECK (compute_contrast (theme.text, fill) >= 4.5f);
        }
    }
}

TEST (a_melted_button_keeps_its_text)
{
    for (const Theme & theme : get_themes ())
    {
        for (std::size_t i = 0; i < tint_count; ++i)
        {
            const Tint      tint  = Tint(i);
            const glm::vec3 to    = melted (theme, tint), front = choose_text_color (theme.get (tint));

            for (int step = 0; step <= 8; ++step) CHECK (compute_contrast (front, glm::mix (theme.get (tint), to, float(step) / 8.f)) >= 4.5f);
        }
    }
}

TEST (a_chosen_row_can_be_read_in_every_theme)
{
    for (const Theme & theme : get_themes ())
    {
        for (std::size_t i = 0; i < tint_count; ++i)
        {
            const glm::vec3 first = tone_over (theme, theme.get (Tint(i)), theme.window, 0.38f);
            const glm::vec3 last  = tone_over (theme, theme.get (fading_into (Tint(i))), theme.window, 0.12f);

            for (int step = 0; step <= 8; ++step) CHECK (compute_contrast (theme.text, glm::mix (first, last, float(step) / 8.f)) >= 4.5f);
        }
    }
}

TEST (a_theme_goes_to_text_and_back)
{
    for (const Theme & theme : get_themes ())
    {
        const Theme read = theme_from_text (to_text (theme));

        CHECK (read.name == theme.name);
        CHECK (to_text (read) == to_text (theme));
        CHECK (glm::distance (read.accent, theme.accent) < 0.003f);
        CHECK (read.gradient.size () == theme.gradient.size ());
        CHECK (glm::distance (read.gradient.back (), theme.gradient.back ()) < 0.003f);
        CHECK (glm::distance (read.tints[7], theme.tints[7]) < 0.003f);
    }

    // What is missing comes from a theme of the same kind.

    CHECK (to_text (theme_from_text (R"({ "name": "Reef" })")) == to_text (get_themes ()[0]));
    CHECK (theme_from_text (R"({ "window": "#FAFAFA" })").is_light ());
    CHECK (!theme_from_text (R"({ "window": "#101010" })").is_light ());
}

TEST (a_theme_with_mistakes_is_rejected)
{
    for (const char * text : { "", "not a theme", "[1, 2]", R"({ "text": "red" })", R"({ "text": "#12345" })", R"({ "text": 7 })",
                               R"({ "gradient": "#000000" })", R"({ "tints": [ "#000000" ] })" })
    {
        bool thrown = false;

        try                              { theme_from_text (text); }
        catch (const std::exception & )  { thrown = true; }

        CHECK (thrown);
    }
}

TEST (a_theme_made_from_any_colour_can_be_read)
{
    const auto color_of = [] (float hue, float saturation, float value)
    {
        const auto channel = [&] (float shift)
        {
            const float place = std::fmod (hue / 60.f + shift, 6.f);
            return value - value * saturation * std::max (0.f, std::min ({ place, 4.f - place, 1.f }));
        };

        return glm::vec3(channel (5.f), channel (3.f), channel (1.f));
    };

    for (int hue = 0; hue < 360; hue += 15)
    {
        for (const float saturation : { 0.f, 0.35f, 0.7f, 1.f })
        {
            for (const float value : { 0.f, 0.35f, 0.7f, 1.f })
            {
                for (const bool light : { false, true })
                {
                    const Theme theme = make_theme ("Made", color_of (float(hue), saturation, value), light);

                    CHECK (find_problems (theme).empty ());
                    CHECK (theme.is_light () == light);
                    CHECK (find_problems (theme_from_text (to_text (theme))).empty ());       // after saving it too
                }
            }
        }
    }
}

TEST (fixing_the_contrast_always_works)
{
    const auto all = [] (const glm::vec3 & color)
    {
        Theme theme;

        theme.name = "Flat";
        theme.deep = theme.window = theme.raised = theme.text = theme.dim = theme.accent = color;
        theme.gradient.assign (3, color);
        theme.tints.fill (color);

        return theme;
    };

    for (const glm::vec3 & color : { glm::vec3(0.f), glm::vec3(1.f), glm::vec3(0.5f), glm::vec3(0.45f, 0.46f, 0.47f), glm::vec3(1.f, 0.f, 0.f) })
    {
        const Theme fixed = fix_contrast (all (color));

        CHECK (find_problems (fixed).empty ());
        CHECK (fixed.name == "Flat");
    }

    Theme middle  = get_themes ()[0];
    middle.window = glm::vec3(0.46f);                               // no text reaches 7 over it

    CHECK (!find_problems (middle).empty ());
    CHECK (find_problems (fix_contrast (middle)).empty ());
}

TEST (a_theme_that_is_right_is_not_touched)
{
    for (const Theme & theme : get_themes ())
    {
        const Theme fixed = fix_contrast (theme);

        CHECK (fixed.text == theme.text);
        CHECK (fixed.window == theme.window);
        CHECK (fixed.gradient == theme.gradient);
        CHECK (fixed.tints == theme.tints);
    }
}

TEST (every_built_in_theme_has_tints_of_its_own)
{
    const auto & themes = get_themes ();

    CHECK (themes.size () == 9u);
    CHECK (themes[0].name == "Reef" && themes[1].name == "Pearl" && themes[2].name == "Genesis");
    CHECK (!themes[0].is_light () && themes[1].is_light ());

    for (std::size_t a = 0; a < themes.size (); ++a)
    {
        for (std::size_t b = a + 1; b < themes.size (); ++b) CHECK (themes[a].tints != themes[b].tints);

        // Red, green and blue mark the axes: they have to be told apart at once.

        const glm::vec3 & red = themes[a].get (Tint::red), & green = themes[a].get (Tint::green), & blue = themes[a].get (Tint::blue);

        CHECK (red.r > red.g && red.r > red.b);
        CHECK (green.g > green.r && green.g > green.b);
        CHECK (blue.b > blue.r && blue.b > blue.g);
    }
}

TEST (themes_have_different_names_and_tints)
{
    std::set< std::string > names;

    for (const Theme & theme : get_themes ())
    {
        CHECK (names.insert (theme.name).second);

        for (std::size_t a = 0; a < tint_count; ++a)
        {
            for (std::size_t b = a + 1; b < tint_count; ++b) CHECK (glm::distance (theme.tints[a], theme.tints[b]) > 0.1f);
        }

        CHECK (glm::distance (theme.along_gradient (0.f), theme.gradient[0]) < 0.001f);
        CHECK (glm::distance (theme.along_gradient (1.f), theme.gradient.back ()) < 0.001f);
    }
}

TEST (every_icon_is_well_written)
{
    for (int i = 0; i < int(Icon::count); ++i)
    {
        const std::string_view text = get_shapes (Icon(i));

        CHECK (!text.empty ());

        std::size_t place = 0;

        while (place < text.size ())
        {
            const char kind = text[place++];

            CHECK (std::string_view("cdDrbBpPfF").find (kind) != std::string_view::npos);

            std::size_t count = 0;

            while (place < text.size ())
            {
                if (text[place] == ' ') { ++place; continue; }

                float number = 0.f;
                const auto [end, error] = std::from_chars (text.data () + place, text.data () + text.size (), number);

                if (error != std::errc()) break;

                CHECK (number >= 0.f && number <= 16.f);

                ++count;
                place = std::size_t(end - text.data ());
            }

            const bool circle = kind == 'c' || kind == 'd' || kind == 'D', box = kind == 'r' || kind == 'b' || kind == 'B';

            if      (circle) CHECK (count == 3);
            else if (box)    CHECK (count == 4);
            else             CHECK (count >= 4 && count % 2 == 0 && count <= 40);

            while (place < text.size () && text[place] == ' ') ++place;
        }
    }
}

TEST (view_area_goes_to_the_screen_and_back)
{
    const View_Area area { { 100.f, 50.f }, { 800.f, 400.f } };

    CHECK (glm::distance (area.to_screen ({  0.f,  0.f }), glm::vec2(500.f, 250.f)) < 0.001f);
    CHECK (glm::distance (area.to_screen ({ -1.f,  1.f }), glm::vec2(100.f,  50.f)) < 0.001f);
    CHECK (glm::distance (area.to_unit   ({ 500.f, 250.f }), glm::vec2(0.5f)) < 0.001f);

    CHECK ( area.contains ({ 100.f,  50.f }));
    CHECK (!area.contains ({ 900.f, 100.f }));
    CHECK (!area.contains ({  99.f, 100.f }));
}

TEST (a_window_grows_with_the_scale_of_the_screen)
{
    CHECK (choose_window_size ({ 1280, 720 }, 1.25f, { 1920, 1000 }) == glm::ivec2(1600, 900));
    CHECK (choose_window_size ({ 1280, 720 }, 2.f,   { 3840, 2000 }) == glm::ivec2(2560, 1440));
}

TEST (a_window_that_does_not_fit_keeps_its_shape)
{
    CHECK (choose_window_size ({ 1600, 900 }, 1.25f, { 1920,  990 }) == glm::ivec2(1760,  990));
    CHECK (choose_window_size ({ 1600, 900 }, 1.f,   { 1200, 1000 }) == glm::ivec2(1200,  675));
}

TEST (a_window_at_100_percent_is_not_changed)
{
    CHECK (choose_window_size ({ 1280, 720 }, 1.f, { 1920, 1000 }) == glm::ivec2(1280, 720));
}

TEST (sun_angles_go_to_a_rotation_and_back)
{
    for (const float height : { -15.f, 0.f, 30.f, 48.f, 85.f })
    {
        for (const float direction : { -170.f, -35.f, 0.f, 35.f, 120.f })
        {
            const Sun_Angles angles = to_angles (to_rotation ({ height, direction }));

            CHECK (std::abs (angles.height    - height)    < 0.05f);
            CHECK (std::abs (angles.direction - direction) < 0.05f);
        }
    }

    // High means that its light goes down.
    CHECK ((to_rotation ({ 80.f, 0.f }) * glm::vec3(0.f, 0.f, -1.f)).y < -0.9f);
}

TEST (names_of_fields_become_labels)
{
    CHECK (to_label ("walk_speed")    == "Walk speed");
    CHECK (to_label ("Mesh_Renderer") == "Mesh renderer");
    CHECK (to_label ("name")          == "Name");
    CHECK (to_label ("")              == "");
}

TEST (the_look_of_an_entity_is_its_most_telling_component)
{
    Registry registry;

    const Entity entity = registry.create ();

    CHECK (look_of (registry, entity).icon == Icon::empty);

    registry.add< Box_Collider >(entity);
    CHECK (look_of (registry, entity).icon == Icon::collider);

    registry.add< Rigid_Body >(entity);
    CHECK (look_of (registry, entity).icon == Icon::body);

    registry.add< Light_Component >(entity);
    CHECK (look_of (registry, entity).icon == Icon::light);

    CHECK (name_of (registry, entity) == "Entity " + std::to_string (entity::index_of (entity)));

    registry.add< Name >(entity, "Lamp");
    CHECK (name_of (registry, entity) == "Lamp");
}

namespace
{
    /// The sizes of the toolbar with a text of `em` pixels.
    Toolbar_Fit fit (float width, float em) { return fit_toolbar (width, em, std::floor (em * 1.9f), std::floor (em * 0.25f)); }
}

TEST (everything_fits_in_a_wide_toolbar)
{
    const Toolbar_Fit wide = fit (1920.f, 16.f);

    CHECK (wide.play_text && wide.windows && wide.history && wide.options);
    CHECK (!wide.has_more ());
    CHECK (std::abs (wide.play_x + wide.group_width * 0.5f - 960.f) <= 1.f);
}

TEST (nothing_leaves_the_toolbar_at_200_percent)
{
    for (const float width : { 640.f, 800.f, 1280.f, 1600.f })
    {
        const Toolbar_Fit narrow = fit (width, 32.f);

        CHECK (narrow.right_x >= narrow.left_end);
        CHECK (narrow.play_x + narrow.group_width <= narrow.right_x);
    }
}

TEST (play_never_goes_over_the_tools)
{
    for (float width = 560.f; width < 2000.f; width += 7.f)
    {
        for (const float em : { 16.f, 24.f, 32.f })
        {
            const Toolbar_Fit any = fit (width, em);

            CHECK (any.play_x >= any.left_end);
            if (any.options) CHECK (any.play_x + any.group_width <= any.right_x);
        }
    }
}

TEST (the_tools_and_play_are_always_there)
{
    const Toolbar_Fit tiny = fit (100.f, 32.f);

    CHECK (!tiny.options && tiny.has_more ());
    CHECK (tiny.left_end > 0.f && tiny.play_width > 0.f && tiny.play_x >= tiny.left_end);
}
