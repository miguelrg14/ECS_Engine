// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "renderer/Texture.hpp"

#include <glad/glad.h>
#include <stb_image.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace engine
{

    namespace
    {

        // An extension in OpenGL 3.3 that every desktop driver has; GLAD was generated without it.
        constexpr GLenum texture_max_anisotropy     = 0x84FE;
        constexpr GLenum max_texture_max_anisotropy = 0x84FF;

        /// How many samples along a slanted surface the driver allows; 1 when it does not support them.
        float get_max_anisotropy ()
        {
            GLint count = 0;
            glGetIntegerv (GL_NUM_EXTENSIONS, &count);

            for (GLint i = 0; i < count; ++i)
            {
                const std::string_view name = reinterpret_cast< const char * >(glGetStringi (GL_EXTENSIONS, GLuint(i)));

                if (name != "GL_EXT_texture_filter_anisotropic" && name != "GL_ARB_texture_filter_anisotropic") continue;

                float most = 1.f;
                glGetFloatv (max_texture_max_anisotropy, &most);
                return std::min (most, 8.f);
            }

            return 1.f;
        }

        Image make_image (stbi_uc * pixels, int width, int height, const std::string & name)
        {
            if (!pixels) throw std::runtime_error ("Texture: cannot load '" + name + "': " + stbi_failure_reason ());

            return { width, height, std::shared_ptr< std::uint8_t >(pixels, stbi_image_free) };
        }

    }

    // Always 4 channels (RGBA), whatever the file holds. The flag of stb_image that turns the
    // rows over is one per thread.

    Image Image::from_file (const std::string & path, bool first_row_at_the_bottom)
    {
        // Image files store the top row first; OpenGL expects the bottom row first.
        stbi_set_flip_vertically_on_load_thread (first_row_at_the_bottom ? 1 : 0);

        int image_width = 0, image_height = 0, channels = 0;

        stbi_uc * loaded = stbi_load (path.c_str (), &image_width, &image_height, &channels, 4);

        return make_image (loaded, image_width, image_height, path);
    }

    Image Image::from_memory (const std::uint8_t * bytes, std::size_t size, const std::string & name)
    {
        stbi_set_flip_vertically_on_load_thread (0);

        int image_width = 0, image_height = 0, channels = 0;

        stbi_uc * loaded = stbi_load_from_memory (bytes, int(size), &image_width, &image_height, &channels, 4);

        return make_image (loaded, image_width, image_height, name);
    }

    std::shared_ptr< Texture > Texture::from_file (const std::string & path, Texture_Use use)
    {
        return std::make_shared< Texture >(Image::from_file (path), use);
    }

    std::shared_ptr< Texture > Texture::neutral (Texture_Use use)
    {
        static constexpr std::uint8_t white[] = { 255, 255, 255, 255 };
        static constexpr std::uint8_t flat [] = { 128, 128, 255, 255 };

        return std::make_shared< Texture >(1, 1, use == Texture_Use::normal ? flat : white, use);
    }

    std::shared_ptr< Texture > Texture::from_color (const glm::vec4 & color)
    {
        auto to_byte = [] (float value)
        {
            return std::uint8_t(std::lround (std::clamp (value, 0.f, 1.f) * 255.f));
        };

        const std::array< std::uint8_t, 4 > pixel { to_byte (color.r), to_byte (color.g), to_byte (color.b), to_byte (color.a) };

        return std::make_shared< Texture >(1, 1, pixel.data ());
    }

    Texture::Texture (int given_width, int given_height, const std::uint8_t * pixels, Texture_Use use)
    :
        width (given_width ),
        height(given_height)
    {
        glGenTextures (1, &texture_id);
        glBindTexture (GL_TEXTURE_2D, texture_id);

        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S,     GL_REPEAT);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T,     GL_REPEAT);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

        // Without this, a floor seen at a low angle turns into a blur.
        static const float anisotropy = get_max_anisotropy ();
        if (anisotropy > 1.f) glTexParameterf (GL_TEXTURE_2D, texture_max_anisotropy, anisotropy);

        // Rows of RGBA8 are always 4-byte aligned, but be explicit.
        glPixelStorei (GL_UNPACK_ALIGNMENT, 4);

        glTexImage2D (GL_TEXTURE_2D, 0, use == Texture_Use::color || use == Texture_Use::emission ? GL_SRGB8_ALPHA8 : GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        glGenerateMipmap (GL_TEXTURE_2D);

        glBindTexture (GL_TEXTURE_2D, 0);
    }

    Texture::~Texture ()
    {
        glDeleteTextures (1, &texture_id);
    }

    void Texture::take (Texture & other)
    {
        std::swap (texture_id, other.texture_id);
        std::swap (width,      other.width);
        std::swap (height,     other.height);
    }

    void Texture::bind (unsigned unit) const
    {
        glActiveTexture (GL_TEXTURE0 + unit);
        glBindTexture   (GL_TEXTURE_2D, texture_id);
    }

}
