// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Thumbnails.hpp"

#include "../renderer/Screen_Pass.hpp"
#include "animation/Model.hpp"
#include "core/Log.hpp"
#include "editor/Asset_List.hpp"
#include "renderer/Material.hpp"
#include "renderer/Mesh.hpp"
#include "renderer/Renderer.hpp"
#include "renderer/Texture.hpp"
#include "resources/Resource_Manager.hpp"

#include <glad/glad.h>

#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <exception>
#include <utility>
#include <vector>

namespace engine
{

    namespace
    {

        constexpr int      size           = 256;        // cells are up to 240 pixels at 125 %
        constexpr unsigned refresh_frames = 20;

        const char * const vertex_shader = R"(
            #version 330 core
            layout(location = 0) in vec3 vertex_position;
            layout(location = 1) in vec3 vertex_normal;
            layout(location = 2) in vec2 vertex_uv;
            uniform mat4 view_projection;
            out vec3 position;
            out vec3 normal;
            out vec2 uv;
            void main ()
            {
                position    = vertex_position;
                normal      = vertex_normal;
                uv          = vertex_uv;
                gl_Position = view_projection * vec4(vertex_position, 1.0);
            }
        )";

        // An approximation of lit.frag: one light, and a sky that gets lighter upwards.
        const char * const fragment_shader = R"(
            #version 330 core
            in vec3 position;
            in vec3 normal;
            in vec2 uv;
            uniform sampler2D albedo_texture;
            uniform vec3  color;
            uniform vec2  uv_tiling;
            uniform vec3  camera_position;
            uniform float metallic;
            uniform float roughness;
            uniform float emission;
            out vec4 fragment_color;
            void main ()
            {
                vec3  n       = normalize(normal);
                vec3  to_eye  = normalize(camera_position - position);
                vec3  light   = normalize(vec3(0.5, 0.8, 0.6));
                vec3  albedo  = texture(albedo_texture, uv * uv_tiling).rgb * color;
                vec3  diffuse = albedo * (1.0 - metallic) * (max(dot(n, light), 0.0) * 1.1 + mix(0.12, 0.4, n.y * 0.5 + 0.5));
                vec3  mirror  = reflect(-to_eye, n);
                float sharp   = mix(200.0, 4.0, sqrt(roughness));
                float shine   = pow(max(dot(mirror, light), 0.0), sharp) * mix(1.5, 0.15, roughness);
                float sky     = mix(0.1, 0.9, smoothstep(-0.6, 0.8, mirror.y));
                vec3  tint    = mix(vec3(0.04), albedo, metallic);
                float edge    = pow(1.0 - max(dot(n, to_eye), 0.0), 5.0) * (1.0 - roughness);
                vec3  result  = diffuse + mix(tint, vec3(1.0), edge) * (sky + shine * 2.0) + albedo * emission;
                fragment_color = vec4(pow(result / (result * 0.35 + 0.8), vec3(1.0 / 2.2)), 1.0);
            }
        )";

        const char * const copy_fragment_shader = R"(
            #version 330 core
            in vec2 uv;
            uniform sampler2D image;
            uniform bool to_screen;
            out vec4 fragment_color;
            void main ()
            {
                fragment_color = vec4(texture(image, uv).rgb, 1.0);
                if (to_screen) fragment_color.rgb = pow(fragment_color.rgb, vec3(1.0 / 2.2));
            }
        )";

        /// So that a small cell does not skip pixels of the picture.
        void make_mipmaps (std::uint32_t texture)
        {
            glBindTexture    (GL_TEXTURE_2D, texture);
            glGenerateMipmap (GL_TEXTURE_2D);
            glTexParameteri  (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        }

    }

    Thumbnails::Thumbnails (Resource_Manager & given_resources)
    :
        resources  (given_resources),
        shader     (vertex_shader, fragment_shader, "thumbnail"),
        copy_shader(screen_vertex_shader, copy_fragment_shader, "thumbnail of a texture"),
        sphere     (Mesh::create_sphere ()),
        white      (Texture::neutral (Texture_Use::color))
    {
        glGenVertexArrays     (1, &empty_vao);
        glGenFramebuffers     (1, &framebuffer);
        glGenRenderbuffers    (1, &depth);
        glBindRenderbuffer    (GL_RENDERBUFFER, depth);
        glRenderbufferStorage (GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, size, size);
    }

    Thumbnails::~Thumbnails ()
    {
        for (auto * pictures : { &models, &materials, &textures })
        {
            for (auto & [name, picture] : *pictures) glDeleteTextures (1, &picture.texture);
        }

        glDeleteFramebuffers  (1, &framebuffer);
        glDeleteRenderbuffers (1, &depth);
        glDeleteVertexArrays  (1, &empty_vao);
    }

    void Thumbnails::begin_frame ()
    {
        ++frame;
        has_loaded = false;
    }

    std::uint32_t Thumbnails::model (const std::string & path)
    {
        if (const auto found = models.find (path); found != models.end () && (!found->second.provisional || resources.get_pending_loads () > 0)) return found->second.texture;

        if (std::exchange (has_loaded, true)) return 0;

        Picture & picture = models[path];                   // also if it fails: it is not tried again

        try
        {
            const auto mesh = resources.mesh (path);

            // The material it would be placed with, or its own texture.

            Material plain;
            plain.color = glm::vec3(0.8f);

            const std::string own_name = Asset{ path, Asset_Type::model }.get_name ();
            const auto        names    = resources.material_names ();

            const auto same_name = std::ranges::find_if (names, [&own_name] (const std::string & name)
            {
                return std::ranges::equal (name, own_name, [] (char a, char b) { return a == b || (b >= 'A' && b <= 'Z' && a == b - 'A' + 'a'); });
            });

            if (same_name != names.end ()) plain = *resources.material (*same_name);
            else if (path.ends_with (".glb") || path.ends_with (".gltf"))
            {
                plain.albedo = resources.model (path)->texture;
                if (plain.albedo) plain.color = glm::vec3(1.f);
            }

            picture.provisional = resources.get_pending_loads () > 0;

            draw (picture, *mesh, plain, { 0.7f, 0.45f, 1.f });
        }
        catch (const std::exception & exception)
        {
            log_error ("%s", exception.what ());
        }

        return picture.texture;
    }

    std::uint32_t Thumbnails::material (const std::string & name)
    {
        Picture & picture = materials[name];

        if (picture.texture == 0 || frame - picture.drawn > refresh_frames) draw (picture, *sphere, *resources.material (name), { 0.f, 0.15f, 1.f });

        return picture.texture;
    }

    std::uint32_t Thumbnails::texture (const std::string & path)
    {
        constexpr int side = 256;

        Picture & picture = textures[path];

        // Again from time to time: it may have been loading, or the file may have changed.
        if (picture.texture != 0 && frame - picture.drawn <= refresh_frames) return picture.texture;

        const auto source = resources.any_texture (path);

        if (picture.texture == 0) picture.texture = create_target_texture (GL_RGBA8, side, side);

        picture.drawn = frame;

        glBindFramebuffer         (GL_FRAMEBUFFER, framebuffer);
        glFramebufferTexture2D    (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, picture.texture, 0);
        glFramebufferRenderbuffer (GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, 0);

        glViewport (0, 0, side, side);
        glDisable  (GL_DEPTH_TEST);

        source->bind (0);

        GLint format = 0;
        glGetTexLevelParameteriv (GL_TEXTURE_2D, 0, GL_TEXTURE_INTERNAL_FORMAT, &format);

        copy_shader.bind ();
        copy_shader.set  ("image",     0);
        copy_shader.set  ("to_screen", format == GL_SRGB8_ALPHA8 || format == GL_SRGB8);

        draw_screen_triangle (empty_vao);

        glEnable          (GL_DEPTH_TEST);
        glBindFramebuffer (GL_FRAMEBUFFER, 0);

        make_mipmaps (picture.texture);

        return picture.texture;
    }

    void Thumbnails::draw (Picture & picture, const Mesh & mesh, const Material & material, const glm::vec3 & from)
    {
        const bool is_new = picture.texture == 0;

        if (is_new) picture.texture = create_target_texture (GL_RGBA8, size, size);

        picture.drawn = frame;

        glBindFramebuffer         (GL_FRAMEBUFFER, framebuffer);
        glFramebufferTexture2D    (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, picture.texture, 0);
        glFramebufferRenderbuffer (GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);

        if (is_new) check_framebuffer ("thumbnails");

        glViewport   (0, 0, size, size);
        glClearColor (0.f, 0.f, 0.f, 0.f);
        glClear      (GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        // As far as needed for the whole mesh to fit.

        const glm::vec3 center   = mesh.get_bounds ().get_center ();
        const float     radius   = std::max (glm::length (mesh.get_bounds ().get_size ()) * 0.5f, 1e-4f) * (&mesh == sphere.get () ? 0.62f : 0.85f);
        const float     distance = radius / std::sin (glm::radians (15.f));
        const glm::vec3 eye      = center + glm::normalize (from) * distance;

        shader.bind ();
        shader.set  ("view_projection", glm::perspective (glm::radians (30.f), 1.f, distance * 0.05f, distance * 3.f) * glm::lookAt (eye, center, { 0.f, 1.f, 0.f }));
        shader.set  ("camera_position", eye);
        shader.set  ("albedo_texture",  0);
        shader.set  ("color",           to_linear (material.color));
        shader.set  ("uv_tiling",       glm::min (material.uv_tiling, glm::vec2(2.f)));
        shader.set  ("metallic",        material.metallic);
        shader.set  ("roughness",       material.roughness);
        shader.set  ("emission",        material.emission);

        (material.albedo ? *material.albedo : *white).bind (0);

        mesh.draw ();

        glBindFramebuffer (GL_FRAMEBUFFER, 0);

        make_mipmaps (picture.texture);
    }

}
