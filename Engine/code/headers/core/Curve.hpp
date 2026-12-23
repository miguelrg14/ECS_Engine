// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <cstddef>
#include <utility>
#include <vector>

namespace engine
{

    /// A value that changes from 0 to 1: along the life of a particle, a door that opens...
    class Curve
    {
    public:

        enum class Shape { smooth, straight, step, free };      // how it goes through a key

        struct Key
        {
            float time      = 0.f;
            float value     = 0.f;
            Shape shape     = Shape::smooth;
            float slope_in  = 0.f;                              // only kept with `free`
            float slope_out = 0.f;

            bool operator == (const Key & ) const = default;
        };

        static constexpr std::size_t most_keys   = 32;
        static constexpr float       nearest_key = 0.001f;      // two keys are never closer in time

    private:

        std::vector< Key > keys;

    public:

        Curve (float value = 1.f);                              // one key: the same all the time
        explicit Curve (std::vector< Key > keys);

        static Curve line (float start, float end);             // two `straight` keys

        float evaluate (float time) const;

        const std::vector< Key > & get_keys () const { return keys; }

        /// Keeps the times within 0 and 1, sorts, never leaves it empty and computes the slopes.
        void set_keys (std::vector< Key > keys);

        void set_ends (float start, float end);                 // values of the first and last key

        std::pair< float, float > get_range () const;           // lowest and highest, sampled

        bool operator == (const Curve & other) const { return keys == other.keys; }

    private:

        void compute_slopes ();
    };

    enum class Curve_Preset { constant, grow, shrink, soft, bell, count };

    /// A usual shape between those two values.
    Curve make_curve (Curve_Preset preset, float low, float high);

}
