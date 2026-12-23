// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Inspector_View.hpp"

#include "Asset_Browser.hpp"
#include "Look.hpp"
#include "Widgets.hpp"
#include "components.hpp"
#include "editor/Editor.hpp"
#include "editor/Ui_Archive.hpp"
#include "renderer/Material.hpp"
#include "renderer/Mesh.hpp"
#include "scene/Scene.hpp"
#include "scene/Type_Registry.hpp"
#include "systems/Debug_UI_System.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <typeinfo>

namespace engine
{

    namespace
    {

        /// "Mesh Renderer", "Mesh_Renderer" and "mesh renderer" are the same.
        bool same_name (std::string_view a, std::string_view b)
        {
            const auto plain = [] (char c) { return c == '_' ? ' ' : char(std::tolower (std::uint8_t(c))); };

            return std::ranges::equal (a, b, [&] (char x, char y) { return plain (x) == plain (y); });
        }

        bool has_text (std::string_view text, std::string_view part)
        {
            return part.empty () || !std::ranges::search (text, part, [] (char a, char b) { return std::tolower (std::uint8_t(a)) == std::tolower (std::uint8_t(b)); }).empty ();
        }

    }

    void draw_material (Editor_Services & services, Thumbnails & thumbnails, Material & material)
    {
        Ui_Archive archive (services.registry, &services.resources, &thumbnails);

        archive.field ("color_map",    material.albedo,       Texture_Use::color   );
        archive.field ("normal_map",   material.normal_map,   Texture_Use::normal  );
        archive.field ("surface_map",  material.surface_map,  Texture_Use::surface );
        archive.field ("emission_map", material.emission_map, Texture_Use::emission);

        ui::edit_color ("Color",     material.color);
        ui::edit       ("Tiling",    material.uv_tiling);
        ui::slider     ("Relief",    material.normal_strength, 0.f, 3.f);
        ui::slider     ("Metallic",  material.metallic,        0.f, 1.f);
        ui::slider     ("Roughness", material.roughness,       0.f, 1.f);
        ui::slider     ("Emission",  material.emission,        0.f, 10.f);
    }

    void Inspector_View::draw (bool & open)
    {
        if (!ui::begin_panel ("Inspector", Icon::inspector, Tint::pink, &open)) { ui::end_panel (); return; }

        const Entity selected = services.debug_ui.get_selected ();

        if (assets.has_selected ())                    assets.draw_details ();
        else if (services.registry.valid (selected))   draw_entity (selected);
        else
        {
            const float size = ui::em () * 3.f;

            ImGui::Dummy         ({ 0.f, ui::em () * 2.f });
            ImGui::SetCursorPosX ((ImGui::GetWindowWidth () - size) * 0.5f);
            ui::draw_icon        (*ImGui::GetWindowDrawList (), Icon::inspector, ImGui::GetCursorScreenPos (), size, ui::color (Tint::pink, 0.5f));
            ImGui::Dummy         ({ size, size });
            ImGui::Dummy         ({ 0.f, ui::em () * 0.5f });
            ui::hint             ("Click something in the scene, in the hierarchy or in the assets to see it here.");
        }

        ui::end_panel ();
    }

    void Inspector_View::draw_entity (Entity entity)
    {
        draw_header (entity);

        if (!services.registry.valid (entity)) return;                      // deleted from the header

        // The title stays; the rest moves under it.

        ImGui::BeginChild ("components");

        draw_components (entity);
        draw_scripts    (entity);
        draw_add_menu   (entity);

        ImGui::EndChild ();
    }

    void Inspector_View::draw_header (Entity entity)
    {
        Registry & registry = services.registry;

        const Look   look   = look_of (registry, entity);
        const float  size   = ui::em () * 2.6f;
        const ImVec2 corner = ImGui::GetCursorScreenPos ();

        ImDrawList & list = *ImGui::GetWindowDrawList ();

        list.AddRectFilled (corner, { corner.x + size, corner.y + size }, ui::color (look.tint, 0.22f), ui::em () * 0.5f);
        ui::draw_icon      (list, look.icon, { corner.x + size * 0.2f, corner.y + size * 0.2f }, size * 0.6f, ui::color (look.tint));

        ImGui::Dummy    ({ size, size });
        ImGui::SameLine ();
        ImGui::BeginGroup ();

        std::string name = name_of (registry, entity);

        if (ui::edit_text ("##name", name, "Name"))
        {
            if (Name * component = registry.try_get< Name >(entity)) component->value = name;
            else                                                     registry.add< Name >(entity, name);
        }

        const float small = ui::em () * 1.35f;

        if (ui::icon_button ("focus", Icon::target, Tint::yellow, "Look at it (F)", false, small)) services.editor.focus ();
        ImGui::SameLine (0.f, 2.f);
        if (ui::icon_button ("duplicate", Icon::copy, Tint::blue, "Duplicate (Ctrl+D)", false, small)) services.editor.duplicate ();
        ImGui::SameLine (0.f, 2.f);
        if (ui::icon_button ("delete", Icon::trash, Tint::red, "Delete (Del)", false, small)) services.editor.remove_selected ();
        ImGui::SameLine ();

        if (const Prefab_Instance * prefab = registry.try_get< Prefab_Instance >(entity)) ImGui::TextColored (ui::color4 (Tint::teal), "%s", prefab->path.c_str ());
        else                                                                              ImGui::TextDisabled ("#%u", entity::index_of (entity));

        ImGui::EndGroup ();
        ImGui::Spacing  ();
    }

