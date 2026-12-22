// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Test_Framework.hpp"

#include <renderer/Frustum.hpp>
#include <renderer/Renderer.hpp>
#include <renderer/Sky.hpp>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/vector_relational.hpp>

#include <cmath>
#include <utility>

using namespace engine;

namespace
{

    const Bounds unit_box { glm::vec3(-0.5f), glm::vec3(0.5f) };

    /// Camera at the origin looking down -Z, 90 degrees, 1 to 100 units.
    const Frustum frustum { glm::perspective (glm::radians (90.f), 1.f, 1.f, 100.f) };

    bool sees_at (const glm::vec3 & position, float scale = 1.f)
    {
        return frustum.sees (unit_box, glm::scale (glm::translate (glm::mat4(1.f), position), glm::vec3(scale)));
    }

}

TEST (frustum_sees_what_is_in_front)
{
    CHECK ( sees_at ({  0.f, 0.f,  -10.f }));
    CHECK (!sees_at ({  0.f, 0.f,   10.f }));       // behind
    CHECK (!sees_at ({  0.f, 0.f, -120.f }));       // past the far plane
    CHECK (!sees_at ({ 20.f, 0.f,  -10.f }));       // to the right
    CHECK (!sees_at ({ 0.f, -20.f, -10.f }));       // below
}

TEST (frustum_keeps_boxes_that_cross_a_plane)
{
    CHECK ( sees_at ({ 10.3f, 0.f, -10.f }));
    CHECK (!sees_at ({ 11.5f, 0.f, -10.f }));
    CHECK ( sees_at ({ 11.5f, 0.f, -10.f }, 4.f));  // a bigger one reaches inside
    CHECK ( sees_at ({ 0.f, 0.f, 0.f }, 500.f));    // the camera is inside
}

TEST (frustum_follows_the_rotation_of_the_box)
{
    // A long bar beside the view: pointing along Z it stays outside, turned across it enters.
    const glm::mat4 place = glm::translate (glm::mat4(1.f), glm::vec3(15.f, 0.f, -10.f));
    const glm::vec3 bar { 0.2f, 0.2f, 14.f };

    CHECK (!frustum.sees (unit_box, glm::scale (place, glm::vec3(0.2f, 0.2f, 2.f))));
    CHECK ( frustum.sees (unit_box, glm::scale (glm::rotate (place, glm::radians (90.f), glm::vec3(0.f, 1.f, 0.f)), bar)));
}

TEST (frustum_encloses_only_what_does_not_cross_its_sides)
{
    const auto encloses = [] (const glm::vec3 & position, float scale)
    {
        return frustum.encloses (unit_box, glm::scale (glm::translate (glm::mat4(1.f), position), glm::vec3(scale)));
    };

    CHECK ( encloses ({ 0.f, 0.f, -10.f }, 1.f));
    CHECK (!encloses ({ 10.f, 0.f, -10.f }, 1.f));          // seen, but only half of it
    CHECK (!encloses ({ 0.f, 0.f, -10.f }, 30.f));
    CHECK ( encloses ({ 0.f, 0.f, -150.f }, 1.f));         // past the far plane: depth does not count
}

TEST (shadow_projection_covers_the_area_and_what_is_above)
{
    const glm::mat4 matrix = compute_shadow_projection (glm::vec3(1.f, -2.f, 0.5f), glm::vec3(10.f, 0.f, -5.f), 20.f, 2048);

    const auto inside = [&matrix] (const glm::vec3 & point)
    {
        const glm::vec3 clip = glm::vec3(matrix * glm::vec4(point, 1.f));
        return glm::all (glm::lessThanEqual (glm::abs (clip), glm::vec3(1.f)));
    };

    CHECK ( inside ({ 10.f, 0.f, -5.f }));
    CHECK ( inside ({ 20.f, 0.f,  0.f }));
    CHECK (!inside ({ 60.f, 0.f, -5.f }));
    CHECK ( inside (glm::vec3(10.f, 0.f, -5.f) - glm::normalize (glm::vec3(1.f, -2.f, 0.5f)) * 50.f));     // towards the sun
}

