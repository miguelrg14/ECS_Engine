// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <array>
#include <cstdint>
#include <string>

namespace engine
{

    /// Groups of colliders, and which ones touch each other. All of them do at the start.
    /// They belong to the project, and a collider says which one it is in.
    class Collision_Layers
    {
    public:

        static constexpr int count = 16;

        /// Empty: not in use. The first one always has a name.
        std::array< std::string, count > names { "Default" };

    private:

        std::array< std::uint16_t, count > masks;

    public:

        Collision_Layers () { masks.fill (0xFFFF); }

        bool collide (int a, int b) const { return (masks[slot (a)] >> slot (b)) & 1; }

        void set_collide (int a, int b, bool value)
        {
            const auto change = [&] (int from, int to)
            {
                const auto bit = std::uint16_t(1u << slot (to));
                if (value) masks[slot (from)] |= bit; else masks[slot (from)] &= std::uint16_t(~bit);
            };

            change (a, b);
            change (b, a);
        }

        /// One bit for each layer that this one touches.
        std::uint16_t mask_of (int layer) const { return masks[slot (layer)]; }

        /// -1 if there is none with that name.
        int find (const std::string & name) const
        {
            for (int i = 0; i < count; ++i) if (!name.empty () && names[std::size_t(i)] == name) return i;
            return -1;
        }

        bool operator == (const Collision_Layers & ) const = default;

    private:

        /// A number that is not a layer counts as the first one.
        static std::size_t slot (int layer) { return layer >= 0 && layer < count ? std::size_t(layer) : 0; }
    };

}
