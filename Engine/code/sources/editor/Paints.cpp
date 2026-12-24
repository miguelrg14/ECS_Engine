// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Paints.hpp"

#include "../renderer/Screen_Pass.hpp"

#include <glad/glad.h>

#include <glm/common.hpp>

#include <algorithm>
#include <array>
#include <cstdio>

namespace engine
{

    namespace
    {

        constexpr int         ramp_width  = 256;
        constexpr int         most_pixels = 4096;       // of a side
        constexpr std::size_t most_paints = 32;         // a window that is being resized makes one in each frame
        constexpr unsigned    idle_frames = 120;

        const char * const paint_shader = R"(
            #version 330 core
            in vec2 uv;
            out vec4 fragment_color;
            uniform sampler2D ramp;
            uniform vec2 size;
            uniform float zoom, time;

            // With whole numbers: with fractions two cells would not agree about the corner that they share.
            float hash (vec2 cell)
            {
                uvec2 key = uvec2(ivec2(cell)) * uvec2(1597334677u, 3812015801u);
                uint  bits = (key.x ^ key.y) * 1597334677u;
                bits ^= bits >> 15;
                return float((bits * 2246822519u) >> 8) / 16777215.0;
            }

            float noise (vec2 p)
            {
                vec2 cell = floor(p), part = fract(p);
                part = part * part * part * (part * (part * 6.0 - 15.0) + 10.0);
                return mix(mix(hash(cell), hash(cell + vec2(1, 0)), part.x), mix(hash(cell + vec2(0, 1)), hash(cell + vec2(1, 1)), part.x), part.y) * 2.0 - 1.0;
            }

            float soft (vec2 p) { return noise(p) * 0.65 + noise(p * 1.9 + 7.3) * 0.27 + noise(p * 3.7 + 3.1) * 0.08; }

            void main ()
            {
                vec2 p = vec2(uv.x * size.x / size.y, uv.y) * zoom;
                vec2 q = p + vec2(soft(p * 1.1 + 3.7), soft(p * 1.1 + 11.2)) * 0.45;        // everything bends together

                float base  = uv.x + (uv.y - 0.5) * 0.08 + soft(q * 0.9 + 21.0) * 0.16;
                float place = base, shine = 0.0, shade = 0.0;

                // Sheets of paint, each one over the ones before.
                for (int i = 0; i < 6; ++i)
                {
                    float n = float(i), turn = n * 2.4 + 0.5;
                    float d = sin(dot(q, vec2(cos(turn), sin(turn))) * 2.1 + n * 1.7 + soft(q * 0.7 + n * 9.1) * 2.4 + time * (0.6 + 0.1 * n)) - 0.15;
                    float inside = smoothstep(0.0, max(0.012, fwidth(d) * 1.5), d), cover = inside * 0.9;

                    shade += (1.0 - inside) * exp(d * 7.0) * 0.55;                          // its shadow on what is under it
                    place  = mix(place, base + (mod(n, 2.0) < 0.5 ? 0.075 : -0.075) + d * 0.05, cover);
                    shine  = mix(shine, exp(-d * 70.0) * 0.42 + exp(-d * 5.0) * 0.20, cover);
                    shade  = mix(shade, 0.0, cover);
                }

                // Folds, as in silk, only in some parts.
                float fold = 1.0 - abs(soft(q * vec2(1.7, 2.3) + 31.0));
                shine += pow(fold, 26.0) * 0.20 * smoothstep(-0.1, 0.5, soft(p * 1.3 + 17.0));

                // A few drops.
                vec2  cell = floor(p * 7.0), in_cell = fract(p * 7.0) - 0.5;
                vec2  from = in_cell - (vec2(hash(cell), hash(cell + 9.0)) - 0.5) * 0.6;
                float radius = 0.07 + 0.07 * hash(cell + 5.0), away = length(from);
                float drop = step(0.94, hash(cell + 2.0)) * smoothstep(radius, radius - max(0.02, fwidth(away) * 1.5), away);
                place += drop * 0.09;
                shine  = mix(shine, 0.06 + 0.44 * smoothstep(0.1, 1.0, dot(from, vec2(-0.6, 0.8)) / radius), drop);

                // Never darker than the square of a colour nor lighter than half way to white: the text
                // over the glass is checked against both.
                vec3 paint = texture(ramp, vec2(clamp(place, 0.0, 1.0) * 0.996 + 0.002, 0.5)).rgb;
                paint = pow(paint, vec3(1.0 + min(shade, 1.0)));                            // darker and stronger, never grey
                fragment_color = vec4(mix(paint, vec3(1.0), clamp(shine, 0.0, 0.5)), 1.0);
            }
        )";

        void append (std::string & key, const glm::vec3 & color)
        {
            char text[8];
            std::snprintf (text, sizeof(text), "%02X%02X%02X", int(color.r * 255.f + 0.5f), int(color.g * 255.f + 0.5f), int(color.b * 255.f + 0.5f));
            key += text;
        }

