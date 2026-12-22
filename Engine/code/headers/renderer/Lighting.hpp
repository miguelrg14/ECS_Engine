// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <vector>

#include <glm/vec3.hpp>

namespace engine
{

    // Colours are the ones seen in a colour picker (sRGB); the renderer converts them to
    // linear before computing light with them.

    struct Point_Light
    {
        glm::vec3 position  { 0.f, 5.f, 0.f };       // world space
        glm::vec3 color     { 1.f };
        float     intensity = 30.f;
        float     radius    = 25.f;                  // no light beyond it
    };

    /// A light so far away that its rays are parallel. It is the one that casts shadows.
    struct Sun_Light
    {
        glm::vec3 direction { 0.f, -1.f, 0.f };      // where the light goes
        glm::vec3 color     { 1.f };
        float     intensity = 0.f;                   // 0: no sun
    };

    struct Fog
    {
        bool      enabled   = true;
        float     start     = 25.f;                  // distance from the camera
        float     end       = 60.f;
        glm::vec3 color     { 0.75f, 0.80f, 0.88f };
    };

    /// Light that comes from everywhere, and how the image is exposed.
    struct Environment
    {
        glm::vec3 sky_color       { 0.62f, 0.74f, 0.92f };
        glm::vec3 ground_color    { 0.42f, 0.36f, 0.32f };
        float     ambient         = 0.55f;

        float     exposure        = 1.f;             // multiplies the light before tone mapping

        bool      shadows         = true;
        float     shadow_distance = 26.f;            // half the side of the area with shadows
    };

    struct Lighting
    {
        std::vector< Point_Light > lights;           // up to Renderer::max_lights
        Sun_Light                  sun;
        Fog                        fog;
        Environment                environment;
    };

}
