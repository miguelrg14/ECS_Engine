// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "ui/Font.hpp"

#include "core/Job_System.hpp"
#include "core/Log.hpp"

#include <glad/glad.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <utility>

// The copy that comes with Dear ImGui, private to this file.

#if defined(_MSC_VER)
    #pragma warning (push, 0)
    #pragma warning (disable: 4505)
#endif

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include <imstb_truetype.h>

#if defined(_MSC_VER)
    #pragma warning (pop)
#endif

namespace engine
{

    struct Font::File
    {
        std::vector< std::uint8_t > bytes;
        stbtt_fontinfo              info {};
    };

    struct Font::Drawn
    {
        Glyph                       glyph;
        std::vector< std::uint8_t > pixels;
    };

    std::shared_ptr< Font > Font::from_file (const std::string & path)
    {
        std::ifstream file (path, std::ios::binary);

        if (!file) throw std::runtime_error ("Font: cannot open '" + path + "'");

        return std::make_shared< Font >(std::vector< std::uint8_t >(std::istreambuf_iterator< char >(file), {}), path);
    }

    std::shared_ptr< Font > Font::from_system ()
    {
        std::string folder = "C:/Windows";

        #if defined(_MSC_VER)
            char * value = nullptr; std::size_t length = 0;
            if (_dupenv_s (&value, &length, "WINDIR") == 0 && value) folder = value;
            std::free (value);
        #endif

        for (const char * name : { "seguisb.ttf", "segoeui.ttf", "arial.ttf" })
        {
            try                             { return from_file (folder + "/Fonts/" + name); }
            catch (const std::exception & ) {}
        }

        log_warning ("Font: the system has none of the usual fonts; texts without a font are not drawn");
        return nullptr;
    }

    Font::Font (std::vector< std::uint8_t > bytes, const std::string & name)
    :
        file (std::make_unique< File >())
    {
        file->bytes = std::move(bytes);

        const int start = file->bytes.size () > 12 ? stbtt_GetFontOffsetForIndex (file->bytes.data (), 0) : -1;

        if (start < 0 || !stbtt_InitFont (&file->info, file->bytes.data (), start)) throw std::runtime_error ("Font: '" + name + "' is not a valid font");

        unit = stbtt_ScaleForPixelHeight (&file->info, base_size);

        int up, down, between;
        stbtt_GetFontVMetrics (&file->info, &up, &down, &between);

        ascent  = float(up)      * unit;
        descent = float(down)    * unit;
        gap     = float(between) * unit;

        atlas.resize (std::size_t(atlas_width) * 256);
    }

    Font::~Font ()
    {
        if (texture_id) glDeleteTextures (1, &texture_id);
    }

    const Font::Glyph & Font::get_glyph (char32_t character)
    {
        if (const auto found = glyphs.find (character); found != glyphs.end ()) return found->second;

        return keep (character, draw (character));
    }

    void Font::prepare (Job_System * jobs)
    {
        if (std::exchange (prepared, true)) return;

        std::vector< char32_t > characters;

        for (char32_t character = 0x20; character <= 0xFF; ++character)
        {
            if ((character < 0x7F || character > 0xA0) && !glyphs.contains (character)) characters.push_back (character);
        }

        std::vector< Drawn > drawn (characters.size ());

        const auto draw_some = [&] (std::size_t begin, std::size_t end) { for (std::size_t i = begin; i < end; ++i) drawn[i] = draw (characters[i]); };

        if (jobs) jobs->parallel_for (characters.size (), 8, draw_some);
        else      draw_some (0, characters.size ());

        for (std::size_t i = 0; i < characters.size (); ++i) keep (characters[i], drawn[i]);
    }

    Font::Drawn Font::draw (char32_t character) const
    {
        Drawn result;

        Glyph & glyph = result.glyph;
        glyph.index   = stbtt_FindGlyphIndex (&file->info, int(character));

        int advance, bearing;
        stbtt_GetGlyphHMetrics (&file->info, glyph.index, &advance, &bearing);
        glyph.advance = float(advance) * unit;

        int width = 0, height = 0, x = 0, y = 0;

        // 128 is the edge, and every pixel away from it is 128 / border less.
        std::uint8_t * image = stbtt_GetGlyphSDF (&file->info, unit, glyph.index, border, 128, 128.f / float(border), &width, &height, &x, &y);

        if (image)
        {
            glyph.offset = { float(x), float(y) };
            glyph.size   = { float(width), float(height) };

            result.pixels.assign (image, image + std::size_t(width) * std::size_t(height));

            stbtt_FreeSDF (image, nullptr);
        }

        return result;
    }

    const Font::Glyph & Font::keep (char32_t character, const Drawn & drawn)
    {
        Glyph glyph = drawn.glyph;

        if (!drawn.pixels.empty ())
        {
            const int width = int(glyph.size.x), height = int(glyph.size.y);

            if (pen.x + width > atlas_width) { pen = { 0, pen.y + row_height }; row_height = 0; }

            row_height = std::max (row_height, height);

            // The texture grows downwards: what is in it does not move.
            while (std::size_t(pen.y + row_height) * atlas_width > atlas.size ()) atlas.resize (atlas.size () * 2);

            for (int row = 0; row < height; ++row)
            {
                std::memcpy (&atlas[std::size_t(pen.y + row) * atlas_width + std::size_t(pen.x)], &drawn.pixels[std::size_t(row) * std::size_t(width)], std::size_t(width));
            }

            glyph.place = { float(pen.x), float(pen.y) };

            pen.x  += width;
            changed = true;
        }

        return glyphs.emplace (character, glyph).first->second;
    }