        std::string key_of (const Theme & theme)
        {
            std::string key;
            for (const glm::vec3 & stop : theme.gradient) append (key, stop);
            return key;
        }

    }

    Paints::Paints () : shader(screen_vertex_shader, paint_shader, "liquid paint")
    {
        glGenVertexArrays (1, &empty_vao);
        glGenFramebuffers (1, &framebuffer);
    }

    Paints::~Paints ()
    {
        for (Pictures * pictures : { &ramps, &paints })
        {
            for (auto & [key, picture] : *pictures) glDeleteTextures (1, &picture.texture);
        }

        glDeleteFramebuffers (1, &framebuffer);
        glDeleteVertexArrays (1, &empty_vao);
    }

    void Paints::begin_frame ()
    {
        ++frame;

        for (Pictures * pictures : { &ramps, &paints })
        {
            std::erase_if (*pictures, [this] (auto & entry)
            {
                const bool idle = frame - entry.second.used > idle_frames;
                if (idle) glDeleteTextures (1, &entry.second.texture);
                return idle;
            });
        }

        // Only here: in the middle of a frame the one deleted could be in what is going to be drawn.
        while (paints.size () > most_paints)
        {
            const auto oldest = std::min_element (paints.begin (), paints.end (), [] (const auto & a, const auto & b) { return a.second.used < b.second.used; });

            glDeleteTextures (1, &oldest->second.texture);
            paints.erase (oldest);
        }
    }

    std::uint32_t Paints::ramp (const Theme & theme, float amount)
    {
        std::string key = key_of (theme);

        if (amount < 1.f)
        {
            append (key, theme.raised);
            key += (theme.is_light () ? "L" : "D") + std::to_string (amount);
        }

        Picture & picture = ramps[key];

        picture.used = frame;

        if (picture.texture != 0) return picture.texture;

        // Filled here and not by a shader: there is one way of mixing the colours, the one that is tested.
        std::array< std::uint8_t, ramp_width * 4 > pixels;

        for (int i = 0; i < ramp_width; ++i)
        {
            glm::vec3 color = theme.along_gradient (float(i) / float(ramp_width - 1));

            if (amount < 1.f) color = tone_over (theme, color, theme.raised, amount);

            for (int channel = 0; channel < 3; ++channel) pixels[std::size_t(i * 4 + channel)] = std::uint8_t(glm::clamp (color[channel], 0.f, 1.f) * 255.f + 0.5f);

            pixels[std::size_t(i * 4 + 3)] = 255;
        }

        GLint bound = 0;
        glGetIntegerv (GL_TEXTURE_BINDING_2D, &bound);

        picture.texture = create_target_texture (GL_RGBA8, ramp_width, 1);
        glTexSubImage2D (GL_TEXTURE_2D, 0, 0, 0, ramp_width, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data ());
        glBindTexture   (GL_TEXTURE_2D, GLuint(bound));

        return picture.texture;
    }

    std::uint32_t Paints::paint (const Theme & theme, int width, int height, float zoom, float time)
    {
        if (width <= 0 || height <= 0) return 0;

        width  = std::min (width,  most_pixels);
        height = std::min (height, most_pixels);

        char size[48];
        std::snprintf (size, sizeof(size), " %dx%d %.3f", width, height, double(zoom));

        const std::uint32_t colors  = ramp (theme);
        Picture &           picture = paints[key_of (theme) + size];
        const bool          is_new  = picture.texture == 0;

        picture.used = frame;

        if (!is_new && picture.time == time) return picture.texture;

        GLint bound = 0;
        glGetIntegerv (GL_TEXTURE_BINDING_2D, &bound);

        if (is_new) picture.texture = create_target_texture (GL_RGBA8, width, height);

        glBindTexture (GL_TEXTURE_2D, GLuint(bound));

        picture.time = time;
        draw (picture, colors, width, height, zoom);

        return picture.texture;
    }

    void Paints::draw (const Picture & picture, std::uint32_t colors, int width, int height, float zoom)
    {
        // It is drawn while the editor is being built: everything is left as it was.
        constexpr GLenum off[] { GL_BLEND, GL_SCISSOR_TEST, GL_CULL_FACE, GL_DEPTH_TEST };

        std::array< GLboolean, std::size(off) > were;

        for (std::size_t i = 0; i < std::size(off); ++i)
        {
            were[i] = glIsEnabled (off[i]);
            glDisable (off[i]);
        }

        GLint viewport[4], target = 0, active = 0, bound = 0;

        glGetIntegerv   (GL_VIEWPORT,            viewport);
        glGetIntegerv   (GL_FRAMEBUFFER_BINDING, &target);
        glGetIntegerv   (GL_ACTIVE_TEXTURE,      &active);
        glActiveTexture (GL_TEXTURE0);
        glGetIntegerv   (GL_TEXTURE_BINDING_2D,  &bound);

        glBindFramebuffer      (GL_FRAMEBUFFER, framebuffer);
        glFramebufferTexture2D (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, picture.texture, 0);
        glViewport             (0, 0, width, height);
        glBindTexture          (GL_TEXTURE_2D, colors);

        shader.bind ();
        shader.set  ("ramp", 0);
        shader.set  ("size", glm::vec2(float(width), float(height)));
        shader.set  ("zoom", zoom);
        shader.set  ("time", picture.time);

        draw_screen_triangle (empty_vao);

        glBindTexture     (GL_TEXTURE_2D, GLuint(bound));
        glActiveTexture   (GLenum(active));
        glBindFramebuffer (GL_FRAMEBUFFER, GLuint(target));
        glViewport        (viewport[0], viewport[1], viewport[2], viewport[3]);

        for (std::size_t i = 0; i < std::size(off); ++i) if (were[i]) glEnable (off[i]);
    }

}
