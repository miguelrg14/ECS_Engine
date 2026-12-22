// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "renderer/Ambient_Occlusion.hpp"

#include "Screen_Pass.hpp"

#include <glad/glad.h>
#include <glm/matrix.hpp>

namespace engine
{

    namespace
    {

        const char * const occlusion_code = R"(
            #version 330 core
            uniform sampler2D depth_map;
            uniform mat4      projection;
            uniform mat4      clip_to_view;
            uniform float     radius;
            uniform float     strength;
            in  vec2 uv;
            out vec4 fragment_color;

            vec3 view_position (vec2 at)
            {
                vec4 p = clip_to_view * vec4(vec3(at, texture(depth_map, at).r) * 2.0 - 1.0, 1.0);
                return p.xyz / p.w;
            }

            void main ()
            {
                if (texture(depth_map, uv).r == 1.0) { fragment_color = vec4(1.0, 1e4, 0.0, 0.0); return; }

                vec2 texel = 1.0 / vec2(textureSize(depth_map, 0));
                vec3 P     = view_position (uv);

                // The surface, from the neighbour of each side that is nearest in depth: the other can be another object.
                vec3 right = view_position (uv + vec2(texel.x, 0.0)) - P, left = P - view_position (uv - vec2(texel.x, 0.0));
                vec3 up    = view_position (uv + vec2(0.0, texel.y)) - P, down = P - view_position (uv - vec2(0.0, texel.y));
                vec3 N     = normalize(cross(abs(right.z) < abs(left.z) ? right : left, abs(up.z) < abs(down.z) ? up : down));

                // A different turn for each pixel of a 4 x 4 square, which is what the blur averages.
                ivec2 cell = ivec2(gl_FragCoord.xy) & 3;
                float turn = float((cell.x * 4 + cell.y * 9 + (cell.x ^ cell.y) * 3) & 15) / 16.0;

                vec3 side  = normalize(cross(abs(N.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0), N));
                mat3 basis = mat3(side, cross(N, side), N);

                const int count = 14;

                float hidden = 0.0;
                float bias   = 0.015 - P.z * 0.002;             // the depth map is less exact far away

                for (int i = 0; i < count; ++i)
                {
                    // A spiral over the half sphere, nearer points first.
                    float t      = (float(i) + 0.5) / float(count);
                    float angle  = (float(i) * 0.381966 + turn) * 6.2831853;
                    float r      = sqrt(t);
                    vec3  offset = basis * vec3(r * cos(angle), r * sin(angle), sqrt(1.0 - t) + 0.05);
                    vec3  Q      = P + offset * radius * mix(0.15, 1.0, fract(t * 7.0 + turn));

                    vec4  clip   = projection * vec4(Q, 1.0);
                    float seen   = view_position (clip.xy / clip.w * 0.5 + 0.5).z;

                    // Something much nearer to the camera is not beside this point.
                    if (seen > Q.z + bias) hidden += smoothstep(0.0, 1.0, radius / max(abs(P.z - seen), 1e-4));
                }

                // Never under 0: the division can round to a bit more than 1, and pow would not give a number.
                float visibility = max(1.0 - hidden / float(count), 0.0);

                fragment_color = vec4(pow(visibility, strength), -P.z, 0.0, 0.0);
            }
        )";

        const char * const blur_code = R"(
            #version 330 core
            uniform sampler2D source;
            out vec4 fragment_color;

            void main ()
            {
                ivec2 center = ivec2(gl_FragCoord.xy), last = textureSize(source, 0) - 1;
                float own    = texelFetch(source, center, 0).g;
                vec2  sum    = vec2(0.0);

                for (int y = -2; y < 2; ++y)
                {
                    for (int x = -2; x < 2; ++x)
                    {
                        vec2  here   = texelFetch(source, clamp(center + ivec2(x, y), ivec2(0), last), 0).rg;
                        float weight = max(1.0 - abs(here.g - own) / (0.04 * own + 0.05), 0.0) + 1e-4;
                        sum += vec2(here.r, 1.0) * weight;
                    }
                }

                fragment_color = vec4(sum.x / sum.y, own, 0.0, 0.0);
            }
        )";

    }

    Ambient_Occlusion::Ambient_Occlusion (std::uint32_t given_empty_vao)
    :
        empty_vao       (given_empty_vao),
        occlusion_shader(screen_vertex_shader, occlusion_code, "ambient_occlusion"),
        blur_shader     (screen_vertex_shader, blur_code,      "ambient_occlusion_blur")
    {
    }

    Ambient_Occlusion::~Ambient_Occlusion ()
    {
        release ();
    }

    void Ambient_Occlusion::release ()
    {
        glDeleteFramebuffers (1, &depth_buffer);
        glDeleteTextures     (1, &depth);
        glDeleteFramebuffers (2, buffers);
        glDeleteTextures     (2, textures);
    }

    void Ambient_Occlusion::resize (int screen_width, int screen_height)
    {
        const int new_width = (screen_width + 1) / 2, new_height = (screen_height + 1) / 2;

        if (new_width == width && new_height == height) return;

        release ();

        width  = new_width;
        height = new_height;

        depth = create_target_texture (GL_DEPTH_COMPONENT24, width, height);

        glGenFramebuffers      (1, &depth_buffer);
        glBindFramebuffer      (GL_FRAMEBUFFER, depth_buffer);
        glFramebufferTexture2D (GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depth, 0);
        glDrawBuffer           (GL_NONE);
        glReadBuffer           (GL_NONE);
        check_framebuffer      ("depth map of the ambient occlusion");

        glGenFramebuffers (2, buffers);

        for (int i = 0; i < 2; ++i)
        {
            textures[i] = create_target_texture (GL_RG16F, width, height);

            glBindFramebuffer      (GL_FRAMEBUFFER, buffers[i]);
            glFramebufferTexture2D (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, textures[i], 0);
            check_framebuffer      ("ambient occlusion buffer");
        }

        glBindFramebuffer (GL_FRAMEBUFFER, 0);
    }

    void Ambient_Occlusion::begin_depth () const
    {
        glBindFramebuffer (GL_FRAMEBUFFER, depth_buffer);
        glViewport        (0, 0, width, height);
        glClear           (GL_DEPTH_BUFFER_BIT);
    }

    void Ambient_Occlusion::compute (const glm::mat4 & projection, float radius, float strength) const
    {
        glViewport      (0, 0, width, height);
        glDisable       (GL_DEPTH_TEST);
        glActiveTexture (GL_TEXTURE0);

        glBindFramebuffer (GL_FRAMEBUFFER, buffers[0]);
        glBindTexture     (GL_TEXTURE_2D, depth);

        occlusion_shader.bind ();
        occlusion_shader.set  ("depth_map",    0);
        occlusion_shader.set  ("projection",   projection);
        occlusion_shader.set  ("clip_to_view", glm::inverse (projection));
        occlusion_shader.set  ("radius",       radius);
        occlusion_shader.set  ("strength",     strength);
        draw_screen_triangle  (empty_vao);

        glBindFramebuffer (GL_FRAMEBUFFER, buffers[1]);
        glBindTexture     (GL_TEXTURE_2D, textures[0]);

        blur_shader.bind ();
        blur_shader.set  ("source", 0);
        draw_screen_triangle (empty_vao);

        glEnable (GL_DEPTH_TEST);
    }

    void Ambient_Occlusion::bind_texture (unsigned unit) const
    {
        glActiveTexture (GL_TEXTURE0 + unit);
        glBindTexture   (GL_TEXTURE_2D, textures[1]);
    }

}
