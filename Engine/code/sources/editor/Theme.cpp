// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "editor/Theme.hpp"

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>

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

        //                                                     red            orange         yellow         green          teal           blue           violet         pink
        const std::array< glm::vec3, tint_count > vivid { hex (0xFF5C7A), hex (0xFF9F45), hex (0xFFD84D), hex (0x5EE08A), hex (0x35D9D0), hex (0x5AA9FF), hex (0xA987FF), hex (0xFF7AD0) };
        const std::array< glm::vec3, tint_count > inks  { hex (0xD62F55), hex (0xC75A00), hex (0x9A7400), hex (0x187A42), hex (0x00837F), hex (0x2468D6), hex (0x7443E0), hex (0xC42A92) };

    }

    glm::vec3 Theme::along_gradient (float place) const
    {
        const float scaled = std::clamp (place, 0.f, 1.f) * 2.f;

        return scaled < 1.f ? glm::mix (gradient[0], gradient[1], scaled) : glm::mix (gradient[1], gradient[2], scaled - 1.f);
    }

    bool Theme::is_light () const { return luminance (window) > 0.4f; }

    const std::vector< Theme > & get_themes ()
    {
        static const std::vector< Theme > themes
        {
            //           deep            window          raised          text            dim             accent          gradient
            { "Genesis", hex (0x0D0A1F), hex (0x18132F), hex (0x2C2552), hex (0xF3F0FF), hex (0xA9A1D2), hex (0x9B7BFF), { hex (0x4F2BE0), hex (0xD9308F), hex (0xFF9A3D) }, vivid },
            { "Lagoon",  hex (0x05151D), hex (0x0B2530), hex (0x174354), hex (0xEAFBFF), hex (0x8DB9C6), hex (0x1FD6C6), { hex (0x0A50C8), hex (0x0FB5B0), hex (0xA8E85C) }, vivid },
            { "Ember",   hex (0x190912), hex (0x28111D), hex (0x4A2134), hex (0xFFF1EC), hex (0xD0A0A6), hex (0xFF8152), { hex (0xA8175C), hex (0xF2552F), hex (0xFFC83A) }, vivid },
            { "Jungle",  hex (0x08150E), hex (0x112519), hex (0x23452F), hex (0xF0FFF2), hex (0x9BC4A5), hex (0x7FE05A), { hex (0x07604A), hex (0x6DBE3C), hex (0xFFDB5C) }, vivid },
            { "Candy",   hex (0xF0D5EF), hex (0xFFF8FD), hex (0xF4DFF4), hex (0x35184A), hex (0x79588A), hex (0xC9359A), { hex (0x7DB6FF), hex (0xFF8FD8), hex (0xFFC670) }, inks  },
            { "Studio",  hex (0x131417), hex (0x1E2025), hex (0x34373F), hex (0xF2F3F5), hex (0xA3A8B3), hex (0x5AA9FF), { hex (0x2A3140), hex (0x3A4A66), hex (0x5AA9FF) }, vivid },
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

}
