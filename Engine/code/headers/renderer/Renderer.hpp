// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "Ambient_Occlusion.hpp"
#include "Bloom.hpp"
#include "Frustum.hpp"
#include "Gpu_Timer.hpp"
#include "Lighting.hpp"
#include "Material.hpp"
#include "Mesh.hpp"
#include "Render_Target.hpp"
#include "Sky.hpp"
#include "core/Color.hpp"
#include "core/Job_System.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

namespace engine
{

    /// Draws meshes with materials. It knows nothing about entities. A frame is:
    ///
    ///     begin_frame   camera and lights; the sky, if it changed
    ///     submit        once per object: only records it
    ///     flush         shadow maps of the sun, ambient occlusion, the objects and the sky behind them
    ///     end_frame     bloom and tone mapping, from the HDR target to the window or to a texture
    ///
    /// flush skips what the camera (or the sun) does not see, groups the rest by shader,
    /// material and mesh, and draws each group with one instanced call: a thousand equal
    /// crates cost one draw call and one set of uniforms.
    class Renderer
    {
    public:

        static constexpr std::size_t max_lights    = 16;        // same numbers as in lit.frag
        static constexpr std::size_t cascade_count = 4;

        struct Frame
        {
            glm::mat4 view       { 1.f };
            glm::mat4 projection { 1.f };
            int       width      = 0;                           // of the output, in pixels
            int       height     = 0;
            std::uint32_t output = 0;                           // framebuffer; 0 is the window
            glm::vec3 clear_color { 0.f };
            Lighting  lighting;
        };

    private:

        struct Object
        {
            const Mesh     * mesh;
            const Material * material;
            glm::mat4        model;
        };

        /// Visible objects that share mesh and material. Their matrices are together in the
        /// instance buffer, from `first` on.
        struct Batch
        {
            const Mesh     * mesh;
            const Material * material;
            std::uint32_t    id;                                // position before sorting
            std::uint32_t    count;
            std::uint32_t    first;
        };

        static constexpr std::uint32_t not_visible = 0xFFFFFFFFu;

        Frame       frame;
        Frustum     frustum;
        glm::vec3   camera_position { 0.f };
        glm::vec3   sun_light       { 0.f };                    // that reaches the ground, linear
        bool        first_flush     = true;                     // of the frame
        bool        has_occlusion   = false;

        std::array< glm::mat4, cascade_count > shadow_matrices {};      // world to each shadow map, 0..1
        std::array< float,     cascade_count > shadow_texels   {};      // size of its texels in the world

        std::array< std::shared_ptr< Texture >, 4 > neutral_textures;   // one per Texture_Use
        std::uint32_t instance_buffer = 0;
        std::uint32_t empty_vao       = 0;                      // the full-screen triangle has no vertices

        Hdr_Target        target;
        Shadow_Map        shadow_map;
        Sky               sky;
        Ambient_Occlusion ambient_occlusion;
        Bloom             bloom;
        Gpu_Timer         gpu_timer;
        Shader            depth_shader;                         // shadow maps and ambient occlusion
        Shader            tone_shader;

        std::uint32_t bone_buffer   = 0;                        // bones of the frame, one object after another
        std::uint32_t bone_texture  = 0;                        // the shaders read them as a texture
        std::size_t   bones_on_gpu  = 0;

        std::vector< glm::mat4 >      bones;
        std::vector< Object >         objects;
        std::vector< Batch >          batches;                  // reused between frames to keep their memory
        std::vector< std::uint32_t >  slots;                    // per object: its batch and then its place in the instance buffer
        std::vector< std::uint32_t >  next_slot;                // per batch id
        std::vector< std::uint8_t >   shadow_done;              // per object: its shadow is complete in a nearer map
        Job_System                  * jobs = nullptr;
        std::vector< const Shader * > prepared_shaders;         // shaders that got this frame's uniforms
        std::vector< std::string >    light_uniforms;           // "lights[0].position"...
        std::vector< std::string >    cascade_uniforms;

        unsigned draw_calls = 0;
        unsigned triangles  = 0;
        unsigned submitted  = 0;
        unsigned culled     = 0;
        bool     measures   = true;                             // its work is in the profiler

    public:

        /// A second renderer, such as the one of a preview, has a small shadow map and does not measure.
        explicit Renderer (int shadow_map_size = 2048, bool measures = true);
       ~Renderer ();

        Renderer (const Renderer & ) = delete;
        Renderer & operator = (const Renderer & ) = delete;

        /// Shares the culling and the copy of the matrices between threads.
        void set_jobs    (Job_System * given_jobs) { jobs = given_jobs; }

        void begin_frame (const Frame & frame);

        /// Mesh and material must stay alive until flush. `bones` moves the vertices of a skinned
        /// mesh; they are copied. Objects with different bones still share a draw call.
        void submit      (const Mesh & mesh, const Material & material, const glm::mat4 & model_matrix, std::span< const glm::mat4 > bones = {});

        /// Draws everything submitted since the last flush. The first one of the frame also
        /// draws the shadow maps and the sky, so later ones (debug boxes) do not cast shadows.
        void flush       (bool wireframe = false);

        void end_frame   ();

    public:

        /// To measure other things that are drawn in the same frame.
        Gpu_Timer   & get_gpu_timer  ()       { return gpu_timer;  }

        const Frame & get_frame      () const { return frame;      }
        unsigned      get_draw_calls () const { return draw_calls; }        // shadows and ambient occlusion included
        unsigned      get_triangles  () const { return triangles;  }
        unsigned      get_submitted  () const { return submitted;  }
        unsigned      get_culled     () const { return culled;     }        // by the camera

    private:

        void        draw_shadows     ();
        void        draw_occlusion   ();
        void        draw_depth       (const glm::mat4 & matrix);
        bool        has_sky          () const;
        void        gather_batches   (const Frustum & visible, unsigned & rejected, const Frustum * shadow_area = nullptr);
        void        parallel_for     (std::size_t count, const Job_System::Loop_Body & body) const;
        void        upload_bones     ();
        void        upload_batches   ();
        void        draw_batch       (const Batch & batch);
        void        prepare_shader   (const Shader & shader);
        void        prepare_material (const Material & material);
    };

    /// Matrix that takes world positions to the shadow map of a light with that direction
    /// (clip space). It moves in whole texels, so the edges do not shimmer with the camera.
    glm::mat4 compute_shadow_projection (const glm::vec3 & direction, const glm::vec3 & center, float half_side, int map_size);

    /// Where each shadow map ends, in distance to the camera. The near ones are shorter, because there
    /// a texel covers more pixels: halfway between equal parts and equal proportions.
    std::array< float, Renderer::cascade_count > compute_cascade_ends (float near_distance, float far_distance);

    struct Sphere { glm::vec3 center; float radius; };

    /// Around what a camera sees between two distances. Its size does not depend on where the camera looks,
    /// so neither does the size of the shadow's texels.
    Sphere compute_view_sphere (const glm::mat4 & view, const glm::mat4 & projection, float from, float to);

}
