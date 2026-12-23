// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <cstdint>

namespace engine
{

    /// Where the scene is drawn before it reaches the window: colours without an upper limit
    /// (16-bit floats) and several samples per pixel, resolved later into a texture.
    class Hdr_Target
    {
        std::uint32_t scene_buffer    = 0;      // multisampled
        std::uint32_t scene_color     = 0;
        std::uint32_t scene_depth     = 0;
        std::uint32_t resolved_buffer = 0;      // one sample, readable by a shader
        std::uint32_t resolved_color  = 0;

        int width  = 0;
        int height = 0;

    public:

        Hdr_Target () = default;
       ~Hdr_Target ();

        Hdr_Target (const Hdr_Target & ) = delete;
        Hdr_Target & operator = (const Hdr_Target & ) = delete;

        /// Does nothing when the size is the same as before.
        void resize  (int width, int height);

        /// Following draw calls go to this target.
        void bind    () const;

        /// Averages the samples, binds the result to a texture unit and returns the texture.
        std::uint32_t resolve (unsigned unit) const;

    private:

        void release ();
    };

    /// A texture that takes the place of the window: the editor shows the scene inside one of its own windows.
    class Color_Target
    {
        std::uint32_t buffer  = 0;
        std::uint32_t texture = 0;

        int width  = 0;
        int height = 0;

    public:

        Color_Target () = default;
       ~Color_Target ();

        Color_Target (const Color_Target & ) = delete;
        Color_Target & operator = (const Color_Target & ) = delete;

        /// Empties it, unless the size is the same as before.
        void resize (int width, int height);

        std::uint32_t get_buffer  () const { return buffer;  }
        std::uint32_t get_texture () const { return texture; }        // the first row is the one at the bottom
        int           get_width   () const { return width;   }
        int           get_height  () const { return height;  }
    };

    /// Depth of the scene seen from a light, to know what the light does not reach. It has several
    /// layers, each for one part of the scene.
    class Shadow_Map
    {
        std::uint32_t buffer  = 0;
        std::uint32_t texture = 0;
        int           size;
        int           layers;

    public:

        Shadow_Map (int size, int layers);
       ~Shadow_Map ();

        Shadow_Map (const Shadow_Map & ) = delete;
        Shadow_Map & operator = (const Shadow_Map & ) = delete;

        /// Following draw calls go to that layer, cleared.
        void bind         (int layer) const;
        void bind_texture (unsigned unit) const;

        int  get_size     () const { return size; }
    };

}
