// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "Shader.hpp"

#include <cstdint>
#include <vector>

namespace engine
{

    /// The glow of very bright things, as in a lens. The image is made smaller several times
    /// and the sizes are added again from the smallest: a wide blur with few samples. There is no
    /// threshold: everything glows, and only what is much brighter than the rest is noticed.
    class Bloom
    {
        struct Level
        {
            std::uint32_t buffer;
            std::uint32_t texture;
            int           width;
            int           height;
        };

        std::uint32_t        empty_vao;
        std::vector< Level > levels;            // half the screen, a quarter...
        int                  screen_width  = 0;
        int                  screen_height = 0;

        Shader shrink_shader;
        Shader grow_shader;

    public:

        explicit Bloom (std::uint32_t empty_vao);
       ~Bloom ();

        Bloom (const Bloom & ) = delete;
        Bloom & operator = (const Bloom & ) = delete;

        /// Does nothing when the size is the same as before.
        void resize  (int width, int height);

        /// Blurs that texture and binds the result to a texture unit.
        void compute (std::uint32_t scene, unsigned unit) const;

    private:

        void release ();
    };

}
