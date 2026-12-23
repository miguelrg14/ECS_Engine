// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "System.hpp"
#include "components/Environment_Component.hpp"
#include "renderer/Renderer.hpp"

#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

namespace engine
{

    class Window;

    /// Draws every entity with Transform + Mesh_Renderer through the Renderer,
    /// seen from the first active Transform + Camera_Component and lit by the
    /// Light_Components and the Directional_Light. It is the only place where the ECS
    /// and the renderer meet.
    ///
    /// Others can draw into the scene with add_pass (collider boxes, particles).
    class Render_System final : public System
    {
    public:

        /// Where the scene is drawn when it is not in the window.
        struct Output
        {
            std::uint32_t framebuffer = 0;
            int           width       = 1;
            int           height      = 1;
        };

    private:

        Renderer & renderer;
        Window   & window;

        std::optional< Output > output;

        Environment_Component own_environment;              // for scenes without one

        std::vector< std::function< void () > >               passes;
        std::vector< std::function< void (const Output &) > > screen_passes;

        bool       warned_no_camera = false;
        bool       wireframe        = false;

        Entity     current_camera = null_entity;

        std::optional< glm::mat4 > free_view;

    public:

        Render_System (Registry & registry, Renderer & renderer, Window & window);

        void execute (float delta_time) override;

    public:

        /// The one of the scene, or the system's own if the scene has none. Do not keep the reference.
        Environment_Component & get_environment ();

        bool        is_wireframe    () const { return wireframe; }
        void        set_wireframe   (bool enabled) { wireframe = enabled; }

        /// Called every frame after the objects are drawn and before tone mapping.
        void add_pass (std::function< void () > pass) { passes.push_back (std::move(pass)); }

        /// Called when the image is finished, to draw over it. Also when there is no camera.
        void add_screen_pass (std::function< void (const Output &) > pass) { screen_passes.push_back (std::move(pass)); }

        /// Looks from here instead of from a camera of the scene (editor), or from the camera again.
        void set_free_view (const std::optional< glm::mat4 > & view) { free_view = view; }

        /// The scene goes to a framebuffer, or to the window again.
        void set_output    (const std::optional< Output > & new_output) { output = new_output; }

        const std::optional< Output > & get_output () const { return output; }

        /// Camera used in the last frame, or null_entity.
        Entity      get_camera      () const { return current_camera; }

    private:

        Output choose_output () const;
        bool find_camera (float aspect, glm::mat4 & view, glm::mat4 & projection);
        void find_lights (const glm::vec3 & camera_position, Lighting & lighting);
    };

}