TEST (shadow_projection_moves_in_whole_texels)
{
    const glm::vec3 sun (0.3f, -1.f, 0.2f);

    // Where a fixed point of the world falls, in texels, with two positions of the camera.
    const auto texels = [&sun] (const glm::vec3 & center)
    {
        return glm::vec2(compute_shadow_projection (sun, center, 25.f, 2048) * glm::vec4(1.f, 0.f, 2.f, 1.f)) * 1024.f;
    };

    const glm::vec2 moved = texels ({ 3.123f, 0.f, 1.777f }) - texels ({ 0.f, 0.f, 0.f });

    CHECK (glm::length (moved) > 10.f);
    CHECK (glm::length (moved - glm::round (moved)) < 0.05f);
}

TEST (cascades_grow_and_end_at_the_distance_asked_for)
{
    const auto ends = compute_cascade_ends (0.5f, 70.f);

    CHECK (std::abs (ends.back () - 70.f) < 0.001f);
    CHECK (ends[0] > 0.5f);

    for (std::size_t i = 1; i < ends.size (); ++i) CHECK (ends[i] > ends[i - 1]);

    CHECK (ends[1] - ends[0] < ends[3] - ends[2]);          // the near ones are shorter
}

TEST (view_sphere_contains_the_slice_of_the_view)
{
    const glm::mat4 view       = glm::lookAt (glm::vec3(3.f, 5.f, -2.f), glm::vec3(10.f, 0.f, 7.f), glm::vec3(0.f, 1.f, 0.f));
    const glm::mat4 projection = glm::perspective (glm::radians (60.f), 16.f / 9.f, 0.1f, 200.f);

    for (const auto & [from, to] : { std::pair (0.f, 8.f), std::pair (8.f, 20.f), std::pair (40.f, 70.f) })
    {
        const Sphere sphere = compute_view_sphere (view, projection, from, to);

        for (const float distance : { from, to })
        {
            for (const glm::vec2 & corner : { glm::vec2(-1.f, -1.f), glm::vec2(1.f, -1.f), glm::vec2(-1.f, 1.f), glm::vec2(1.f, 1.f) })
            {
                const glm::vec4 seen  { corner.x / projection[0][0] * distance, corner.y / projection[1][1] * distance, -distance, 1.f };
                const glm::vec3 world { glm::inverse (view) * seen };

                CHECK (glm::distance (world, sphere.center) <= sphere.radius * 1.001f);
            }
        }
    }
}

TEST (view_sphere_keeps_its_size_when_the_camera_turns)
{
    const glm::mat4 projection = glm::perspective (glm::radians (60.f), 16.f / 9.f, 0.1f, 200.f);

    const float ahead  = compute_view_sphere (glm::mat4(1.f), projection, 5.f, 15.f).radius;
    const float turned = compute_view_sphere (glm::rotate (glm::mat4(1.f), 1.f, glm::vec3(0.3f, 1.f, 0.f)), projection, 5.f, 15.f).radius;

    CHECK (ahead == turned);                                // or the shadows would shimmer
}

TEST (sunlight_is_white_at_midday_and_orange_at_sunset)
{
    const auto at_elevation = [] (float degrees)
    {
        return sun_light_through_air (glm::vec3(std::cos (glm::radians (degrees)), -std::sin (glm::radians (degrees)), 0.f));
    };

    CHECK (glm::distance (at_elevation (90.f), glm::vec3(1.f)) < 0.001f);

    const glm::vec3 sunset = at_elevation (4.f);

    CHECK (sunset.r > sunset.g && sunset.g > sunset.b);
    CHECK (sunset.r < at_elevation (45.f).r);
    CHECK (at_elevation (-5.f) == glm::vec3(0.f));          // it has set
}
