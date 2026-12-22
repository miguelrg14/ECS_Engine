// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "renderer/Renderer.hpp"
#include "renderer/Render_Command.hpp"

#include <glad/glad.h>

#include <algorithm>
#include <cstddef>
#include <functional>
#include <map>
#include <utility>

namespace engine
{

    Renderer::Renderer ()
    :
        white_texture(Texture::from_color ({ 1.f, 1.f, 1.f, 1.f }))
    {
        glGenBuffers (1, &instance_buffer);

        Render_Command::set_depth_test (true);
    }

    Renderer::~Renderer ()
    {
        glDeleteBuffers (1, &instance_buffer);
    }

    void Renderer::begin_frame (const Camera & camera, const Point_Light & frame_light, const Fog & frame_fog)
    {
        begin_frame (camera.get_view (), camera.get_projection (), frame_light, frame_fog);
    }

    void Renderer::begin_frame (const glm::mat4 & frame_view, const glm::mat4 & frame_projection, const Point_Light & frame_light, const Fog & frame_fog)
    {
        view       = frame_view;
        projection = frame_projection;
        frustum    = Frustum (projection * view);
        light      = frame_light;
        fog        = frame_fog;

        objects         .clear ();
        prepared_shaders.clear ();

        draw_calls = 0;
        triangles  = 0;
        submitted  = 0;
        culled     = 0;
    }

    void Renderer::submit (const Mesh & mesh, const Material & material, const glm::mat4 & model_matrix)
    {
        if (!material.shader) return;

        objects.push_back ({ &mesh, &material, model_matrix });
        ++submitted;
    }

    std::size_t Renderer::gather_batches ()
    {
        // Few pairs of mesh and material against many objects: a small map finds the batch,
        // and most objects belong to the same batch as the one before.

        std::map< std::pair< const Material *, const Mesh * >, std::size_t > found;

        std::size_t count   = 0;
        Batch     * current = nullptr;

        for (const Object & object : objects)
        {
            if (!frustum.sees (object.mesh->get_bounds (), object.model)) { ++culled; continue; }

            if (!current || current->mesh != object.mesh || current->material != object.material)
            {
                const auto [entry, is_new] = found.try_emplace ({ object.material, object.mesh }, count);

                if (is_new)
                {
                    if (count == batches.size ()) batches.emplace_back ();

                    batches[count].mesh     = object.mesh;
                    batches[count].material = object.material;
                    batches[count].models.clear ();
                    ++count;
                }

                current = &batches[entry->second];
            }

            current->models.push_back (object.model);
        }

        objects.clear ();

        // Shader changes cost the most, then materials.
        std::sort (batches.begin (), batches.begin () + std::ptrdiff_t(count), [] (const Batch & a, const Batch & b)
        {
            const std::less<> before;

            if (a.material->shader != b.material->shader) return before (a.material->shader.get (), b.material->shader.get ());
            if (a.material         != b.material)         return before (a.material, b.material);

            return before (a.mesh, b.mesh);
        });

        return count;
    }

    void Renderer::flush ()
    {
        const std::size_t count = gather_batches ();

        if (count == 0) return;

        // Every matrix goes to one buffer, batch after batch. Asking for new storage each time
        // lets the driver keep drawing from the old one instead of waiting for it.

        std::size_t total = 0;
        for (std::size_t i = 0; i < count; ++i) total += batches[i].models.size ();

        glBindBuffer (GL_ARRAY_BUFFER, instance_buffer);
        glBufferData (GL_ARRAY_BUFFER, GLsizeiptr(total * sizeof(glm::mat4)), nullptr, GL_STREAM_DRAW);

        std::size_t offset = 0;

        for (std::size_t i = 0; i < count; ++i)
        {
            const std::size_t bytes = batches[i].models.size () * sizeof(glm::mat4);

            glBufferSubData (GL_ARRAY_BUFFER, GLintptr(offset), GLsizeiptr(bytes), batches[i].models.data ());
            offset += bytes;
        }

        offset = 0;

        const Material * material = nullptr;

        for (std::size_t i = 0; i < count; ++i)
        {
            const Batch & batch = batches[i];

            if (batch.material != material)
            {
                material = batch.material;
                prepare_shader   (*material->shader);
                prepare_material (*material);
            }

            const auto instances = std::int32_t(batch.models.size ());

            batch.mesh->draw_instanced (instance_buffer, offset, instances);

            offset += batch.models.size () * sizeof(glm::mat4);

            ++draw_calls;
            triangles += unsigned(batch.mesh->get_index_count () / 3) * unsigned(instances);
        }
    }

    void Renderer::prepare_shader (const Shader & shader)
    {
        shader.bind ();

        if (std::ranges::find (prepared_shaders, &shader) != prepared_shaders.end ()) return;

        // Lighting is computed in eye space, so the light is moved there once per frame.

        const glm::vec3 light_view_position = glm::vec3(view * glm::vec4(light.position, 1.f));

        shader.set ("view_matrix",       view);
        shader.set ("projection_matrix", projection);
        shader.set ("light.position",    light_view_position);
        shader.set ("light.color",       light.color);
        shader.set ("fog_enabled",       fog.enabled ? 1 : 0);
        shader.set ("fog_start",         fog.start);
        shader.set ("fog_end",           fog.end);
        shader.set ("fog_color",         fog.color);
        shader.set ("albedo_texture",    0);

        prepared_shaders.push_back (&shader);
    }

    void Renderer::prepare_material (const Material & material)
    {
        const Shader & shader = *material.shader;

        shader.set ("material.color",     material.color);
        shader.set ("material.uv_tiling", material.uv_tiling);
        shader.set ("material.ambient",   material.ambient);
        shader.set ("material.diffuse",   material.diffuse);
        shader.set ("material.specular",  material.specular);
        shader.set ("material.shininess", material.shininess);
        shader.set ("material.lit",       material.receives_lighting ? 1 : 0);

        (material.albedo ? *material.albedo : *white_texture).bind (0);
    }

}
