// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "renderer/Renderer.hpp"
#include "core/Log.hpp"
#include "renderer/Render_Command.hpp"

#include <glad/glad.h>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <map>
#include <utility>

namespace engine
{

    namespace
    {

        // Not in the assets folder: they are part of how the renderer works, not of how a game looks.

        const char * const shadow_vertex_shader = R"(
            #version 330 core
            layout(location = 0) in vec3 vertex_position;
            layout(location = 3) in mat4 model_matrix;
            layout(location = 7) in uvec4 joints;
            layout(location = 8) in vec4 weights;
            uniform samplerBuffer bone_matrices;
            uniform mat4 light_matrix;

            // The same as in lit.vert.
            mat4 bone (int i)
            {
                return mat4(texelFetch(bone_matrices, i * 4),     texelFetch(bone_matrices, i * 4 + 1),
                            texelFetch(bone_matrices, i * 4 + 2), texelFetch(bone_matrices, i * 4 + 3));
            }

            mat4 placement ()
            {
                mat4 model = model_matrix;
                int  first = int(model[0][3]) - 1;
                model[0][3] = 0.0;

                if (first < 0) return model;

                return model * (weights.x * bone (first + int(joints.x)) + weights.y * bone (first + int(joints.y))
                              + weights.z * bone (first + int(joints.z)) + weights.w * bone (first + int(joints.w)));
            }

            void main () { gl_Position = light_matrix * placement () * vec4(vertex_position, 1.0); }
        )";

