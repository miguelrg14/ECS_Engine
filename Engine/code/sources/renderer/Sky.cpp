// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "renderer/Sky.hpp"

#include "Screen_Pass.hpp"

#include <glad/glad.h>
#include <glm/exponential.hpp>
#include <glm/geometric.hpp>
#include <glm/mat3x3.hpp>
#include <glm/matrix.hpp>

#include <algorithm>
#include <cmath>
#include <string>

namespace engine
{

    namespace
    {

        constexpr int sky_size        = 256;
        constexpr int irradiance_size = 16;
        constexpr int reflection_size = 128;

        // The air, in metres. Rayleigh: molecules, scatter blue more than red. Mie: dust and
        // water, scatter every colour. Ozone: a layer at 25 km that only absorbs, and keeps sunsets from
        // looking green. The same numbers are in the shader.

        constexpr float     planet_radius   = 6371e3f;
        constexpr float     air_radius      = 6471e3f;
        constexpr float     rayleigh_height = 8500.f;
        constexpr float     mie_height      = 1200.f;
        const     glm::vec3 rayleigh        { 5.8e-6f, 13.5e-6f, 33.1e-6f };
        constexpr float     mie             = 4e-6f;
        const     glm::vec3 ozone           { 0.65e-6f, 1.88e-6f, 0.085e-6f };

        /// Start of every fragment shader that draws the faces of a cube map.
        const char * const cube_code = R"(
            #version 330 core
            const float pi = 3.14159265;
            uniform int face;
            in  vec2 uv;
            out vec4 fragment_color;

            vec3 cube_direction ()
            {
                vec2 p = uv * 2.0 - 1.0;
                vec3 d = face == 0 ? vec3( 1.0, -p.y, -p.x)
                       : face == 1 ? vec3(-1.0, -p.y,  p.x)
                       : face == 2 ? vec3( p.x,  1.0,  p.y)
                       : face == 3 ? vec3( p.x, -1.0, -p.y)
                       : face == 4 ? vec3( p.x, -p.y,  1.0)
                       :             vec3(-p.x, -p.y, -1.0);
                return normalize(d);
            }

            // Points spread evenly over a square (Hammersley).
            vec2 spread (int i, int count)
            {
                uint bits = uint(i);
                bits = (bits << 16u) | (bits >> 16u);
                bits = ((bits & 0x55555555u) << 1u) | ((bits & 0xAAAAAAAAu) >> 1u);
                bits = ((bits & 0x33333333u) << 2u) | ((bits & 0xCCCCCCCCu) >> 2u);
                bits = ((bits & 0x0F0F0F0Fu) << 4u) | ((bits & 0xF0F0F0F0u) >> 4u);
                bits = ((bits & 0x00FF00FFu) << 8u) | ((bits & 0xFF00FF00u) >> 8u);
                return vec2((float(i) + 0.5) / float(count), float(bits) * 2.3283064365386963e-10);
            }

