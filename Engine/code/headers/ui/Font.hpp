// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <glm/vec2.hpp>

namespace engine
{

    class Job_System;

    /// A TrueType font. Each character is turned into an image the first time it is used, and all
    /// of them are in one texture. The images keep the distance to the edge of the letter instead of
    /// its colour, so the text is sharp at any size and can have an outline.
    class Font
    {
    public:

        /// Of a character, in pixels at the size of `base_size`.
        struct Glyph
        {
            int       index   = 0;                  // in the file
            float     advance = 0.f;
            glm::vec2 offset  { 0.f };              // of the image, from the pen on the base line, with y downwards
            glm::vec2 size    { 0.f };              // of the image; 0 for a space
            glm::vec2 place   { 0.f };              // of the image in the texture
        };

        static constexpr float base_size   = 48.f;
        static constexpr int   border      = 8;     // pixels around the letter where the distance is known
        static constexpr int   atlas_width = 1024;

    private:

        struct File;
        struct Drawn;

        std::unique_ptr< File >               file;
        std::unordered_map< char32_t, Glyph > glyphs;
        std::vector< std::uint8_t >           atlas;
        glm::ivec2                            pen        { 0, 0 };
        int                                   row_height = 0;
        std::uint32_t                         texture_id = 0;
        bool                                  changed    = false;
        bool                                  prepared   = false;

        float unit    = 1.f;                        // from the units of the file to pixels
        float ascent  = 0.f;
        float descent = 0.f;
        float gap     = 0.f;

    public:

        /// Throws std::runtime_error if it is not a font.
        static std::shared_ptr< Font > from_file (const std::string & path);

        /// One of the fonts of the system, or null if there is none. It is read again in every call.
        static std::shared_ptr< Font > from_system ();

        explicit Font (std::vector< std::uint8_t > bytes, const std::string & name);
       ~Font ();

        Font (const Font & ) = delete;
        Font & operator = (const Font & ) = delete;

    public:

        const Glyph & get_glyph       (char32_t character);

        /// Draws the letters of the western languages, shared between threads, so that a text that
        /// appears in the middle of the game does not have to. Only the first time.
        void          prepare         (Job_System * jobs);

        /// What the space between two letters changes: less for "AV".
        float         get_kerning     (const Glyph & left, const Glyph & right) const;

        float         get_ascent      () const { return ascent; }
        float         get_line_height () const { return ascent - descent + gap; }
        int           get_atlas_height () const { return int(atlas.size ()) / atlas_width; }

        /// The texture with the characters that have been used, one byte per pixel.
        std::uint32_t get_texture     ();

    private:

        Drawn         draw            (char32_t character) const;
        const Glyph & keep            (char32_t character, const Drawn & drawn);
    };

    /// The characters of a UTF-8 text. What is not valid becomes U+FFFD.
    std::u32string from_utf8_text (std::string_view text);

    struct Text_Layout
    {
        struct Letter
        {
            glm::vec2 position;                     // from the corner of the text
            glm::vec2 size;
            glm::vec2 place;                        // in the texture, in pixels
            glm::vec2 place_size;
        };

        std::vector< Letter > letters;
        glm::vec2             size { 0.f };
    };

    /// `size` is the height of the font. With `width`, a line that does not fit goes on in the next
    /// one. `alignment` (0 to 1) is the one of the lines inside the text.
    Text_Layout lay_out_text (Font & font, std::string_view text, float size, float width = 0.f, float alignment = 0.f);

}
