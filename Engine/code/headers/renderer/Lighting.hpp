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
        glm::vec3 color     { 0.75f, 0.80f, 0.88f }; // not used with a physical sky: the fog has its colour
    };

    /// Light that comes from everywhere, shadows and how the image is developed.
    struct Environment
    {
        bool      physical_sky    = true;            // the air scatters the sun; it needs a sun
        float     sky_brightness  = 1.6f;
        glm::vec3 sky_color       { 0.47f, 0.56f, 0.70f };      // without a physical sky
        glm::vec3 ground_color    { 0.32f, 0.27f, 0.24f };
        float     ambient         = 1.f;             // multiplies the light of the sky, not its image

        float     exposure        = 1.f;             // multiplies the light before tone mapping
        float     bloom           = 0.05f;           // part of the image that turns into glow

        bool      shadows         = true;
        float     shadow_distance = 70.f;            // from the camera
        bool      show_cascades   = false;           // tints each shadow map, to see where they end

        bool      occlusion          = true;         // darker corners and contacts
        float     occlusion_radius   = 0.7f;
        float     occlusion_strength = 1.4f;
    };

    struct Lighting
    {
        std::vector< Point_Light > lights;           // up to Renderer::max_lights
        Sun_Light                  sun;
        Fog                        fog;
        Environment                environment;
    };

}
