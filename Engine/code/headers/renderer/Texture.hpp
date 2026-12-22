// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

#include <glm/vec4.hpp>

namespace engine
{

    /// Pixels in memory, RGBA8. Reading one does not touch OpenGL: any thread can do it.
    struct Image
    {
        int                              width  = 0;
        int                              height = 0;
        std::shared_ptr< std::uint8_t >  pixels;

        /// Throw std::runtime_error if it cannot be read.
        static Image from_file   (const std::string & path, bool first_row_at_the_bottom = true);
        static Image from_memory (const std::uint8_t * bytes, std::size_t size, const std::string & name);
    };

    /// 2D RGBA texture with mipmaps and repeat wrapping. Its colours are sRGB, as in any
    /// image file: the GPU gives them to the shaders already in linear.
    class Texture
    {
        std::uint32_t texture_id = 0;
        int           width      = 0;
        int           height     = 0;

    public:

        /// Loads PNG, JPG, TGA or BMP. Throws std::runtime_error if the file cannot be read.
        static std::shared_ptr< Texture > from_file (const std::string & path, bool first_row_at_the_bottom = true);

        /// The same from a file already in memory; `name` is only for the errors. Rows are not
        /// turned over: it is what glTF expects.
        static std::shared_ptr< Texture > from_memory (const std::uint8_t * bytes, std::size_t size, const std::string & name);

        /// 1x1 texture of a single colour (components 0..1).
        static std::shared_ptr< Texture > from_color (const glm::vec4 & color);

        /// pixels: width * height RGBA8 values, first row at the bottom (OpenGL convention).
        Texture (int width, int height, const std::uint8_t * pixels);
        explicit Texture (const Image & image) : Texture (image.width, image.height, image.pixels.get ()) {}
       ~Texture ();

        Texture (const Texture & ) = delete;
        Texture & operator = (const Texture & ) = delete;

    public:

        void bind (unsigned unit = 0) const;

        /// Takes the image of another texture. Whoever has a pointer to this one sees the new image.
        void take (Texture & other);

        int           get_width  () const { return width;      }
        int           get_height () const { return height;     }
        std::uint32_t get_id     () const { return texture_id; }
    };

}
