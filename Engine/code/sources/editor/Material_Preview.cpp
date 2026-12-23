// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Material_Preview.hpp"

#include "Widgets.hpp"
#include "components.hpp"
#include "ecs/Registry.hpp"
#include "systems/Render_System.hpp"

#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/trigonometric.hpp>

#include <algorithm>
#include <cmath>

namespace engine
{

    namespace
    {

        /// The unit vector towards a place of the sky, or of the camera.
        glm::vec3 towards (float yaw, float pitch)
        {
            const float y = glm::radians (yaw), p = glm::radians (pitch);

            return { std::cos (p) * std::sin (y), std::sin (p), std::cos (p) * std::cos (y) };
        }

    }

    void Material_Preview::reset ()
    {
        yaw     = 25.f; pitch     = 7.f;
        sun_yaw = 50.f; sun_pitch = 40.f;
        zoom    = 1.f;
    }

    void Material_Preview::render (Editor_Services & services, const Material & material, const Mesh & mesh, int width, int height)
    {
        // Sixteen texels of shadow map: there are no shadows here, and the big ones take 64 MB.
        if (!renderer) renderer = std::make_unique< Renderer >(16, false);

        target.resize (width, height);

        Renderer::Frame frame;

        const float aspect   = float(width) / float(height);
        const float distance = 2.6f * zoom / std::min (aspect, 1.f);

        frame.view       = glm::lookAt (towards (yaw, pitch) * distance, glm::vec3(0.f), glm::vec3(0.f, 1.f, 0.f));
        frame.projection = glm::perspective (glm::radians (30.f), aspect, 0.05f, 50.f);
        frame.width      = width;
        frame.height     = height;
        frame.output     = target.get_buffer ();

        Environment & environment = frame.lighting.environment;
        Sun_Light   & sun         = frame.lighting.sun;

        sun = { -towards (sun_yaw, sun_pitch), glm::vec3(1.f, 0.96f, 0.9f), 3.f };

        if (light_of_scene)
        {
            environment = services.render_system.get_environment ().environment;
            sun.intensity = 0.f;                            // a scene without a sun has none here either

            services.registry.view< Transform, Directional_Light >().each ([&] (Entity, const Transform & transform, const Directional_Light & light)
            {
                if (sun.intensity <= 0.f) sun = { -glm::normalize (glm::vec3(transform.world[2])), light.color, light.intensity };
            });
        }

        environment.shadows   = false;
        environment.occlusion = false;
        frame.lighting.fog.enabled = false;

        // The shape fills one unit, in the middle.

        const Bounds    bounds = mesh.get_bounds ();
        const glm::vec3 size   = bounds.get_size ();
        const float     widest = std::max ({ size.x, size.y, size.z, 1e-4f });

        glm::mat4 model (1.f);

        if (shape == Shape::plane) model = glm::rotate (model, glm::radians (90.f), glm::vec3(1.f, 0.f, 0.f));        // facing the front

        // A sphere has no corners to turn: it can be nearer.
        const float fill = shape == Shape::sphere ? 1.05f : shape == Shape::cube ? 0.75f : 0.9f;

        model = glm::translate (glm::scale (model, glm::vec3(fill / widest)), -bounds.get_center ());

        renderer->begin_frame (frame);
        renderer->submit      (mesh, material, model);
        renderer->flush       ();
        renderer->end_frame   ();
    }

    void Material_Preview::draw (Editor_Services & services, const Material & material, const Mesh * selected, const glm::vec2 & size)
    {
        if (!meshes[0])
        {
            meshes[0] = Mesh::create_sphere   ();
            meshes[1] = Mesh::create_cube     ();
            meshes[2] = Mesh::create_plane    (1.f);
            meshes[3] = Mesh::create_cylinder ();
        }

        const ImVec2 corner = ImGui::GetCursorScreenPos ();
        const ImVec2 wanted (std::floor (std::max (size.x, 16.f)), std::floor (std::max (size.y, 16.f)));

        ImGui::InvisibleButton ("preview", wanted, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);

        const ImGuiIO & io      = ImGui::GetIO ();
        const bool      hovered = ImGui::IsItemHovered ();
        const bool      active  = ImGui::IsItemActive ();

        if (hovered) ImGui::SetItemKeyOwner (ImGuiKey_MouseWheelY);             // the window does not scroll

        if (hovered && io.MouseWheel != 0.f) zoom = std::clamp (zoom * std::pow (0.9f, io.MouseWheel), 0.5f, 2.5f);

        if (hovered && ImGui::IsMouseDoubleClicked (ImGuiMouseButton_Left)) reset ();
        else if (active && ImGui::IsMouseDragging (ImGuiMouseButton_Left, 0.f))
        {
            yaw  -= io.MouseDelta.x * 0.5f;
            pitch = std::clamp (pitch + io.MouseDelta.y * 0.5f, -85.f, 85.f);
        }

        if (active && ImGui::IsMouseDragging (ImGuiMouseButton_Right, 0.f))
        {
            light_of_scene = false;                                             // it cannot be moved
            sun_yaw       += io.MouseDelta.x * 0.6f;
            sun_pitch      = std::clamp (sun_pitch - io.MouseDelta.y * 0.6f, 4.f, 89.f);
        }

        if (!ImGui::IsItemVisible ()) return;

        const Mesh * mesh = shape == Shape::selection ? selected : meshes[std::size_t(shape)].get ();
        if (!mesh) mesh = meshes[0].get ();

        render (services, material, *mesh, int(wanted.x), int(wanted.y));

        ImDrawList & list  = *ImGui::GetWindowDrawList ();
        const float  round = ImGui::GetStyle ().ChildRounding;
        const ImVec2 end (corner.x + wanted.x, corner.y + wanted.y);

        // The first row of an OpenGL texture is the one at the bottom.
        list.AddImageRounded (ImTextureRef(ImTextureID(target.get_texture ())), corner, end, { 0.f, 1.f }, { 1.f, 0.f }, IM_COL32_WHITE, round);
        list.AddRect         (corner, end, ui::color (ui::theme ().accent, hovered ? 0.9f : 0.35f), round, ui::px (hovered ? 2.f : 1.f));

        if (!active) ImGui::SetItemTooltip ("Drag turns, right drag moves the sun, the wheel comes closer.\nDouble click: as at the start. A texture dropped here is the colour one.");
    }

}
