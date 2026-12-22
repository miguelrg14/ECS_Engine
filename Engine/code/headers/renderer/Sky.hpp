// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "Shader.hpp"

#include <cstdint>
#include <optional>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

namespace engine
{

    /// The sky, and the light that comes from it. It is drawn into a cube map only when something
    /// changes; two more cube maps are computed from it, with what a surface needs to know:
    ///
    /// - irradiance:  the light that reaches a matte surface facing each direction.
    /// - reflections: what a surface reflects, more blurred in each mipmap as roughness grows.
    class Sky
    {
    public:

        static constexpr int reflection_levels = 6;             // same number as in lit.frag

        struct Settings
        {
            bool      physical      = true;                     // false: only the two colours
            glm::vec3 sun_direction { 0.f, -1.f, 0.f };         // where its light goes, normalized
            glm::vec3 sun_light     { 0.f };                    // that reaches the ground at midday
            glm::vec3 sky_color     { 0.f };                    // linear; used when it is not physical
            glm::vec3 ground_color  { 0.f };                    // linear
            float     brightness    = 1.f;

            bool operator == (const Settings & ) const = default;
        };

    private:

        std::uint32_t empty_vao;
        std::uint32_t buffer      = 0;
        std::uint32_t sky_map     = 0;
        std::uint32_t irradiance  = 0;
        std::uint32_t reflections = 0;

        Shader sky_shader;
        Shader irradiance_shader;
        Shader reflection_shader;
        Shader background_shader;

        std::optional< Settings > current;

    public:

        explicit Sky (std::uint32_t empty_vao);
       ~Sky ();

        Sky (const Sky & ) = delete;
        Sky & operator = (const Sky & ) = delete;

        /// Draws the cube maps again if the settings are not the ones they have. Changes the bound framebuffer.
        bool update (const Settings & settings);

        /// Fills what no object covers. `fog_over_ground` hides the ground of the sky behind the fog.
        void draw_background (const glm::mat4 & view, const glm::mat4 & projection, bool fog_over_ground) const;

        void bind   (unsigned sky_unit, unsigned irradiance_unit, unsigned reflections_unit) const;

    private:

        void draw_faces (const Shader & shader, std::uint32_t cube_map, int level, int size) const;
    };

    /// How much of the sun's light is left after crossing the air, per colour. White when it is right
    /// above, orange near the horizon, nothing below it. `direction`: where the light goes.
    glm::vec3 sun_light_through_air (const glm::vec3 & direction);

}