    void Inspector_View::draw_components (Entity entity)
    {
        Registry & registry = services.registry;

        const auto & inspectors = services.debug_ui.get_inspectors ();

        const Type_Registry::Component_Type * to_remove = nullptr;
        const Type_Registry::Component_Type * to_reset  = nullptr;

        for (const Type_Registry::Component_Type & type : services.types.components ())
        {
            if (!type.has (registry, entity) || type.name == "Name") continue;          // the name is at the top

            const Look look = look_of_component (type.name);

            bool more = false;

            if (ui::begin_card (to_label (type.name).c_str (), look.icon, look.tint, &more))
            {
                const auto given = std::ranges::find_if (inspectors, [&] (const Debug_UI_System::Inspector & inspector) { return same_name (inspector.label, type.name); });

                if (given != inspectors.end ()) given->draw (registry, entity);
                else if (!draw_own_editor (entity, type.name))
                {
                    Ui_Archive archive (registry, &services.resources, &thumbnails);
                    type.visit (registry, entity, archive);
                }
            }

            if (more) ImGui::OpenPopup ("options");

            if (ImGui::BeginPopup ("options"))
            {
                if (ui::menu_item (Icon::undo,  Tint::orange, "Default values")) to_reset  = &type;
                if (ui::menu_item (Icon::trash, Tint::red,    "Remove"))         to_remove = &type;
                ImGui::EndPopup ();
            }

            ui::end_card ();
        }

        // Editors of the game for components that are not registered.

        for (const Debug_UI_System::Inspector & inspector : inspectors)
        {
            const bool registered = std::ranges::any_of (services.types.components (), [&] (const Type_Registry::Component_Type & type) { return same_name (inspector.label, type.name); });

            if (registered || !inspector.has (registry, entity)) continue;

            const Look look = look_of_component (inspector.label);

            if (ui::begin_card (inspector.label.c_str (), look.icon, look.tint)) inspector.draw (registry, entity);

            ui::end_card ();
        }

        if (to_reset)
        {
            to_reset->remove (registry, entity);
            to_reset->add    (registry, entity);
            services.editor.mark_changed ();
        }

        if (to_remove)
        {
            to_remove->remove (registry, entity);
            services.editor.mark_changed ();
        }
    }

    bool Inspector_View::draw_own_editor (Entity entity, const std::string & type)
    {
        Registry & registry = services.registry;

        if (type == "Transform")
        {
            Transform & transform = registry.get< Transform >(entity);

            ui::edit ("Position", transform.position);

            // Edited as angles; written back only when they change, so it does not drift.
            glm::vec3 degrees = glm::degrees (glm::eulerAngles (transform.rotation));

            if (ui::edit ("Rotation", degrees, 0.5f)) transform.rotation = glm::quat (glm::radians (degrees));

            ui::edit ("Scale", transform.scale, 0.01f);

            if (registry.valid (transform.parent))
            {
                const Look look = look_of (registry, transform.parent);

                ui::property ("Parent");
                if (ui::big_button ((name_of (registry, transform.parent) + "###parent").c_str (), look.icon, look.tint)) services.debug_ui.set_selected (transform.parent);
            }

            return true;
        }

        if (type == "Mesh_Renderer")
        {
            Mesh_Renderer & mesh_renderer = registry.get< Mesh_Renderer >(entity);

            Ui_Archive archive (registry, &services.resources, &thumbnails);
            archive.field ("visible",  mesh_renderer.visible );
            archive.field ("mesh",     mesh_renderer.mesh    );
            archive.field ("material", mesh_renderer.material);

            if (mesh_renderer.mesh) ImGui::TextDisabled ("%d triangles", mesh_renderer.mesh->get_index_count () / 3);

            if (Material * material = mesh_renderer.material.get ())
            {
                if (ImGui::TreeNodeEx ("Material values", ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_DefaultOpen))
                {
                    draw_material (services, thumbnails, *material);
                    ui::hint ("Everything with this material changes too.");
                }
            }

            return true;
        }

        if (type == "Camera")
        {
            Camera_Component & camera = registry.get< Camera_Component >(entity);

            ui::toggle ("Active",        camera.active);
            ui::slider ("Field of view", camera.fov_degrees, 20.f, 120.f, "%.0f deg");
            ui::drag   ("Near",          camera.near_plane,  0.01f, 0.01f, 10.f);
            ui::drag   ("Far",           camera.far_plane,   1.f,   1.f,   1000.f, "%.0f");
            return true;
        }

        if (type == "Light")
        {
            Light_Component & light = registry.get< Light_Component >(entity);

            ui::edit_color ("Color",     light.color);
            ui::slider     ("Intensity", light.intensity, 0.f, 200.f, "%.0f");
            ui::slider     ("Radius",    light.radius,    1.f, 100.f, "%.0f");
            return true;
        }

        if (type == "Directional_Light")
        {
            Directional_Light & light = registry.get< Directional_Light >(entity);

            ui::edit_color ("Color",     light.color);
            ui::slider     ("Intensity", light.intensity, 0.f, 10.f);
            return true;
        }

        if (type == "Environment")
        {
            ui::hint ("Sky, fog, shadows and exposure are in the World window.");
            return true;
        }

        if (type == "Box_Collider")
        {
            Box_Collider & collider = registry.get< Box_Collider >(entity);

            ui::edit   ("Half size", collider.half_extents, 0.01f);
            ui::edit   ("Offset",    collider.offset,       0.01f);
            ui::toggle ("Trigger",   collider.is_trigger);
            ui::toggle ("Static",    collider.is_static);
            return true;
        }

        if (type == "Rigid_Body")
        {
            Rigid_Body & body = registry.get< Rigid_Body >(entity);

            ui::drag   ("Mass",        body.mass, 0.1f, 0.01f, 1000.f);
            ui::slider ("Friction",    body.friction,    0.f, 1.f);
            ui::slider ("Restitution", body.restitution, 0.f, 1.f);
            ui::toggle ("Kinematic",   body.is_kinematic);
            return true;
        }

        return false;
    }

