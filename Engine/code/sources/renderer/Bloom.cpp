// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "renderer/Bloom.hpp"

#include "Screen_Pass.hpp"

#include <glad/glad.h>

#include <algorithm>
#include <cstddef>

namespace engine
{

    namespace
    {

        constexpr std::size_t max_levels = 6;

        // Both filters: Jorge Jimenez, "Next Generation Post Processing in Call of Duty" (2014).

        const char * const shrink_code = R"(
            #version 330 core
            uniform sampler2D source;
            uniform bool      is_first;
            in  vec2 uv;
            out vec4 fragment_color;

            // The blur would turn one pixel that is not a number, from a mistake in some shader, into a black square.
            vec3 light (vec2 at)
            {
                vec3 color = texture(source, at).rgb;
                return any(isnan(color)) || any(isinf(color)) ? vec3(0.0) : color;
            }

            // One pixel much brighter than its neighbours would flicker as it moves: in the first
            // step each group counts less the brighter it is.
            vec4 group (vec3 a, vec3 b, vec3 c, vec3 d)
            {
                vec3  color  = (a + b + c + d) * 0.25;
                float weight = is_first ? 1.0 / (1.0 + max(color.r, max(color.g, color.b))) : 1.0;
                return vec4(color, 1.0) * weight;
            }

            void main ()
            {
                vec2 t = 1.0 / vec2(textureSize(source, 0));

                vec3 a = light (uv + t * vec2(-2.0,  2.0)), b = light (uv + t * vec2(0.0,  2.0)), c = light (uv + t * vec2(2.0,  2.0));
                vec3 d = light (uv + t * vec2(-2.0,  0.0)), e = light (uv),                       f = light (uv + t * vec2(2.0,  0.0));
                vec3 g = light (uv + t * vec2(-2.0, -2.0)), h = light (uv + t * vec2(0.0, -2.0)), i = light (uv + t * vec2(2.0, -2.0));
                vec3 j = light (uv + t * vec2(-1.0,  1.0)), k = light (uv + t * vec2(1.0,  1.0));
                vec3 l = light (uv + t * vec2(-1.0, -1.0)), m = light (uv + t * vec2(1.0, -1.0));

                vec4 sum = group (j, k, l, m) * 0.5
                         + (group (a, b, d, e) + group (b, c, e, f) + group (d, e, g, h) + group (e, f, h, i)) * 0.125;

                fragment_color = vec4(sum.rgb / sum.a, 1.0);
            }
        )";

        const char * const grow_code = R"(
            #version 330 core
            uniform sampler2D source;
            in  vec2 uv;
            out vec4 fragment_color;

            void main ()
            {
                vec2 t   = 1.0 / vec2(textureSize(source, 0));
                vec3 sum = texture(source, uv).rgb * 4.0;

                sum += (texture(source, uv + vec2(t.x, 0.0)).rgb + texture(source, uv - vec2(t.x, 0.0)).rgb
                      + texture(source, uv + vec2(0.0, t.y)).rgb + texture(source, uv - vec2(0.0, t.y)).rgb) * 2.0;
                sum += texture(source, uv + t).rgb + texture(source, uv - t).rgb
                     + texture(source, uv + vec2(t.x, -t.y)).rgb + texture(source, uv + vec2(-t.x, t.y)).rgb;

                fragment_color = vec4(sum / 16.0, 0.5);         // half of this level, half of the ones below
            }
        )";

    }

    Bloom::Bloom (std::uint32_t given_empty_vao)
    :
        empty_vao    (given_empty_vao),
        shrink_shader(screen_vertex_shader, shrink_code, "bloom_shrink"),
        grow_shader  (screen_vertex_shader, grow_code,   "bloom_grow")
    {
    }

    Bloom::~Bloom ()
    {
        release ();
    }

    void Bloom::release ()
    {
        for (const Level & level : levels)
        {
            glDeleteFramebuffers (1, &level.buffer );
            glDeleteTextures     (1, &level.texture);
        }

        levels.clear ();
    }

    void Bloom::resize (int width, int height)
    {
        if (width == screen_width && height == screen_height) return;

        release ();

        screen_width  = width;
        screen_height = height;

        do
        {
            width  = std::max (width  / 2, 1);
            height = std::max (height / 2, 1);

            Level level { 0, create_target_texture (GL_R11F_G11F_B10F, width, height), width, height };

            glGenFramebuffers      (1, &level.buffer);
            glBindFramebuffer      (GL_FRAMEBUFFER, level.buffer);
            glFramebufferTexture2D (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, level.texture, 0);
            check_framebuffer      ("bloom buffer");

            levels.push_back (level);
        }
        while (levels.size () < max_levels && std::min (width, height) > 8);

        glBindFramebuffer (GL_FRAMEBUFFER, 0);
    }

    void Bloom::compute (std::uint32_t scene, unsigned unit) const
    {
        glDisable       (GL_DEPTH_TEST);
        glActiveTexture (GL_TEXTURE0);

        shrink_shader.bind ();
        shrink_shader.set  ("source", 0);

        for (std::size_t i = 0; i < levels.size (); ++i)
        {
            glBindFramebuffer (GL_FRAMEBUFFER, levels[i].buffer);
            glViewport        (0, 0, levels[i].width, levels[i].height);
            glBindTexture     (GL_TEXTURE_2D, i == 0 ? scene : levels[i - 1].texture);

            shrink_shader.set ("is_first", i == 0 ? 1 : 0);
            draw_screen_triangle (empty_vao);
        }

        grow_shader.bind ();
        grow_shader.set  ("source", 0);

        glEnable    (GL_BLEND);
        glBlendFunc (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        for (std::size_t i = levels.size () - 1; i > 0; --i)
        {
            glBindFramebuffer (GL_FRAMEBUFFER, levels[i - 1].buffer);
            glViewport        (0, 0, levels[i - 1].width, levels[i - 1].height);
            glBindTexture     (GL_TEXTURE_2D, levels[i].texture);

            draw_screen_triangle (empty_vao);
        }

        glDisable (GL_BLEND);
        glEnable  (GL_DEPTH_TEST);

        glActiveTexture (GL_TEXTURE0 + unit);
        glBindTexture   (GL_TEXTURE_2D, levels.front ().texture);
    }

}
