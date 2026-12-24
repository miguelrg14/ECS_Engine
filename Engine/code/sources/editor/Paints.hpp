// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "editor/Theme.hpp"
#include "renderer/Shader.hpp"

#include <cstdint>
#include <string>
#include <unordered_map>

namespace engine
{

    /// Pictures made with the gradient of a theme: a strip with its colours and liquid paint. Each one is
    /// drawn once for its size, kept while it is used, and is an OpenGL texture.
    class Paints
    {
        struct Picture
        {
            std::uint32_t texture = 0;
            unsigned      used    = 0;          // frame
            float         time    = 0.f;        // of what is drawn
        };

        using Pictures = std::unordered_map< std::string, Picture >;

        Shader        shader;
        std::uint32_t framebuffer = 0;
        std::uint32_t empty_vao   = 0;
        unsigned      frame       = 1;

        Pictures ramps;
        Pictures paints;

    public:

        Paints ();
       ~Paints ();

        Paints (const Paints & ) = delete;
        Paints & operator = (const Paints & ) = delete;

        /// Deletes what has not been used for a while.
        void begin_frame ();

        /// 256 x 1, the left end of the gradient first. With less than 1, that much of it over the
        /// buttons of the theme, as under the number of a slider.
        std::uint32_t ramp (const Theme & theme, float amount = 1.f);

        /// Of that exact size in pixels, with the first row at the bottom; 0 if it has no size. The
        /// same picture is drawn again when `time` changes.
        std::uint32_t paint (const Theme & theme, int width, int height, float zoom, float time = 0.f);

    private:

        void draw (const Picture & picture, std::uint32_t colors, int width, int height, float zoom);
    };

}
