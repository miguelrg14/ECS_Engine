// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "core/Gradient.hpp"

#include "core/Color.hpp"

#include <glm/common.hpp>

#include <algorithm>
#include <cmath>

namespace engine
{

    namespace
    {

        /// Sorted by place, within 0 and 1, and with one stop at least.
        template< typename Stop >
        void tidy (std::vector< Stop > & stops)
        {
            if (stops.empty ()) stops.emplace_back ();

            for (Stop & stop : stops) stop.place = std::isfinite (stop.place) ? std::clamp (stop.place, 0.f, 1.f) : 0.f;

            std::ranges::stable_sort (stops, {}, &Stop::place);

            if (stops.size () > Gradient::most_stops) stops.resize (Gradient::most_stops);
        }

        /// The stop after `place` and how far between the one before and it. Both are the same at the ends.
        template< typename Stop >
        std::pair< std::size_t, float > find_part (const std::vector< Stop > & stops, float place)
        {
            if (place <= stops.front ().place) return { 0, 1.f };
            if (place >= stops.back  ().place) return { stops.size () - 1, 1.f };

            const auto        next  = std::ranges::upper_bound (stops, place, {}, &Stop::place);
            const std::size_t index = std::size_t(next - stops.begin ());

            return { index, (place - stops[index - 1].place) / (stops[index].place - stops[index - 1].place) };
        }

    }

    Gradient::Gradient ()
    {
        set ({ { 0.f, glm::vec3(1.f) } }, { { 0.f, 1.f } });
    }

    Gradient::Gradient (std::vector< Color_Stop > given_colors, std::vector< Opacity_Stop > given_opacities)
    {
        set (std::move(given_colors), std::move(given_opacities));
    }

    void Gradient::set (std::vector< Color_Stop > given_colors, std::vector< Opacity_Stop > given_opacities)
    {
        colors    = std::move(given_colors);
        opacities = std::move(given_opacities);

        tidy (colors);
        tidy (opacities);

        lights.clear ();
        for (const Color_Stop & stop : colors) lights.push_back (to_linear (stop.color));
    }

    glm::vec4 Gradient::evaluate (float place) const
    {
        const auto [color,   color_part  ] = find_part (colors,    place);
        const auto [opacity, opacity_part] = find_part (opacities, place);

        const std::size_t color_before   = color   > 0 ? color   - 1 : 0;
        const std::size_t opacity_before = opacity > 0 ? opacity - 1 : 0;

        return glm::vec4(glm::mix (lights[color_before], lights[color], color_part),
                         glm::mix (opacities[opacity_before].opacity, opacities[opacity].opacity, opacity_part));
    }

    void Gradient::set_end_colors (const glm::vec3 & start, const glm::vec3 & end)
    {
        std::vector< Color_Stop > changed = colors;

        // One stop cannot have two colours.
        if (changed.size () == 1 && start != end) changed = { { 0.f, start }, { 1.f, end } };

        changed.front ().color = start;
        changed.back  ().color = end;

        set (std::move(changed), opacities);
    }

    Gradient make_gradient (Gradient_Preset preset)
    {
        switch (preset)
        {
            case Gradient_Preset::fire:
                return Gradient ({ { 0.f, { 1.f, 0.95f, 0.6f } }, { 0.3f, { 1.f, 0.6f, 0.1f } }, { 0.7f, { 0.9f, 0.2f, 0.05f } }, { 1.f, { 0.25f, 0.05f, 0.05f } } },
                                 { { 0.f, 1.f }, { 0.7f, 0.9f }, { 1.f, 0.f } });

            case Gradient_Preset::smoke:
                return Gradient ({ { 0.f, { 0.35f, 0.33f, 0.35f } }, { 1.f, { 0.7f, 0.7f, 0.72f } } },
                                 { { 0.f, 0.f }, { 0.2f, 0.6f }, { 1.f, 0.f } });

            case Gradient_Preset::ice:
                return Gradient ({ { 0.f, { 1.f, 1.f, 1.f } }, { 0.4f, { 0.5f, 0.9f, 1.f } }, { 1.f, { 0.15f, 0.35f, 0.95f } } },
                                 { { 0.f, 1.f }, { 1.f, 0.f } });

            case Gradient_Preset::magic:
                return Gradient ({ { 0.f, { 1.f, 0.45f, 0.85f } }, { 0.5f, { 0.6f, 0.35f, 1.f } }, { 1.f, { 0.2f, 0.9f, 0.9f } } },
                                 { { 0.f, 0.f }, { 0.1f, 1.f }, { 1.f, 0.f } });

            default:
                return Gradient ({ { 0.f, glm::vec3(1.f) } }, { { 0.f, 1.f }, { 1.f, 0.f } });
        }
    }

}
