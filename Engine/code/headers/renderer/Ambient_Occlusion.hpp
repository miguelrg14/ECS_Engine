// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "Shader.hpp"

#include <cstdint>

#include <glm/mat4x4.hpp>

namespace engine
{

    /// Darkens the corners and the contacts that light from the sky does not reach (SSAO). It
    /// only knows the depth of what is on screen, at half its resolution. The result has two
    /// numbers per pixel: visibility, and distance to the camera, so that lit.frag can enlarge
    /// it without crossing the edges of the objects.
    class Ambient_Occlusion
    {
        std::uint32_t empty_vao;
        std::uint32_t depth_buffer = 0;
        std::uint32_t depth        = 0;
        std::uint32_t buffers [2]  {};          // the raw result and the blurred one
        std::uint32_t textures[2]  {};

        int width  = 0;
        int height = 0;

        Shader occlusion_shader;
        Shader blur_shader;

    public:

        explicit Ambient_Occlusion (std::uint32_t empty_vao);
       ~Ambient_Occlusion ();

        Ambient_Occlusion (const Ambient_Occlusion & ) = delete;
        Ambient_Occlusion & operator = (const Ambient_Occlusion & ) = delete;

        /// Of the screen. Does nothing when the size is the same as before.
        void resize       (int screen_width, int screen_height);

        /// Following draw calls go to its depth map, cleared. Draw there every solid object.
        void begin_depth  () const;

        /// `radius`: how far, in units of the world, something can take light away.
        void compute      (const glm::mat4 & projection, float radius, float strength) const;

        void bind_texture (unsigned unit) const;

    private:

        void release ();
    };

}
