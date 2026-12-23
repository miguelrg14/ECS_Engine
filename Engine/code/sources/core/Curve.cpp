// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "core/Curve.hpp"

#include <algorithm>
#include <cmath>

namespace engine
{

    namespace
    {

        float finite_or_zero (float value) { return std::isfinite (value) ? value : 0.f; }

    }

    Curve::Curve (float value)
    {
        set_keys ({ { 0.f, value } });
    }

    Curve::Curve (std::vector< Key > given_keys)
    {
        set_keys (std::move(given_keys));
    }

    Curve Curve::line (float start, float end)
    {
        return Curve ({ { 0.f, start, Shape::straight }, { 1.f, end, Shape::straight } });
    }

    void Curve::set_keys (std::vector< Key > given_keys)
    {
        keys = std::move(given_keys);

        if (keys.empty ()) keys.push_back ({ 0.f, 0.f });

        for (Key & key : keys)
        {
            key.time      = std::clamp (finite_or_zero (key.time), 0.f, 1.f);
            key.value     = finite_or_zero (key.value);
            key.slope_in  = finite_or_zero (key.slope_in);
            key.slope_out = finite_or_zero (key.slope_out);
        }

        std::ranges::stable_sort (keys, {}, &Key::time);

        if (keys.size () > most_keys) keys.resize (most_keys);

        // Apart from each other: forwards first, then back from the end if they were pushed past it.
        for (std::size_t i = 1; i < keys.size (); ++i) keys[i].time = std::max (keys[i].time, keys[i - 1].time + nearest_key);

        for (std::size_t i = keys.size (); i-- > 0;)
        {
            const float limit = i + 1 < keys.size () ? keys[i + 1].time - nearest_key : 1.f;
            keys[i].time = std::min (keys[i].time, limit);
        }

        compute_slopes ();
    }

    void Curve::compute_slopes ()
    {
        const std::size_t count = keys.size ();

        const auto slope_of = [this] (std::size_t first)
        {
            return (keys[first + 1].value - keys[first].value) / (keys[first + 1].time - keys[first].time);
        };

        for (std::size_t i = 0; i < count; ++i)
        {
            Key & key = keys[i];

            if (key.shape == Shape::free) continue;

            // A side without a segment, or after a step, takes the slope of the other one.
            const bool  has_before = i > 0 && keys[i - 1].shape != Shape::step;
            const bool  has_after  = i + 1 < count;
            const float before     = i > 0     ? slope_of (i - 1) : has_after ? slope_of (i) : 0.f;
            const float after      = has_after ? slope_of (i)     : before;

            if (key.shape != Shape::smooth)
            {
                key.slope_in  = before;
                key.slope_out = after;
                continue;
            }

            float slope = has_before && has_after ? 0.f : has_after ? after : before;

            // The harmonic mean is never more than twice the smaller one, so it does not go beyond the keys.
            if (has_before && has_after && before * after > 0.f) slope = 2.f * before * after / (before + after);

            key.slope_in = key.slope_out = slope;
        }
    }

    float Curve::evaluate (float time) const
    {
        if (time <= keys.front ().time) return keys.front ().value;
        if (time >= keys.back  ().time) return keys.back  ().value;

        const auto next = std::ranges::upper_bound (keys, time, {}, &Key::time);
        const Key & b = *next, & a = *(next - 1);

        if (a.shape == Shape::step) return a.value;

        const float length = b.time - a.time;
        const float u      = (time - a.time) / length;
        const float u2     = u * u, u3 = u2 * u;

        return ( 2.f * u3 - 3.f * u2 + 1.f) * a.value
             + (       u3 - 2.f * u2 + u  ) * length * a.slope_out
             + (-2.f * u3 + 3.f * u2      ) * b.value
             + (       u3 -       u2      ) * length * b.slope_in;
    }

    void Curve::set_ends (float start, float end)
    {
        // One key cannot have two values.
        if (keys.size () == 1 && start != end) { *this = line (start, end); return; }

        std::vector< Key > changed = keys;

        changed.front ().value = start;
        changed.back  ().value = end;

        set_keys (std::move(changed));
    }

    std::pair< float, float > Curve::get_range () const
    {
        float low = keys.front ().value, high = low;

        const auto include = [&] (float value) { low = std::min (low, value); high = std::max (high, value); };

        for (const Key & key : keys) include (key.value);

        for (int i = 0; i <= 64; ++i) include (evaluate (float(i) / 64.f));

        return { low, high };
    }

    Curve make_curve (Curve_Preset preset, float low, float high)
    {
        using Shape = Curve::Shape;

        switch (preset)
        {
            case Curve_Preset::grow:   return Curve::line (low, high);
            case Curve_Preset::shrink: return Curve::line (high, low);
            case Curve_Preset::soft:   return Curve ({ { 0.f, high, Shape::free }, { 1.f, low, Shape::free } });
            case Curve_Preset::bell:   return Curve ({ { 0.f, low }, { 0.5f, high }, { 1.f, low } });
            default:                   return Curve (high);
        }
    }

}
