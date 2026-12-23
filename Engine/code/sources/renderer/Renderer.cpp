// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "renderer/Renderer.hpp"
#include "core/Log.hpp"
#include "Screen_Pass.hpp"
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

        const char * const depth_vertex_shader = R"(
            #version 330 core
            layout(location = 0) in vec3 vertex_position;
            layout(location = 3) in mat4 model_matrix;
            layout(location = 7) in uvec4 joints;
            layout(location = 8) in vec4 weights;
            uniform samplerBuffer bone_matrices;
            uniform mat4 view_projection;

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

            void main () { gl_Position = view_projection * placement () * vec4(vertex_position, 1.0); }
        )";

        const char * const depth_fragment_shader = R"(
            #version 330 core
            void main () {}
        )";

        const char * const tone_fragment_shader = R"(
            #version 330 core
            uniform sampler2D scene;
            uniform sampler2D glow;
            uniform float     glow_amount;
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
                vec3 light = mix(texture(scene, uv).rgb, texture(glow, uv).rgb, glow_amount) * exposure;
                vec3 color = pow(aces (light), vec3(1.0 / 2.2));

                // Noise smaller than one step of 8 bits, so the sky does not show bands.
                float noise = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));

                fragment_color = vec4(color + (noise - 0.5) / 255.0, 1.0);
            }
        )";

        constexpr unsigned albedo_unit     = 0;
        constexpr unsigned shadow_unit     = 1;
        constexpr unsigned bones_unit      = 2;
        constexpr unsigned normal_unit     = 3;
        constexpr unsigned surface_unit    = 4;
        constexpr unsigned emission_unit   = 5;
        constexpr unsigned irradiance_unit = 6;
        constexpr unsigned reflection_unit = 7;
        constexpr unsigned occlusion_unit  = 8;
        constexpr unsigned sky_unit        = 9;

        /// How far behind an area, towards the sun, something can be and still cast its shadow there.
        constexpr float caster_distance = 100.f;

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
        const float depth = half_side + caster_distance;

        return glm::ortho (middle.x - half_side, middle.x + half_side,
                           middle.y - half_side, middle.y + half_side,
                           -middle.z - depth, -middle.z + depth) * orientation;
    }

    std::array< float, Renderer::cascade_count > compute_cascade_ends (float near_distance, float far_distance)
    {
        std::array< float, Renderer::cascade_count > ends {};

        for (std::size_t i = 0; i < ends.size (); ++i)
        {
            const float part         = float(i + 1) / float(ends.size ());
            const float equal_parts  = near_distance + (far_distance - near_distance) * part;
            const float proportional = near_distance * std::pow (far_distance / near_distance, part);

            ends[i] = (equal_parts + proportional) * 0.5f;
        }

        return ends;
    }

    Sphere compute_view_sphere (const glm::mat4 & view, const glm::mat4 & projection, float from, float to)
    {
        // Squared distance of a corner to the axis of the view, at distance 1.
        const float slope = 1.f / (projection[0][0] * projection[0][0]) + 1.f / (projection[1][1] * projection[1][1]);

        // On the axis, as far from the near corners as from the far ones; no further than the far side.
        const float center = std::min ((from + to) * 0.5f * (1.f + slope), to);
        const float radius = std::sqrt ((to - center) * (to - center) + to * to * slope);

        return { glm::vec3(glm::inverse (view) * glm::vec4(0.f, 0.f, -center, 1.f)), radius };
    }

    namespace
    {

        std::uint32_t create_vertex_array ()
        {
            GLuint id = 0;
            glGenVertexArrays (1, &id);
            return id;
        }

    }

    Renderer::Renderer (int shadow_map_size, bool given_measures)
    :
        empty_vao        (create_vertex_array ()),
        shadow_map       (shadow_map_size, int(cascade_count)),
        sky              (empty_vao),
        ambient_occlusion(empty_vao),
        bloom            (empty_vao),
        depth_shader     (depth_vertex_shader,  depth_fragment_shader, "depth"),
        tone_shader      (screen_vertex_shader, tone_fragment_shader,  "tone_mapping")
    {
        measures = given_measures;

        for (std::size_t i = 0; i < neutral_textures.size (); ++i) neutral_textures[i] = Texture::neutral (Texture_Use(i));

        glGenBuffers      (1, &instance_buffer);
        glGenBuffers      (1, &bone_buffer);
        glGenTextures     (1, &bone_texture);

        for (std::size_t i = 0; i < max_lights; ++i)
        {
            const std::string light = "lights[" + std::to_string (i) + "].";

            light_uniforms.push_back (light + "position");
            light_uniforms.push_back (light + "color");
            light_uniforms.push_back (light + "radius");
        }

        for (std::size_t i = 0; i < cascade_count; ++i)
        {
            cascade_uniforms.push_back ("shadow_matrices[" + std::to_string (i) + "]");
            cascade_uniforms.push_back ("shadow_texels["   + std::to_string (i) + "]");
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
        first_flush     = true;
        has_occlusion   = false;

        if (frame.lighting.lights.size () > max_lights) frame.lighting.lights.resize (max_lights);

        objects         .clear ();
        prepared_shaders.clear ();
        bones           .clear ();
        bones_on_gpu = 0;

        draw_calls = 0;
        triangles  = 0;
        submitted  = 0;
        culled     = 0;

        const auto & [lights, sun, fog, environment] = frame.lighting;

        sun_light = to_linear (sun.color) * sun.intensity;

        Sky::Settings settings;
        settings.physical      = has_sky ();
        settings.sky_color     = to_linear (environment.sky_color);
        settings.ground_color  = to_linear (environment.ground_color);
        settings.brightness    = settings.physical ? environment.sky_brightness : 1.f;

        if (settings.physical)
        {
            settings.sun_direction = glm::normalize (sun.direction);
            settings.sun_light     = sun_light;

            sun_light *= sun_light_through_air (sun.direction);
        }

        if (measures) gpu_timer.begin_frame ();

        {
            const Gpu_Scope scope (gpu_timer, "Update sky");
            sky.update (settings);
        }

        target.resize (std::max (frame.width, 1), std::max (frame.height, 1));
        target.bind   ();

        Render_Command::set_clear_color (glm::vec4(to_linear (frame.clear_color), 1.f));
        Render_Command::clear ();
    }

    bool Renderer::has_sky () const
    {
        return frame.lighting.environment.physical_sky && frame.lighting.sun.intensity > 0.f;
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

    void Renderer::gather_batches (const Frustum & visible, unsigned & rejected, const Frustum * shadow_area)
    {
        const Profile_Scope scope ("Culling");

        slots.resize (objects.size ());

        parallel_for (objects.size (), [&] (std::size_t begin, std::size_t end)
        {
            for (std::size_t i = begin; i < end; ++i)
            {
                const Bounds & bounds = objects[i].mesh->get_bounds ();

                if (shadow_area && shadow_done[i]) { slots[i] = not_visible; continue; }

                slots[i] = visible.sees (bounds, objects[i].model) ? 0 : not_visible;

                if (shadow_area && slots[i] != not_visible) shadow_done[i] = shadow_area->encloses (bounds, objects[i].model);
            }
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
        const Profile_Scope scope ("Copy matrices");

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

    void Renderer::draw_depth (const glm::mat4 & matrix)
    {
        depth_shader.bind ();
        depth_shader.set  ("view_projection", matrix);
        depth_shader.set  ("bone_matrices",   int(bones_unit));

        for (const Batch & batch : batches) draw_batch (batch);
    }

    void Renderer::draw_shadows ()
    {
        const Environment & environment = frame.lighting.environment;

        if (!environment.shadows || sun_light == glm::vec3(0.f)) return;

        const Gpu_Scope scope (gpu_timer, "Shadows");

        // The near plane, from the projection; the first centimetres are of no use.
        const float near_distance = std::max (frame.projection[3][2] / (frame.projection[2][2] - 1.f), 0.5f);
        const auto  ends          = compute_cascade_ends (near_distance, std::max (environment.shadow_distance, near_distance * 2.f));

        // Pushes the depth back a little, more on surfaces seen at an angle, so they do not shadow
        // themselves. What is nearer to the sun than the map stays at its edge instead of being cut.
        glEnable (GL_POLYGON_OFFSET_FILL);
        glEnable (GL_DEPTH_CLAMP);
        glPolygonOffset (1.5f, 2.f);

        shadow_done.assign (objects.size (), 0);

        for (std::size_t i = 0; i < cascade_count; ++i)
        {
            const Sphere    area   = compute_view_sphere (frame.view, frame.projection, i == 0 ? 0.f : ends[i - 1], ends[i]);
            const glm::mat4 matrix = compute_shadow_projection (frame.lighting.sun.direction, area.center, area.radius, shadow_map.get_size ());

            // From clip space (-1..1) to texture coordinates (0..1).
            shadow_matrices[i] = glm::translate (glm::mat4(1.f), glm::vec3(0.5f)) * glm::scale (glm::mat4(1.f), glm::vec3(0.5f)) * matrix;
            shadow_texels  [i] = 2.f * area.radius / float(shadow_map.get_size ());

            // The shader reads the first map that contains a point, without its last texels. A shadow falls
            // along the direction of the light, so what is inside that area does not need the next maps.
            const float     used = 1.f - 16.f / float(shadow_map.get_size ());
            const Frustum   used_area (glm::scale (glm::mat4(1.f), glm::vec3(1.f / used, 1.f / used, 1.f)) * matrix);

            unsigned outside = 0;
            gather_batches (Frustum (matrix), outside, &used_area);

            shadow_map.bind (int(i));

            if (batches.empty ()) continue;

            upload_batches ();
            draw_depth     (matrix);
        }

        glDisable (GL_DEPTH_CLAMP);
        glDisable (GL_POLYGON_OFFSET_FILL);
    }

    void Renderer::draw_occlusion ()
    {
        const Environment & environment = frame.lighting.environment;

        const Gpu_Scope scope (gpu_timer, "Ambient occlusion");

        has_occlusion = true;

        ambient_occlusion.resize      (std::max (frame.width, 1), std::max (frame.height, 1));
        ambient_occlusion.begin_depth ();
        draw_depth                    (frame.projection * frame.view);
        ambient_occlusion.compute     (frame.projection, environment.occlusion_radius, environment.occlusion_strength);
    }

    void Renderer::flush (bool wireframe)
    {
        const bool is_first = std::exchange (first_flush, false);

        upload_bones ();

        if (is_first) draw_shadows ();

        gather_batches (frustum, culled);

        if (!batches.empty ()) upload_batches ();

        objects.clear ();

        if (is_first && !wireframe && !batches.empty () && frame.lighting.environment.occlusion) draw_occlusion ();

        const Gpu_Scope scope (gpu_timer, is_first ? "Objects" : "Extra pass");

        target.bind ();

        // The effects use the first texture units for themselves.
        shadow_map       .bind_texture (shadow_unit);
        sky              .bind         (sky_unit, irradiance_unit, reflection_unit);
        ambient_occlusion.bind_texture (occlusion_unit);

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

        if (is_first && has_sky ())
        {
            const Gpu_Scope sky_scope (gpu_timer, "Sky");
            sky.draw_background (frame.view, frame.projection, frame.lighting.fog.enabled);
        }
    }

    void Renderer::end_frame ()
    {
        const Gpu_Scope scope (gpu_timer, "Post-processing");

        const float         glow  = std::clamp (frame.lighting.environment.bloom, 0.f, 1.f);
        const std::uint32_t scene = target.resolve (0);

        if (glow > 0.f)
        {
            const Gpu_Scope bloom_scope (gpu_timer, "Bloom");
            bloom.resize  (std::max (frame.width, 1), std::max (frame.height, 1));
            bloom.compute (scene, 1);
        }

        glActiveTexture   (GL_TEXTURE0);
        glBindTexture     (GL_TEXTURE_2D, scene);
        glBindFramebuffer (GL_FRAMEBUFFER, frame.output);
        glViewport        (0, 0, frame.width, frame.height);

        Render_Command::set_depth_test (false);

        tone_shader.bind ();
        tone_shader.set  ("scene",       0);
        tone_shader.set  ("glow",        1);
        tone_shader.set  ("glow_amount", glow);
        tone_shader.set  ("exposure",    frame.lighting.environment.exposure);

        draw_screen_triangle (empty_vao);

        Render_Command::set_depth_test (true);

        glBindFramebuffer (GL_FRAMEBUFFER, 0);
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
        shader.set ("sun_color",         sun_light);
        shader.set ("shadows_enabled",   environment.shadows && sun_light != glm::vec3(0.f) ? 1 : 0);
        shader.set ("shadow_distance",   environment.shadow_distance);
        shader.set ("show_cascades",     environment.show_cascades ? 1 : 0);

        for (std::size_t i = 0; i < cascade_count; ++i)
        {
            shader.set (cascade_uniforms[i * 2    ], shadow_matrices[i]);
            shader.set (cascade_uniforms[i * 2 + 1], shadow_texels  [i]);
        }

        shader.set ("ambient",           environment.ambient);
        shader.set ("occlusion_enabled", has_occlusion ? 1 : 0);
        shader.set ("screen_size",       glm::vec2(float(frame.width), float(frame.height)));

        shader.set ("fog_enabled",       fog.enabled ? 1 : 0);
        shader.set ("fog_from_sky",      has_sky () ? 1 : 0);
        shader.set ("fog_start",         fog.start);
        shader.set ("fog_end",           fog.end);
        shader.set ("fog_color",         to_linear (fog.color));

        shader.set ("albedo_texture",    int(albedo_unit));
        shader.set ("normal_map",        int(normal_unit));
        shader.set ("surface_map",       int(surface_unit));
        shader.set ("emission_map",      int(emission_unit));
        shader.set ("shadow_map",        int(shadow_unit));
        shader.set ("sky_map",           int(sky_unit));
        shader.set ("irradiance_map",    int(irradiance_unit));
        shader.set ("reflection_map",    int(reflection_unit));
        shader.set ("occlusion_map",     int(occlusion_unit));
        shader.set ("bone_matrices",     int(bones_unit));

        prepared_shaders.push_back (&shader);
    }

    void Renderer::prepare_material (const Material & material)
    {
        const Shader & shader = *material.shader;

        shader.set ("material.color",            to_linear (material.color));
        shader.set ("material.uv_tiling",        material.uv_tiling);
        shader.set ("material.normal_strength",  material.normal_map ? material.normal_strength : 0.f);
        shader.set ("material.metallic",         material.metallic);
        shader.set ("material.roughness",        material.roughness);
        shader.set ("material.emission",         material.emission);
        shader.set ("material.has_emission_map", material.emission_map ? 1 : 0);

        const auto bind = [this] (const std::shared_ptr< Texture > & texture, Texture_Use use, unsigned unit)
        {
            (texture ? *texture : *neutral_textures[std::size_t(use)]).bind (unit);
        };

        bind (material.albedo,       Texture_Use::color,    albedo_unit  );
        bind (material.normal_map,   Texture_Use::normal,   normal_unit  );
        bind (material.surface_map,  Texture_Use::surface,  surface_unit );
        bind (material.emission_map, Texture_Use::emission, emission_unit);
    }

}
