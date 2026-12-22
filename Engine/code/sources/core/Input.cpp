// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "core/Input.hpp"

#include <glm/geometric.hpp>

#include <algorithm>

namespace engine
{

    glm::vec2 apply_dead_zone (glm::vec2 stick, float dead_zone)
    {
        const float length = glm::length (stick);

        if (length <= dead_zone) return glm::vec2(0.f);

        return stick / length * std::min ((length - dead_zone) / (1.f - dead_zone), 1.f);
    }

    glm::vec2 Input::get_stick (Stick stick) const
    {
        const int x = stick == Stick::left ? SDL_CONTROLLER_AXIS_LEFTX : SDL_CONTROLLER_AXIS_RIGHTX;

        // SDL measures y downwards.
        return apply_dead_zone ({ pad_axes[std::size_t(x)], -pad_axes[std::size_t(x) + 1] }, 0.2f);
    }

}