            mat3 basis_around (vec3 N)
            {
                vec3 side = normalize(cross(abs(N.y) < 0.99 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0), N));
                return mat3(side, cross(N, side), N);
            }
        )";

        const char * const sky_code = R"(
            uniform bool  physical;
            uniform vec3  to_sun;
            uniform vec3  sun_light;
            uniform vec3  sky_color;
            uniform vec3  ground_color;
            uniform float brightness;

            const float planet_radius = 6371e3;
            const float air_radius    = 6471e3;
            const vec2  heights       = vec2(8500.0, 1200.0);       // Rayleigh, Mie
            const vec3  rayleigh      = vec3(5.8e-6, 13.5e-6, 33.1e-6);
            const float mie           = 4e-6;
            const vec3  ozone         = vec3(0.65e-6, 1.88e-6, 0.085e-6);
            const vec3  night         = vec3(0.0015, 0.0022, 0.0045);

            /// Distance to the outside of a sphere centred in the planet, from inside it.
            float distance_to_sphere (vec3 from, vec3 direction, float radius)
            {
                float b = dot(from, direction);
                return -b + sqrt(max(b * b - dot(from, from) + radius * radius, 0.0));
            }

            bool hits_planet (vec3 from, vec3 direction)
            {
                float b = dot(from, direction);
                return b < 0.0 && b * b - dot(from, from) + planet_radius * planet_radius > 0.0;
            }

            /// Of the molecules, the dust and the ozone.
            vec3 density (vec3 p)
            {
                float height = max(length(p) - planet_radius, 0.0);
                return vec3(exp(-height / heights), max(1.0 - abs(height - 25e3) / 15e3, 0.0));
            }

            vec3 air_light (vec3 direction)
            {
                const int steps = 24, sun_steps = 6;

                vec3  from   = vec3(0.0, planet_radius + 2.0, 0.0);
                float length = distance_to_sphere (from, direction, air_radius);

                vec3 crossed = vec3(0.0);           // air between the eye and the point
                vec3 sum_rayleigh = vec3(0.0), sum_mie = vec3(0.0), sum_again = vec3(0.0);
                float previous = 0.0;

                for (int i = 0; i < steps; ++i)
                {
                    // Short steps at the start, where the air is dense.
                    float end  = pow(float(i + 1) / float(steps), 2.0) * length;
                    float step = end - previous;
                    vec3  p    = from + direction * (previous + step * 0.5);
                    previous   = end;

                    vec3 here = density (p) * step;
                    crossed  += here;

                    if (hits_planet (p, to_sun)) continue;                  // night there

                    float sun_step = distance_to_sphere (p, to_sun, air_radius) / float(sun_steps);
                    vec3  to_light = vec3(0.0);
                    for (int k = 0; k < sun_steps; ++k) to_light += density (p + to_sun * sun_step * (float(k) + 0.5)) * sun_step;

                    vec3 air   = crossed + to_light;
                    vec3 light = exp(-(rayleigh * air.x + mie * 1.1 * air.y + ozone * air.z));

                    sum_rayleigh += light * here.x;
                    sum_mie      += light * here.y;

                    // Light that has turned more than once: it comes from everywhere, and the air stops it less.
                    sum_again    += sqrt(light) * (rayleigh * here.x + mie * here.y);
                }

                // How much turns towards the eye: Rayleigh is almost even, Mie goes forward (a glow around the sun).
                float c = dot(direction, to_sun);
                const float g = 0.76;
                float phase_rayleigh = 3.0 / (16.0 * pi) * (1.0 + c * c);
                float phase_mie      = 3.0 / (8.0 * pi) * (1.0 - g * g) * (1.0 + c * c) / ((2.0 + g * g) * pow(1.0 + g * g - 2.0 * g * c, 1.5));

                return sum_rayleigh * rayleigh * phase_rayleigh + sum_mie * mie * phase_mie + sum_again * 0.6 / (4.0 * pi);
            }

            void main ()
            {
                vec3 direction = cube_direction ();
                vec3 color;

                if (physical)
                {
                    // Under the horizon, matte ground lit by the sun and by the sky.
                    vec3 ground = ground_color * (sun_light * max(to_sun.y, 0.0) / pi + sun_light * air_light (vec3(0.0, 1.0, 0.0)) * 2.0);
                    vec3 sky    = sun_light * air_light (normalize(vec3(direction.x, max(direction.y, 0.001), direction.z)));

                    color = (mix(ground, sky, smoothstep(-0.02, 0.0, direction.y)) + night) * brightness;
                }
                else color = mix(ground_color, sky_color, smoothstep(-0.05, 0.05, direction.y)) * brightness;

                fragment_color = vec4(color, 1.0);
            }
        )";

        // The samples read a mipmap as blurred as the distance between them: few are enough, without noise.

        const char * const irradiance_code = R"(
            uniform samplerCube sky;

            void main ()
            {
                const int count = 128;

                mat3 basis = basis_around (cube_direction ());
                vec3 sum   = vec3(0.0);

                for (int i = 0; i < count; ++i)
                {
                    // More samples where the light arrives more straight (cosine).
                    vec2  s   = spread (i, count);
                    float r   = sqrt(s.x), turn = 2.0 * pi * s.y;
                    sum      += textureLod(sky, basis * vec3(r * cos(turn), r * sin(turn), sqrt(1.0 - s.x)), 4.5).rgb;
                }

                fragment_color = vec4(sum / float(count), 1.0);
            }
        )";

        const char * const reflection_code = R"(
            uniform samplerCube sky;
            uniform float       roughness;

            void main ()
            {
                vec3 N = cube_direction ();

                if (roughness == 0.0) { fragment_color = vec4(textureLod(sky, N, 0.0).rgb, 1.0); return; }

                const int count = 64;

                mat3  basis = basis_around (N);
                float a2    = pow(roughness, 4.0);
                float texel = 4.0 * pi / (6.0 * pow(float(textureSize(sky, 0).x), 2.0));
                vec4  sum   = vec4(0.0);

                for (int i = 0; i < count; ++i)
                {
                    // Microfacets where GGX says that there are more, seen straight from above.
                    vec2  s       = spread (i, count);
                    float n_dot_h = sqrt((1.0 - s.x) / (1.0 + (a2 - 1.0) * s.x));
                    float r       = sqrt(1.0 - n_dot_h * n_dot_h), turn = 2.0 * pi * s.y;
                    vec3  L       = basis * reflect(vec3(0.0, 0.0, -1.0), vec3(r * cos(turn), r * sin(turn), n_dot_h));
                    float n_dot_l = dot(N, L);

                    if (n_dot_l <= 0.0) continue;

                    float d     = n_dot_h * n_dot_h * (a2 - 1.0) + 1.0;
                    float solid = 4.0 * pi * d * d / (a2 * float(count));       // solid angle of this sample
                    float level = max(0.5 * log2(solid / texel) + 1.0, 0.0);

                    sum += vec4(textureLod(sky, L, level).rgb, 1.0) * n_dot_l;
                }

                fragment_color = vec4(sum.rgb / sum.a, 1.0);
            }
        )";

        const char * const background_code = R"(
            #version 330 core
            uniform samplerCube sky;
            uniform mat4        clip_to_direction;
            uniform vec3        to_sun;
            uniform vec3        sun_color;
            uniform bool        fog_over_ground;
            in  vec2 uv;
            out vec4 fragment_color;

            void main ()
            {
                vec4 far_point = clip_to_direction * vec4(uv * 2.0 - 1.0, 1.0, 1.0);
                vec3 direction = normalize(far_point.xyz / far_point.w);
                vec3 color     = textureLod(sky, direction, 0.0).rgb;

                // The same colour as the fog of lit.frag.
                if (fog_over_ground)
                {
                    vec3 fog = textureLod(sky, normalize(vec3(direction.x, max(direction.y, 0.06), direction.z)), 3.0).rgb;
                    color    = mix(fog, color, smoothstep(0.0, 0.15, direction.y));
                }

                // The disc: bigger than the real one (0.27 degrees), as in a photograph.
                float disc = smoothstep(0.99985, 0.99992, dot(direction, to_sun)) * smoothstep(-0.01, 0.01, direction.y);

                fragment_color = vec4(color + sun_color * 25.0 * disc, 1.0);
            }
        )";

        std::uint32_t create_cube_map (int size, int levels)
        {
            GLuint cube = 0;
            glGenTextures (1, &cube);
            glBindTexture (GL_TEXTURE_CUBE_MAP, cube);

            for (int level = 0; level < levels; ++level)
            {
                for (GLenum face = 0; face < 6; ++face)
                {
                    glTexImage2D (GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, level, GL_RGBA16F, size >> level, size >> level, 0, GL_RGBA, GL_FLOAT, nullptr);
                }
            }

            glTexParameteri (GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAX_LEVEL,  levels - 1);
            glTexParameteri (GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, levels > 1 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
            glTexParameteri (GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri (GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri (GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexParameteri (GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
            return cube;
        }

        /// Light left after crossing the air from the ground upwards, `height` being the sine of the elevation.
        glm::vec3 light_left (float height)
        {
            constexpr int steps = 32;

            const float start = planet_radius + 2.f;
            const float b     = start * height;
            const float path  = -b + std::sqrt (b * b - start * start + air_radius * air_radius);

            float molecules = 0.f, dust = 0.f, absorbers = 0.f, previous = 0.f;

            for (int i = 0; i < steps; ++i)
            {
                const float end    = path * float((i + 1) * (i + 1)) / float(steps * steps);
                const float middle = (previous + end) * 0.5f;
                const float radius = std::sqrt (start * start + middle * middle + 2.f * middle * b);
                const float above  = std::max (radius - planet_radius, 0.f);

                molecules += std::exp (-above / rayleigh_height) * (end - previous);
                dust      += std::exp (-above / mie_height     ) * (end - previous);
                absorbers += std::max (1.f - std::abs (above - 25e3f) / 15e3f, 0.f)  * (end - previous);
                previous   = end;
            }

            return glm::exp (-(rayleigh * molecules + glm::vec3(mie * 1.1f * dust) + ozone * absorbers));
        }

    }

    glm::vec3 sun_light_through_air (const glm::vec3 & direction)
    {
        const float height = -glm::normalize (direction).y;

        // It sets during the last degree instead of in one frame.
        const float visible = std::clamp (height / 0.02f + 0.5f, 0.f, 1.f);

        return light_left (std::max (height, 0.f)) / light_left (1.f) * visible;
    }

    Sky::Sky (std::uint32_t given_empty_vao)
    :
        empty_vao        (given_empty_vao),
        sky_shader       (screen_vertex_shader, std::string(cube_code) + sky_code,        "sky"),
        irradiance_shader(screen_vertex_shader, std::string(cube_code) + irradiance_code, "sky_irradiance"),
        reflection_shader(screen_vertex_shader, std::string(cube_code) + reflection_code, "sky_reflections"),
        background_shader(screen_vertex_shader, background_code,                          "sky_background")
    {
        glGenFramebuffers (1, &buffer);

        sky_map     = create_cube_map (sky_size,        9);
        irradiance  = create_cube_map (irradiance_size, 1);
        reflections = create_cube_map (reflection_size, reflection_levels);

        // Filters across the edges of the faces, or they would show in the blurred levels.
        glEnable (GL_TEXTURE_CUBE_MAP_SEAMLESS);
    }

    Sky::~Sky ()
    {
        glDeleteFramebuffers (1, &buffer);
        glDeleteTextures     (1, &sky_map);
        glDeleteTextures     (1, &irradiance);
        glDeleteTextures     (1, &reflections);
    }

    void Sky::draw_faces (const Shader & shader, std::uint32_t cube_map, int level, int size) const
    {
        glViewport (0, 0, size, size);

        for (int face = 0; face < 6; ++face)
        {
            glFramebufferTexture2D (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GLenum(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face), cube_map, level);

            shader.set ("face", face);
            draw_screen_triangle (empty_vao);
        }
    }

    bool Sky::update (const Settings & settings)
    {
        if (current == settings) return false;

        current = settings;

        glBindFramebuffer (GL_FRAMEBUFFER, buffer);
        glDisable         (GL_DEPTH_TEST);
        glActiveTexture   (GL_TEXTURE0);

        sky_shader.bind ();
        sky_shader.set  ("physical",     settings.physical ? 1 : 0);
        sky_shader.set  ("to_sun",       -settings.sun_direction);
        // As much light over the air as it takes to have `sun_light` on the ground at midday.
        sky_shader.set  ("sun_light",    settings.sun_light / light_left (1.f));
        sky_shader.set  ("sky_color",    settings.sky_color);
        sky_shader.set  ("ground_color", settings.ground_color);
        sky_shader.set  ("brightness",   settings.brightness);

        draw_faces (sky_shader, sky_map, 0, sky_size);

        glBindTexture    (GL_TEXTURE_CUBE_MAP, sky_map);
        glGenerateMipmap (GL_TEXTURE_CUBE_MAP);

        irradiance_shader.bind ();
        irradiance_shader.set  ("sky", 0);
        draw_faces (irradiance_shader, irradiance, 0, irradiance_size);

        reflection_shader.bind ();
        reflection_shader.set  ("sky", 0);

        for (int level = 0; level < reflection_levels; ++level)
        {
            reflection_shader.set ("roughness", float(level) / float(reflection_levels - 1));
            draw_faces (reflection_shader, reflections, level, reflection_size >> level);
        }

        glEnable (GL_DEPTH_TEST);

        return true;
    }

    void Sky::draw_background (const glm::mat4 & view, const glm::mat4 & projection, bool fog_over_ground) const
    {
        if (!current) return;

        glActiveTexture (GL_TEXTURE0);
        glBindTexture   (GL_TEXTURE_CUBE_MAP, sky_map);

        background_shader.bind ();
        background_shader.set  ("sky",               0);
        background_shader.set  ("clip_to_direction", glm::inverse (projection * glm::mat4(glm::mat3(view))));
        background_shader.set  ("to_sun",            -current->sun_direction);
        background_shader.set  ("sun_color",         current->sun_light * sun_light_through_air (current->sun_direction));
        background_shader.set  ("fog_over_ground",   fog_over_ground ? 1 : 0);

        glDepthFunc (GL_LEQUAL);                    // the background is exactly at the farthest depth
        draw_screen_triangle (empty_vao);
        glDepthFunc (GL_LESS);
    }

    void Sky::bind (unsigned sky_unit, unsigned irradiance_unit, unsigned reflections_unit) const
    {
        glActiveTexture (GL_TEXTURE0 + sky_unit);
        glBindTexture   (GL_TEXTURE_CUBE_MAP, sky_map);
        glActiveTexture (GL_TEXTURE0 + irradiance_unit);
        glBindTexture   (GL_TEXTURE_CUBE_MAP, irradiance);
        glActiveTexture (GL_TEXTURE0 + reflections_unit);
        glBindTexture   (GL_TEXTURE_CUBE_MAP, reflections);
    }

}
