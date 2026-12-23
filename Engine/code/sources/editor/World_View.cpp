// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "World_View.hpp"

#include "Widgets.hpp"
#include "components.hpp"
#include "editor/Editor.hpp"
#include "systems/Render_System.hpp"

#include <algorithm>
#include <cmath>

namespace engine
{

    Sun_Angles to_angles (const glm::quat & rotation)
    {
        const glm::vec3 light = rotation * glm::vec3(0.f, 0.f, -1.f);

        return { glm::degrees (std::asin (std::clamp (-light.y, -1.f, 1.f))), glm::degrees (std::atan2 (-light.x, -light.z)) };
    }

    glm::quat to_rotation (const Sun_Angles & angles)
    {
        return glm::quat (glm::radians (glm::vec3(-angles.height, angles.direction, 0.f)));
    }

    void World_View::draw (bool & open)
    {
        if (!ui::begin_panel ("World", Icon::world, Tint::orange, &open)) { ui::end_panel (); return; }

        Registry & registry = services.registry;

        bool has_environment = false;
        registry.view< Environment_Component >().each ([&] (Environment_Component & ) { has_environment = true; });

        if (!has_environment)
        {
            ui::hint ("This scene has no environment: these values are not saved with it.");
            if (ui::big_button ("Add an environment", Icon::plus, Tint::teal, { -1.f, 0.f })) services.editor.create (Editor::Object::environment);
            ImGui::Spacing ();
        }

        auto & [environment, fog, clear_color] = services.render_system.get_environment ();

        if (ui::begin_card ("Sun", Icon::sun, Tint::orange))
        {
            Entity sun = null_entity;
            registry.view< Transform, Directional_Light >().each ([&] (Entity entity, const Transform & , const Directional_Light & ) { if (sun == null_entity) sun = entity; });

            if (sun == null_entity)
            {
                if (ui::big_button ("Add a sun", Icon::plus, Tint::orange, { -1.f, 0.f })) services.editor.create (Editor::Object::sun);
            }
            else
            {
                Transform         & transform = registry.get< Transform >(sun);
                Directional_Light & light     = registry.get< Directional_Light >(sun);

                Sun_Angles angles = to_angles (transform.rotation);

                bool changed = ui::slider ("Height",    angles.height,   -20.f,   89.f, "%.0f deg");
                changed     |= ui::slider ("Direction", angles.direction, -180.f, 180.f, "%.0f deg");

                if (changed) transform.rotation = to_rotation (angles);

                ui::slider     ("Intensity", light.intensity, 0.f, 10.f);
                ui::edit_color ("Color",     light.color);
            }
        }
        ui::end_card ();

        if (ui::begin_card ("Sky", Icon::world, Tint::blue))
        {
            ui::toggle ("Physical sky", environment.physical_sky);

            if (environment.physical_sky) ui::slider ("Brightness", environment.sky_brightness, 0.f, 5.f);
            else
            {
                ui::edit_color ("Sky",    environment.sky_color);
                ui::edit_color ("Ground", environment.ground_color);
                if (!fog.enabled) ui::edit_color ("Background", clear_color);
            }

            ui::slider ("Ambient light", environment.ambient, 0.f, 2.f);
        }
        ui::end_card ();

        if (ui::begin_card ("Fog", Icon::velocity, Tint::teal))
        {
            ui::toggle ("Enabled", fog.enabled);

            ImGui::BeginDisabled (!fog.enabled);
            ui::drag ("Starts at",  fog.start, 0.5f, 0.f, 1000.f, "%.0f");
            ui::drag ("Hides at",   fog.end,   0.5f, 1.f, 1000.f, "%.0f");
            if (!environment.physical_sky) ui::edit_color ("Color", fog.color);
            ImGui::EndDisabled ();

            fog.end = std::max (fog.end, fog.start + 1.f);
        }
        ui::end_card ();

        if (ui::begin_card ("Shadows", Icon::cube, Tint::violet))
        {
            ui::toggle ("Sun shadows", environment.shadows);
            ImGui::BeginDisabled (!environment.shadows);
            ui::slider ("Distance",    environment.shadow_distance, 5.f, 200.f, "%.0f");
            ImGui::EndDisabled ();

            ui::toggle ("Corners",     environment.occlusion);
            ImGui::BeginDisabled (!environment.occlusion);
            ui::slider ("Radius",      environment.occlusion_radius,   0.1f, 3.f);
            ui::slider ("Strength",    environment.occlusion_strength, 0.f,  4.f);
            ImGui::EndDisabled ();
        }
        ui::end_card ();

        if (ui::begin_card ("Image", Icon::camera, Tint::pink))
        {
            ui::slider ("Exposure", environment.exposure, 0.1f, 4.f);
            ui::slider ("Bloom",    environment.bloom,    0.f,  0.5f);
        }
        ui::end_card ();

        ui::end_panel ();
    }

}