    void Inspector_View::draw_scripts (Entity entity)
    {
        Script_Component * component = services.registry.try_get< Script_Component >(entity);

        if (!component) return;

        std::size_t to_remove = component->scripts.size ();

        for (std::size_t i = 0; i < component->scripts.size (); ++i)
        {
            Script * script = component->scripts[i].get ();

            if (!script) continue;

            const Type_Registry::Script_Type * type = services.types.find_script (*script);
            const std::string                  name = type ? type->name : typeid(*script).name ();

            ImGui::PushID (int(i));

            bool more = false;

            if (ui::begin_card (to_label (name).c_str (), Icon::script, look_of_script (name).tint, &more))
            {
                if (type)
                {
                    const float before = ImGui::GetCursorPosY ();

                    Ui_Archive archive (services.registry, &services.resources, &thumbnails);
                    type->visit (*script, archive);

                    if (ImGui::GetCursorPosY () == before) ui::hint ("This script has no values.");
                }
                else ui::hint ("This script is not registered: it cannot be edited or saved.");
            }

            if (more) ImGui::OpenPopup ("options");

            if (ImGui::BeginPopup ("options"))
            {
                if (ui::menu_item (Icon::trash, Tint::red, "Remove")) to_remove = i;
                ImGui::EndPopup ();
            }

            ui::end_card ();
            ImGui::PopID ();
        }

        if (to_remove < component->scripts.size ())
        {
            component->scripts.erase (component->scripts.begin () + std::ptrdiff_t(to_remove));
            services.editor.mark_changed ();
        }
    }

    void Inspector_View::draw_add_menu (Entity entity)
    {
        Registry & registry = services.registry;

        ImGui::Spacing ();

        if (ui::big_button ("Add component", Icon::plus, Tint::violet, { -1.f, ui::em () * 2.2f })) { filter[0] = 0; ImGui::OpenPopup ("add"); }

        ImGui::SetNextWindowSize ({ ui::em () * 17.f, ui::em () * 24.f });

        if (!ImGui::BeginPopup ("add")) return;

        if (ImGui::IsWindowAppearing ()) ImGui::SetKeyboardFocusHere ();

        ImGui::SetNextItemWidth (-1.f);
        ui::search ("filter", filter, sizeof(filter), "Search");

        ImGui::BeginChild ("types");

        ImGui::SeparatorText ("Components");

        for (const Type_Registry::Component_Type & type : services.types.components ())
        {
            const std::string label = to_label (type.name);
            const Look        look  = look_of_component (type.name);

            if (type.has (registry, entity) || !has_text (label, filter)) continue;

            if (ui::menu_item (look.icon, look.tint, label.c_str ())) { type.add (registry, entity); services.editor.mark_changed (); ImGui::CloseCurrentPopup (); }
        }

        ImGui::SeparatorText ("Scripts");

        for (const Type_Registry::Script_Type & type : services.types.scripts ())
        {
            const std::string label = to_label (type.name);

            if (!has_text (label, filter) || !ui::menu_item (Icon::script, look_of_script (type.name).tint, label.c_str ())) continue;

            if (!registry.has< Script_Component >(entity)) registry.add< Script_Component >(entity);

            registry.get< Script_Component >(entity).scripts.push_back (type.make ());

            services.editor.mark_changed ();
            ImGui::CloseCurrentPopup ();
        }

        ImGui::EndChild ();
        ImGui::EndPopup ();
    }

}
