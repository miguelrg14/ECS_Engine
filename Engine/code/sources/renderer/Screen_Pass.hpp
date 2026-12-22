// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <cstdint>

namespace engine
{

    // Shared by the effects that draw the whole screen (sky, ambient occlusion, bloom, tone mapping).

    /// One triangle that covers the screen, without vertices in memory: (0,0) (2,0) (0,2).
    /// Gives `uv` to the fragment shader. Its depth is the farthest one.
    extern const char * const screen_vertex_shader;

    /// `empty_vao` is any vertex array: core OpenGL does not draw without one.
    void          draw_screen_triangle  (std::uint32_t empty_vao);

    /// Texture to draw into: linear filter, no mipmaps, nothing repeats at the edges.
    std::uint32_t create_target_texture (unsigned internal_format, int width, int height);

    /// Throws std::runtime_error if the bound framebuffer cannot be drawn to.
    void          check_framebuffer     (const char * name);

}