        const char * const shadow_fragment_shader = R"(
            #version 330 core
            void main () {}
        )";

        const char * const tone_vertex_shader = R"(
            #version 330 core
            out vec2 uv;
            void main ()
            {
                // One triangle that covers the screen: (0,0) (2,0) (0,2).
                uv          = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0;
                gl_Position = vec4(uv * 2.0 - 1.0, 0.0, 1.0);
            }
        )";

        const char * const tone_fragment_shader = R"(
            #version 330 core
            uniform sampler2D scene;
            uniform float     exposure;
            in  vec2 uv;
            out vec4 fragment_color;

            // ACES filmic curve, approximation by Krzysztof Narkowicz.
            vec3 aces (vec3 x)
            {
                return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
            }

            void main ()
            {
                vec3 light = texture(scene, uv).rgb * exposure;

                fragment_color = vec4(pow(aces (light), vec3(1.0 / 2.2)), 1.0);
            }
        )";

        constexpr unsigned albedo_unit = 0;
        constexpr unsigned shadow_unit = 1;
        constexpr unsigned bones_unit  = 2;

    }

    glm::vec3 to_linear (const glm::vec3 & color)
    {
        return glm::pow (glm::max (color, glm::vec3(0.f)), glm::vec3(2.2f));
    }

    glm::mat4 compute_shadow_projection (const glm::vec3 & direction, const glm::vec3 & center, float half_side, int map_size)
    {
        const glm::vec3 forward = glm::normalize (direction);
        const glm::vec3 up      = std::abs (forward.y) > 0.99f ? glm::vec3(0.f, 0.f, 1.f) : glm::vec3(0.f, 1.f, 0.f);

        const glm::mat4 orientation = glm::lookAt (glm::vec3(0.f), forward, up);

        // Center in light space, rounded to whole texels.
        const float texel  = 2.f * half_side / float(map_size);
        glm::vec3   middle = glm::vec3(orientation * glm::vec4(center, 1.f));
        middle.x = std::round (middle.x / texel) * texel;
        middle.y = std::round (middle.y / texel) * texel;

        // Deeper than wide: what casts a shadow can be outside the area that receives it.
        const float depth = half_side * 3.f;

        return glm::ortho (middle.x - half_side, middle.x + half_side,
                           middle.y - half_side, middle.y + half_side,
                           -middle.z - depth, -middle.z + depth) * orientation;
    }

    Renderer::Renderer ()
    :
        white_texture(Texture::from_color ({ 1.f, 1.f, 1.f, 1.f })),
        shadow_shader(shadow_vertex_shader, shadow_fragment_shader, "shadow"),
        tone_shader  (tone_vertex_shader,   tone_fragment_shader,   "tone_mapping")
    {
        glGenBuffers      (1, &instance_buffer);
        glGenVertexArrays (1, &empty_vao);
        glGenBuffers      (1, &bone_buffer);
        glGenTextures     (1, &bone_texture);

        for (std::size_t i = 0; i < max_lights; ++i)
        {
            const std::string light = "lights[" + std::to_string (i) + "].";

            light_uniforms.push_back (light + "position");
            light_uniforms.push_back (light + "color");
            light_uniforms.push_back (light + "radius");
        }

        Render_Command::set_depth_test (true);
    }

    Renderer::~Renderer ()
    {
        glDeleteBuffers      (1, &instance_buffer);
        glDeleteVertexArrays (1, &empty_vao);
        glDeleteBuffers      (1, &bone_buffer);
        glDeleteTextures     (1, &bone_texture);
    }

    void Renderer::begin_frame (const Frame & given_frame)
    {
        frame           = given_frame;
        frustum         = Frustum (frame.projection * frame.view);
        camera_position = glm::vec3(glm::inverse (frame.view)[3]);
        shadows_ready   = false;

        if (frame.lighting.lights.size () > max_lights) frame.lighting.lights.resize (max_lights);

        objects         .clear ();
        prepared_shaders.clear ();
        bones           .clear ();
        bones_on_gpu = 0;

        draw_calls = 0;
        triangles  = 0;
        submitted  = 0;
        culled     = 0;

        target.resize (std::max (frame.width, 1), std::max (frame.height, 1));
        target.bind   ();

        Render_Command::set_clear_color (glm::vec4(to_linear (frame.clear_color), 1.f));
        Render_Command::clear ();
    }

    void Renderer::submit (const Mesh & mesh, const Material & material, const glm::mat4 & model_matrix, std::span< const glm::mat4 > object_bones)
    {
        if (!material.shader) return;

        objects.push_back ({ &mesh, &material, model_matrix });

        if (!object_bones.empty ())
        {
            // The last row of a model matrix is always 0 0 0 1. Its first number tells the shader
            // where the bones of this object start (0: none), without another attribute per instance.
            objects.back ().model[0][3] = float(bones.size () + 1);

            bones.insert (bones.end (), object_bones.begin (), object_bones.end ());
        }

        ++submitted;
    }

    void Renderer::parallel_for (std::size_t count, const Job_System::Loop_Body & body) const
    {
        if      (jobs)      jobs->parallel_for (count, 1024, body);
        else if (count > 0) body (0, count);
    }

    void Renderer::gather_batches (const Frustum & visible, unsigned & rejected)
    {
        slots.resize (objects.size ());

        parallel_for (objects.size (), [&] (std::size_t begin, std::size_t end)
        {
            for (std::size_t i = begin; i < end; ++i) slots[i] = visible.sees (objects[i].mesh->get_bounds (), objects[i].model) ? 0 : not_visible;
        });

        // Few pairs of mesh and material against many objects: a small map finds the batch,
        // and most objects belong to the same batch as the one before.

        std::map< std::pair< const Material *, const Mesh * >, std::uint32_t > found;

        batches.clear ();

        Batch * current = nullptr;

        for (std::size_t i = 0; i < objects.size (); ++i)
        {
            if (slots[i] == not_visible) { ++rejected; continue; }

            const Object & object = objects[i];

            if (!current || current->mesh != object.mesh || current->material != object.material)
            {
                const auto id = std::uint32_t(batches.size ());

                const auto [entry, is_new] = found.try_emplace ({ object.material, object.mesh }, id);

                if (is_new) batches.push_back ({ object.mesh, object.material, id, 0, 0 });

                current = &batches[entry->second];
            }

            slots[i] = current->id;
            ++current->count;
        }

        // Shader changes cost the most, then materials.
        std::ranges::sort (batches, [] (const Batch & a, const Batch & b)
        {
            const std::less<> before;

            if (a.material->shader != b.material->shader) return before (a.material->shader.get (), b.material->shader.get ());
            if (a.material         != b.material)         return before (a.material, b.material);

            return before (a.mesh, b.mesh);
        });

        // Where each batch starts, and from there the place of each object.

        next_slot.resize (batches.size ());

        std::uint32_t total = 0;

        for (Batch & batch : batches)
        {
            batch.first = next_slot[batch.id] = total;
            total += batch.count;
        }

        for (std::uint32_t & slot : slots) if (slot != not_visible) slot = next_slot[slot]++;
    }

    void Renderer::upload_bones ()
    {
        if (bones_on_gpu != bones.size () || bones.empty ())
        {
            static const glm::mat4 none { 1.f };            // the texture cannot be empty

            glBindBuffer (GL_TEXTURE_BUFFER, bone_buffer);
            glBufferData (GL_TEXTURE_BUFFER, GLsizeiptr(std::max (bones.size (), std::size_t(1)) * sizeof(glm::mat4)), bones.empty () ? &none : bones.data (), GL_STREAM_DRAW);

            bones_on_gpu = bones.size ();
        }

        glActiveTexture (GL_TEXTURE0 + bones_unit);
        glBindTexture   (GL_TEXTURE_BUFFER, bone_texture);
        glTexBuffer     (GL_TEXTURE_BUFFER, GL_RGBA32F, bone_buffer);
    }

    void Renderer::upload_batches ()
    {
        const std::size_t bytes = std::size_t(batches.back ().first + batches.back ().count) * sizeof(glm::mat4);

        // Asking for new storage each time lets the driver keep drawing from the old one
        // instead of waiting for it. The matrices are written straight into it.

        glBindBuffer (GL_ARRAY_BUFFER, instance_buffer);
        glBufferData (GL_ARRAY_BUFFER, GLsizeiptr(bytes), nullptr, GL_STREAM_DRAW);

        auto * const matrices = static_cast< glm::mat4 * >(glMapBufferRange (GL_ARRAY_BUFFER, 0, GLsizeiptr(bytes), GL_MAP_WRITE_BIT | GL_MAP_INVALIDATE_BUFFER_BIT));

        if (!matrices) { log_error ("Renderer: cannot write %zu bytes of instances", bytes); return; }

        parallel_for (objects.size (), [&] (std::size_t begin, std::size_t end)
        {
            for (std::size_t i = begin; i < end; ++i) if (slots[i] != not_visible) matrices[slots[i]] = objects[i].model;
        });

        glUnmapBuffer (GL_ARRAY_BUFFER);
    }

    void Renderer::draw_batch (const Batch & batch)
    {
        batch.mesh->draw_instanced (instance_buffer, batch.first * sizeof(glm::mat4), std::int32_t(batch.count));

        ++draw_calls;
        triangles += unsigned(batch.mesh->get_index_count () / 3) * batch.count;
    }

    void Renderer::draw_shadows ()
    {
        shadows_ready = true;

        const Sun_Light   & sun         = frame.lighting.sun;
        const Environment & environment = frame.lighting.environment;

        if (!environment.shadows || sun.intensity <= 0.f) return;

        // The area in front of the camera, at the height of what it looks at.
        const glm::vec3 forward = -glm::vec3(glm::inverse (frame.view)[2]);
        const glm::vec3 center  = camera_position + forward * environment.shadow_distance * 0.6f;

        const glm::mat4 light_matrix = compute_shadow_projection (sun.direction, center, environment.shadow_distance, shadow_map.get_size ());

        // From clip space (-1..1) to texture coordinates (0..1).
        shadow_matrix = glm::translate (glm::mat4(1.f), glm::vec3(0.5f)) * glm::scale (glm::mat4(1.f), glm::vec3(0.5f)) * light_matrix;

        unsigned outside = 0;
        gather_batches (Frustum (light_matrix), outside);

        shadow_map   .bind ();
        shadow_shader.bind ();
        shadow_shader.set  ("light_matrix",  light_matrix);
        shadow_shader.set  ("bone_matrices", int(bones_unit));

        if (!batches.empty ())
        {
            upload_batches ();

            // Pushes the depth back a little, more on surfaces seen at an angle, so they do not shadow themselves.
            glEnable (GL_POLYGON_OFFSET_FILL);
            glPolygonOffset (1.5f, 2.f);

            for (const Batch & batch : batches) draw_batch (batch);

            glDisable (GL_POLYGON_OFFSET_FILL);
        }

        target.bind ();
    }

    void Renderer::flush (bool wireframe)
    {
        upload_bones ();

        if (!shadows_ready) draw_shadows ();

        gather_batches (frustum, culled);

        if (!batches.empty ()) upload_batches ();

        objects.clear ();

        if (batches.empty ()) return;

        shadow_map.bind_texture (shadow_unit);

        Render_Command::set_wireframe (wireframe);

        const Material * material = nullptr;

        for (const Batch & batch : batches)
        {
            if (batch.material != material)
            {
                material = batch.material;
                prepare_shader   (*material->shader);
                prepare_material (*material);
            }

            draw_batch (batch);
        }

        Render_Command::set_wireframe (false);
    }

    void Renderer::end_frame ()
    {
        target.resolve (0);

        glViewport (0, 0, frame.width, frame.height);

        Render_Command::set_depth_test (false);

        tone_shader.bind ();
        tone_shader.set  ("scene",    0);
        tone_shader.set  ("exposure", frame.lighting.environment.exposure);

        glBindVertexArray (empty_vao);
        glDrawArrays      (GL_TRIANGLES, 0, 3);

        Render_Command::set_depth_test (true);
    }

    void Renderer::prepare_shader (const Shader & shader)
    {
        shader.bind ();

        if (std::ranges::find (prepared_shaders, &shader) != prepared_shaders.end ()) return;

        const auto & [lights, sun, fog, environment] = frame.lighting;

        shader.set ("view_matrix",       frame.view);
        shader.set ("projection_matrix", frame.projection);
        shader.set ("camera_position",   camera_position);

        shader.set ("light_count", int(lights.size ()));

        for (std::size_t i = 0; i < lights.size (); ++i)
        {
            shader.set (light_uniforms[i * 3    ], lights[i].position);
            shader.set (light_uniforms[i * 3 + 1], to_linear (lights[i].color) * lights[i].intensity);
            shader.set (light_uniforms[i * 3 + 2], lights[i].radius);
        }

        shader.set ("sun_direction",     glm::normalize (sun.direction));
        shader.set ("sun_color",         to_linear (sun.color) * sun.intensity);
        shader.set ("shadows_enabled",   environment.shadows && sun.intensity > 0.f ? 1 : 0);
        shader.set ("shadow_matrix",     shadow_matrix);
        shader.set ("sky_color",         to_linear (environment.sky_color)    * environment.ambient);
        shader.set ("ground_color",      to_linear (environment.ground_color) * environment.ambient);

        shader.set ("fog_enabled",       fog.enabled ? 1 : 0);
        shader.set ("fog_start",         fog.start);
        shader.set ("fog_end",           fog.end);
        shader.set ("fog_color",         to_linear (fog.color));

        shader.set ("albedo_texture",    int(albedo_unit));
        shader.set ("shadow_map",        int(shadow_unit));
        shader.set ("bone_matrices",     int(bones_unit));

        prepared_shaders.push_back (&shader);
    }

    void Renderer::prepare_material (const Material & material)
    {
        const Shader & shader = *material.shader;

        shader.set ("material.color",     to_linear (material.color));
        shader.set ("material.uv_tiling", material.uv_tiling);
        shader.set ("material.metallic",  material.metallic);
        shader.set ("material.roughness", material.roughness);
        shader.set ("material.emission",  material.emission);

        (material.albedo ? *material.albedo : *white_texture).bind (albedo_unit);
    }

}
