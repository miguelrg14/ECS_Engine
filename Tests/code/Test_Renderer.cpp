// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Test_Framework.hpp"

#include <renderer/Frustum.hpp>

#include <glm/gtc/matrix_transform.hpp>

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