    float Font::get_kerning (const Glyph & left, const Glyph & right) const
    {
        return float(stbtt_GetGlyphKernAdvance (&file->info, left.index, right.index)) * unit;
    }

    std::uint32_t Font::get_texture ()
    {
        if (!texture_id)
        {
            glGenTextures   (1, &texture_id);
            glBindTexture   (GL_TEXTURE_2D, texture_id);
            glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S,     GL_CLAMP_TO_EDGE);
            glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T,     GL_CLAMP_TO_EDGE);
            glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            changed = true;
        }

        if (changed)
        {
            glBindTexture (GL_TEXTURE_2D, texture_id);
            glPixelStorei (GL_UNPACK_ALIGNMENT, 1);
            glTexImage2D  (GL_TEXTURE_2D, 0, GL_R8, atlas_width, get_atlas_height (), 0, GL_RED, GL_UNSIGNED_BYTE, atlas.data ());
            glPixelStorei (GL_UNPACK_ALIGNMENT, 4);
            changed = false;
        }

        return texture_id;
    }

    std::u32string from_utf8_text (std::string_view text)
    {
        constexpr char32_t wrong = 0xFFFD;

        std::u32string result;

        for (std::size_t i = 0; i < text.size (); )
        {
            const auto first = std::uint8_t(text[i++]);

            if (first < 0x80) { result += char32_t(first); continue; }

            const int more = first >= 0xF0 && first < 0xF8 ? 3 : first >= 0xE0 && first < 0xF0 ? 2 : first >= 0xC2 && first < 0xE0 ? 1 : 0;

            char32_t character = first & (0x3F >> more);
            int      read      = 0;

            while (read < more && i < text.size () && (std::uint8_t(text[i]) & 0xC0) == 0x80) { character = (character << 6) | (std::uint8_t(text[i++]) & 0x3F); ++read; }

            result += more > 0 && read == more && character <= 0x10FFFF ? character : wrong;
        }

        return result;
    }

    Text_Layout lay_out_text (Font & font, std::string_view text, float size, float width, float alignment)
    {
        const std::u32string characters = from_utf8_text (text);
        const float          scale      = size / Font::base_size;
        const float          line       = font.get_line_height () * scale;

        Text_Layout result;

        struct Line { std::size_t first; float width; };

        std::vector< Line > lines { { 0, 0.f } };

        float               x         = 0.f;
        float               word_x    = 0.f;            // where the last word starts
        float               space_x   = 0.f;            // and where the one before ends
        std::size_t         word      = 0;              // its first letter
        const Font::Glyph * previous  = nullptr;

        const auto end_line = [&] (float line_width, std::size_t next)
        {
            lines.back ().width = line_width;
            lines.push_back ({ next, 0.f });
        };

        for (const char32_t character : characters)
        {
            if (character == U'\r') continue;

            if (character == U'\n')
            {
                end_line (x, result.letters.size ());
                x = word_x = space_x = 0.f; word = result.letters.size (); previous = nullptr;
                continue;
            }

            // References to the values of an unordered_map stay valid while it grows.
            const Font::Glyph & glyph = font.get_glyph (character);

            if (previous) x += font.get_kerning (*previous, glyph) * scale;

            if (character == U' ')
            {
                space_x  = x;
                x       += glyph.advance * scale;
                word_x   = x;
                word     = result.letters.size ();
                previous = &glyph;
                continue;
            }

            if (width > 0.f && x + glyph.advance * scale > width && word_x > 0.f)
            {
                // The whole word goes to the next line.
                for (std::size_t i = word; i < result.letters.size (); ++i) { result.letters[i].position.x -= word_x; result.letters[i].position.y += line; }

                end_line (space_x, word);
                x -= word_x;
                word_x = space_x = 0.f;
            }

            if (glyph.size.x > 0.f)
            {
                const glm::vec2 corner (x, line * float(lines.size () - 1) + font.get_ascent () * scale);

                result.letters.push_back ({ corner + glyph.offset * scale, glyph.size * scale, glyph.place, glyph.size });
            }

            x       += glyph.advance * scale;
            previous = &glyph;
        }

        lines.back ().width = x;

        for (const Line & one : lines) result.size.x = std::max (result.size.x, one.width);
        result.size.y = line * float(lines.size ());

        for (std::size_t i = 0; i < lines.size (); ++i)
        {
            const std::size_t end   = i + 1 < lines.size () ? lines[i + 1].first : result.letters.size ();
            const float       shift = (result.size.x - lines[i].width) * alignment;

            for (std::size_t k = lines[i].first; k < end; ++k) result.letters[k].position.x += shift;
        }

        return result;
    }

}
