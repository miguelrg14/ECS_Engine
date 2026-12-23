// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Test_Framework.hpp"

// Private parts of the editor.
#include "../../Engine/code/sources/editor/Look.hpp"
#include "../../Engine/code/sources/editor/World_View.hpp"

#include <components.hpp>
#include <core/Window.hpp>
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
    }
}

TEST (menus_can_be_read_over_the_gradient)
{
    // They are at the left end, and the name of the scene at the right one.

    for (const Theme & theme : get_themes ())
    {
        const glm::vec3 front = choose_text_color (theme.gradient[0]);

        for (const float place : { 0.f, 0.05f, 0.1f, 0.15f, 0.2f }) CHECK (compute_contrast (front, theme.along_gradient (place)) >= 4.5f);

        CHECK (compute_contrast (choose_text_color (theme.gradient[2]), theme.along_gradient (0.97f)) >= 4.5f);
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
        CHECK (glm::distance (theme.along_gradient (1.f), theme.gradient[2]) < 0.001f);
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
