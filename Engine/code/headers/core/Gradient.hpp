// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <cstddef>
#include <vector>

#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

namespace engine
{

    /// Colours as in a picker, mixed as light. Opacity has stops of its own.
    class Gradient
    {
    public:

        struct Color_Stop
        {
            float     place = 0.f;
            glm::vec3 color { 1.f };

            bool operator == (const Color_Stop & ) const = default;
        };

        struct Opacity_Stop
        {
            float place   = 0.f;
            float opacity = 1.f;

            bool operator == (const Opacity_Stop & ) const = default;
        };

        static constexpr std::size_t most_stops = 16;

    private:

        std::vector< Color_Stop   > colors;
        std::vector< Opacity_Stop > opacities;
        std::vector< glm::vec3    > lights;                     // the colours in linear space, ready to mix

    public:

        Gradient ();                                            // white, opaque
        Gradient (std::vector< Color_Stop > colors, std::vector< Opacity_Stop > opacities);

        glm::vec4 evaluate (float place) const;                 // linear colour, not multiplied; opacity in w

        const std::vector< Color_Stop   > & get_colors    () const { return colors;    }
        const std::vector< Opacity_Stop > & get_opacities () const { return opacities; }

        /// Keeps the places within 0 and 1, sorts them and never leaves a list empty.
        void set (std::vector< Color_Stop > colors, std::vector< Opacity_Stop > opacities);

        void set_end_colors (const glm::vec3 & start, const glm::vec3 & end);

        bool operator == (const Gradient & other) const { return colors == other.colors && opacities == other.opacities; }
    };

    enum class Gradient_Preset { fire, smoke, ice, magic, white_fade, count };

    Gradient make_gradient (Gradient_Preset preset);

}
