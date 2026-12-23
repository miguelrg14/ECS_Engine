// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "editor/Workspace.hpp"
#include "renderer/Render_Target.hpp"
#include "renderer/Renderer.hpp"

#include <memory>

#include <glm/vec2.hpp>

namespace engine
{

    /// The material as it looks in a scene, on a shape that turns with the mouse. It has a renderer of its
    /// own, so the shader, the sky and the development of the image are the ones of the scene.
    class Material_Preview
    {
    public:

        enum class Shape { sphere, cube, plane, cylinder, selection, count };

        Shape shape          = Shape::sphere;
        bool  light_of_scene = false;                       // sun and sky of the open scene

    private:

        std::unique_ptr< Renderer > renderer;               // made the first time it is seen
        Color_Target                target;

        std::shared_ptr< Mesh > meshes[4];                  // the shapes, without the one of the selection

        float yaw       = 25.f, pitch     = 7.f;            // of the camera, in degrees
        float sun_yaw   = 50.f, sun_pitch = 40.f;           // where the sun is; never under the horizon
        float zoom      = 1.f;

    public:

        /// An item of `size` pixels. `selected` is the mesh of what is selected, or null.
        void draw  (Editor_Services & services, const Material & material, const Mesh * selected, const glm::vec2 & size);
        void reset ();

    private:

        void render (Editor_Services & services, const Material & material, const Mesh & mesh, int width, int height);
    };

}
