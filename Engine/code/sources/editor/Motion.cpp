// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "editor/Motion.hpp"

#include <cmath>

namespace engine
{

    float approach (float value, float goal, float delta_time, float speed)
    {
        const float left = (value - goal) * std::exp (-speed * delta_time);

        // It arrives: without this it would get nearer for ever.
        return std::abs (left) < 0.001f ? goal : goal + left;
    }

    float Pulses::get (std::uint64_t what) const
    {
        const auto found = ages.find (what);

        return found == ages.end () ? 0.f : 1.f - found->second / life;
    }

    void Pulses::update (float delta_time)
    {
        std::erase_if (ages, [delta_time] (auto & entry) { return (entry.second += delta_time) >= life; });
    }

}
