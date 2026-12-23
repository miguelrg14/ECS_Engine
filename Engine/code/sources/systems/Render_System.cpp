// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "systems/Render_System.hpp"

#include "components/Animator.hpp"
#include "components/Camera_Component.hpp"
#include "components/Light_Component.hpp"
#include "components/Mesh_Renderer.hpp"
#include "components/Scene_Tags.hpp"
#include "components/Transform.hpp"
#include "core/Log.hpp"
#include "core/Window.hpp"
#include "renderer/Render_Command.hpp"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/matrix.hpp>

#include <algorithm>

namespace engine
{

    Render_System::Render_System (Registry & given_registry, Renderer & given_renderer, Window & given_window)
    :
        System  ("Render_System", Priority::render, given_registry),
        renderer(given_renderer),
        window  (given_window  )
    {
    }

    void Render_System::execute (float )
    {
        const Output place = choose_output ();

        Renderer::Frame frame;

        if (!find_camera (float(place.width) / float(place.height), frame.view, frame.projection))
        {
            if (!warned_no_camera)
            {
                log_warning ("Render_System: no entity with Transform + an active Camera_Component; nothing is drawn");
                warned_no_camera = true;
            }

            Render_Command::set_output (place.framebuffer, place.width, place.height);
            Render_Command::set_clear_color (glm::vec4(get_environment ().clear_color, 1.f));
            Render_Command::clear ();
            for (auto & pass : screen_passes) pass (place);
            Render_Command::set_output (0, int(window.get_width ()), int(window.get_height ()));
            return;
        }

        const auto & [environment, fog, clear_color] = get_environment ();

        frame.width                = place.width;
        frame.height               = place.height;
        frame.output               = place.framebuffer;
        frame.clear_color          = fog.enabled ? fog.color : clear_color;
        frame.lighting.fog         = fog;
        frame.lighting.environment = environment;

        find_lights (glm::vec3(glm::inverse (frame.view)[3]), frame.lighting);

        renderer.set_jobs    (get_jobs ());
        renderer.begin_frame (frame);

        registry.view< Transform, Mesh_Renderer >().each ([this] (Entity entity, const Transform & transform, const Mesh_Renderer & mesh_renderer)
        {
            if (mesh_renderer.visible && mesh_renderer.mesh && mesh_renderer.material && !registry.has< Editor_Hidden >(entity))
            {
                const Animator * animator = mesh_renderer.mesh->is_skinned () ? registry.try_get< Animator >(entity) : nullptr;

                if (animator) renderer.submit (*mesh_renderer.mesh, *mesh_renderer.material, transform.world, animator->bones);
                else          renderer.submit (*mesh_renderer.mesh, *mesh_renderer.material, transform.world);
            }
        });

        renderer.flush (wireframe);

        for (auto & pass : passes) pass ();

        renderer.end_frame ();

        for (auto & pass : screen_passes) pass (place);
    }

    Environment_Component & Render_System::get_environment ()
    {
        Environment_Component * found = nullptr;

        registry.view< Environment_Component >().each ([&found] (Environment_Component & component) { if (!found) found = &component; });

        return found ? *found : own_environment;
    }

    Render_System::Output Render_System::choose_output () const
    {
        Output place = output.value_or (Output{ 0, int(window.get_width ()), int(window.get_height ()) });

        // Minimized.
        place.width  = std::max (place.width,  1);
        place.height = std::max (place.height, 1);

        return place;
    }

    bool Render_System::find_camera (float aspect, glm::mat4 & view, glm::mat4 & projection)
    {
        current_camera = null_entity;

        if (free_view)
        {
            view       = *free_view;
            projection = glm::perspective (glm::radians (60.f), aspect, 0.1f, 300.f);
            return true;
        }

        registry.view< Transform, Camera_Component >().each ([&] (Entity entity, const Transform & transform, const Camera_Component & camera)
        {
            if (current_camera != null_entity || !camera.active) return;

            current_camera = entity;

            // The view matrix is the inverse of the camera's placement in the world.
            // Scale is removed so a scaled parent does not distort the view.
            glm::mat4 placement = transform.world;
            placement[0] = glm::vec4(glm::normalize (glm::vec3(placement[0])), 0.f);
            placement[1] = glm::vec4(glm::normalize (glm::vec3(placement[1])), 0.f);
            placement[2] = glm::vec4(glm::normalize (glm::vec3(placement[2])), 0.f);

            view       = glm::inverse (placement);
            projection = glm::perspective
            (
                glm::radians (camera.fov_degrees), aspect, camera.near_plane, camera.far_plane
            );
        });

        return current_camera != null_entity;
    }

    void Render_System::find_lights (const glm::vec3 & camera_position, Lighting & lighting)
    {
        registry.view< Transform, Light_Component >().each ([&] (Entity entity, const Transform & transform, const Light_Component & light)
        {
            if (registry.has< Editor_Hidden >(entity)) return;

            lighting.lights.push_back ({ transform.get_world_position (), light.color, light.intensity, light.radius });
        });

        if (lighting.lights.size () > Renderer::max_lights)
        {
            std::ranges::sort (lighting.lights, {}, [&] (const Point_Light & light) { return glm::distance (light.position, camera_position); });
        }

        registry.view< Transform, Directional_Light >().each ([&] (Entity entity, const Transform & transform, const Directional_Light & light)
        {
            if (lighting.sun.intensity > 0.f || registry.has< Editor_Hidden >(entity)) return;

            lighting.sun = { -glm::normalize (glm::vec3(transform.world[2])), light.color, light.intensity };
        });
    }

}
