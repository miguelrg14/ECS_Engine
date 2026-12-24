// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Inspector_View.hpp"

#include "resources/Resource_Manager.hpp"
#include "core/Code_Place.hpp"
#include "scripting/Lua_Script.hpp"
#include "components/Scene_Folder.hpp"
#include "Asset_Drag.hpp"

#include "Asset_Browser.hpp"
#include "Look.hpp"
#include "Widgets.hpp"
#include "components.hpp"
#include "editor/Actions.hpp"
#include "editor/Editor.hpp"
#include "editor/Ui_Archive.hpp"
#include "renderer/Material.hpp"
#include "renderer/Mesh.hpp"
#include "scene/Scene.hpp"
#include "scene/Type_Registry.hpp"
#include "core/Project.hpp"
#include "systems/Debug_UI_System.hpp"
#include "systems/Ui_System.hpp"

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

    namespace
    {

        /// The name of a layer, or its number if the project has no name for it.
        std::string name_of_layer (const Collision_Layers & layers, int layer)
        {
            const bool has_name = layer >= 0 && layer < Collision_Layers::count && !layers.names[std::size_t(layer)].empty ();
            return has_name ? layers.names[std::size_t(layer)] : "Layer " + std::to_string (layer);
        }

        void draw_layer (const Collision_Layers & layers, int & layer)
        {
            ui::property ("Layer");

            if (!ImGui::BeginCombo ("##layer", name_of_layer (layers, layer).c_str ())) return;

            for (int i = 0; i < Collision_Layers::count; ++i)
            {
                if (layers.names[std::size_t(i)].empty () && i != layer) continue;
                if (ImGui::Selectable (name_of_layer (layers, i).c_str (), i == layer)) layer = i;
            }

            ImGui::Separator ();
            ui::hint         ("Layers are made in the Project window.");
            ImGui::EndCombo  ();
        }

    }

    void draw_material_colour (Ui_Archive & archive, Material & material)
    {
        archive.field  ("color_map", material.albedo, Texture_Use::color);
        ui::edit_color ("Color",     material.color);
        ui::edit       ("Tiling",    material.uv_tiling);
    }

    void draw_material_relief (Ui_Archive & archive, Material & material)
    {
        archive.field ("normal_map", material.normal_map, Texture_Use::normal);
        ui::slider    ("Relief",     material.normal_strength, 0.f, 3.f);
    }

    void draw_material_surface (Ui_Archive & archive, Material & material)
    {
        archive.field ("surface_map", material.surface_map, Texture_Use::surface);
        ui::slider    ("Metallic",    material.metallic,  0.f, 1.f);
        ui::slider    ("Roughness",   material.roughness, 0.f, 1.f);
    }

    void draw_material_light (Ui_Archive & archive, Material & material)
    {
        archive.field ("emission_map", material.emission_map, Texture_Use::emission);
        ui::slider    ("Emission",     material.emission, 0.f, 10.f);
    }

    void draw_material (Editor_Services & services, Thumbnails & thumbnails, Material & material)
    {
        Ui_Archive archive (services.registry, &services.resources, &thumbnails);

        draw_material_colour  (archive, material);
        draw_material_relief  (archive, material);
        draw_material_surface (archive, material);
        draw_material_light   (archive, material);
    }

    void Inspector_View::draw (bool & open)
    {
        if (!ui::begin_panel ("Inspector", Icon::inspector, Tint::pink, &open)) { ui::end_panel (); return; }

        const Entity selected = services.debug_ui.get_selected ();

        // A script on its way to an object: the object has to be there to receive it.
        const bool receives = is_dragging (Asset_Type::script) && services.registry.valid (selected);

        if (assets.has_selected () && !receives)       assets.draw_details ();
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

        if (services.registry.valid (selected))
        {
            if (const auto asset = accept_asset_anywhere (Asset_Type::script)) add_script_file (services, asset->path, services.debug_ui.get_selection ());
        }

        ui::end_panel ();
    }

    void Inspector_View::draw_entity (Entity entity)
    {
        others.clear ();
        for (const Entity other : services.debug_ui.get_selection ()) if (other != entity && services.registry.valid (other)) others.push_back (other);

        draw_header (entity);

        if (!services.registry.valid (entity)) return;                      // deleted from the header

        // The title stays; the rest moves under it.

        ImGui::BeginChild ("components");

        // With several, what changes in this one is given to the rest.

        const std::string before = others.empty () ? "" : services.scene.values_of (entity);

        draw_prefab     (entity);
        draw_components (entity);
        draw_scripts    (entity);

        if (!others.empty ()) services.scene.share_changes (entity, before, others);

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

        if (!others.empty ())
        {
            ImGui::PushFont    (ui::bold (), ImGui::GetStyle ().FontSizeBase * 1.1f);
            ImGui::Text        ("%zu objects", others.size () + 1);
            ImGui::PopFont     ();
        }
        else if (ui::edit_text ("##name", name, "Name"))
        {
            if (Name * component = registry.try_get< Name >(entity)) component->value = name;
            else                                                     registry.add< Name >(entity, name);
        }

        const float small = ui::em () * 1.35f;

        if (ui::icon_button ("focus", Icon::target, Tint::yellow, services.actions.get_help ("edit.focus", "Look at it").c_str (), false, small)) services.editor.focus ();
        ImGui::SameLine (0.f, ui::px (2.f));
        if (ui::icon_button ("duplicate", Icon::copy, Tint::blue, services.actions.get_help ("edit.duplicate").c_str (), false, small)) services.editor.duplicate ();
        ImGui::SameLine (0.f, ui::px (2.f));
        if (ui::icon_button ("delete", Icon::trash, Tint::red, services.actions.get_help ("edit.delete").c_str (), false, small)) services.editor.remove_selected ();
        ImGui::SameLine ();

        if (others.empty ()) ImGui::TextDisabled ("#%u", entity::index_of (entity));
        else                 ImGui::TextDisabled ("Values of %s", name.c_str ());

        ImGui::EndGroup ();
        ImGui::Spacing  ();
    }

    void Inspector_View::draw_prefab (Entity entity)
    {
        Registry & registry = services.registry;

        if (!others.empty ()) return;

        const Prefab_Part     * part     = registry.try_get< Prefab_Part     >(entity);
        const Prefab_Instance * instance = registry.try_get< Prefab_Instance >(entity);
        const Prefab_Instance * outer    = part ? registry.try_get< Prefab_Instance >(part->root) : nullptr;

        if (outer)
        {
            ui::property ("Part of");
            if (ui::big_button ((name_of (registry, part->root) + "###outer").c_str (), Icon::prefab, Tint::teal)) services.debug_ui.set_selected (part->root);
        }

        if (!instance) return;

        const bool stopped = services.editor.get_mode () == Editor::Mode::editing;

        ui::property ("Prefab");
        ImGui::AlignTextToFramePadding ();
        ImGui::TextColored (ui::color4 (Tint::teal), "%s", instance->path.c_str ());

        ImGui::BeginDisabled (!stopped);

        const float width = (ImGui::GetContentRegionAvail ().x - ImGui::GetStyle ().ItemSpacing.x) * 0.5f;

        if (ui::big_button ("Change it", Icon::save, Tint::green, { width, 0.f })) services.editor.apply_to_prefab (entity);
        if (ImGui::IsItemHovered ()) ImGui::SetTooltip ("The prefab becomes like this copy, and the other copies receive the changes.\nIt cannot be undone.");

        ImGui::SameLine ();

        if (ui::big_button ("Go back", Icon::undo, Tint::orange, { width, 0.f })) services.editor.revert_to_prefab (entity);
        if (ImGui::IsItemHovered ()) ImGui::SetTooltip ("This copy becomes like the prefab, except for its place and its name.");

        ImGui::EndDisabled ();
        ImGui::Spacing     ();
    }

    void Inspector_View::draw_components (Entity entity)
    {
        Registry & registry = services.registry;

        // Of a copy of a prefab, what is not like the prefab has a mark.
        const std::vector< std::string > differences = others.empty () ? services.scene.differences_of (entity) : std::vector< std::string >{};

        const Type_Registry::Component_Type * to_bring_back = nullptr;

        const auto & inspectors = services.debug_ui.get_inspectors ();

        const Type_Registry::Component_Type * to_remove = nullptr;
        const Type_Registry::Component_Type * to_reset  = nullptr;

        for (const Type_Registry::Component_Type & type : services.types.components ())
        {
            if (!type.has (registry, entity) || type.name == "Name" || !type.is_offered) continue;   // the name is at the top

            // In the interface it only says which is the parent.
            if (type.name == "Transform" && (registry.has< Ui_Element >(entity) || registry.has< Ui_Canvas >(entity))) continue;

            // Of several, what all of them have.
            if (!std::ranges::all_of (others, [&] (Entity other) { return type.has (registry, other); })) continue;

            const Look look         = look_of_component (type.name);
            const bool is_different = std::ranges::find (differences, type.name) != differences.end ();

            bool more = false;

            if (ui::begin_card (to_label (type.name).c_str (), look.icon, look.tint, &more, is_different))
            {
                const auto given = std::ranges::find_if (inspectors, [&] (const Debug_UI_System::Inspector & inspector) { return same_name (inspector.label, type.name); });

                if (given != inspectors.end ()) given->draw (registry, entity);
                else if (!draw_own_editor (entity, type.name))
                {
                    Ui_Archive archive (registry, &services.resources, &thumbnails);

                    if (!others.empty ()) archive.share_with (others.size () + 1, [&] (const char * field)
                    {
                        const std::string path = type.name + "." + field;
                        const std::string mine = services.scene.get_property (entity, path);

                        return std::ranges::any_of (others, [&] (Entity other) { return services.scene.get_property (other, path) != mine; });
                    });

                    type.visit (registry, entity, archive);
                }
            }

            if (more) ImGui::OpenPopup ("options");

            if (ImGui::BeginPopup ("options"))
            {
                if (is_different && ui::menu_item (Icon::prefab, Tint::teal, "As in the prefab")) to_bring_back = &type;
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
            for (const Entity each : services.debug_ui.get_selection ())
            {
                if (!registry.valid (each)) continue;

                // Of a Transform, the parent is not one of its values.
                const Transform * transform = registry.try_get< Transform >(each);
                const Entity      parent    = transform ? transform->parent : null_entity;

                to_reset->remove (registry, each);
                to_reset->add    (registry, each);

                if (to_reset->name == "Transform") registry.get< Transform >(each).parent = parent;
            }

            services.editor.mark_changed ();
        }

        if (to_bring_back)
        {
            services.scene.revert_component (entity, to_bring_back->name);
            services.editor.mark_changed ();
        }

        if (to_remove)
        {
            for (const Entity each : services.debug_ui.get_selection ()) if (registry.valid (each)) to_remove->remove (registry, each);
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
                if (ui::big_button ("Edit the material", Icon::material, Tint::pink, { -1.f, 0.f })) services.actions.run_later ("material.edit");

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
            draw_layer (services.project.layers, collider.layer);
            return true;
        }

        if (type == "Shape_Collider")
        {
            Shape_Collider & collider = registry.get< Shape_Collider >(entity);
            Ui_Archive       archive  (registry, &services.resources, &thumbnails);

            choose (archive, "shape", collider.shape, { "sphere", "capsule", "cylinder", "hull", "mesh" });

            const bool has_height = collider.shape == Shape::capsule || collider.shape == Shape::cylinder;

            if (has_height || collider.shape == Shape::sphere)
            {
                ui::drag ("Radius", collider.radius, 0.01f, 0.01f, 1000.f);
                if (has_height) ui::drag ("Height", collider.height, 0.01f, 0.01f, 1000.f);
            }
            else
            {
                archive.field ("mesh", collider.mesh);
                if (!collider.mesh) ui::hint ("The one that the entity draws.");
                if (collider.shape == Shape::mesh && registry.has< Rigid_Body >(entity) && !registry.get< Rigid_Body >(entity).is_kinematic) ui::hint ("What the simulation moves uses the hull of the mesh.");
            }

            ui::edit   ("Offset",  collider.offset, 0.01f);
            ui::toggle ("Trigger", collider.is_trigger);
            draw_layer (services.project.layers, collider.layer);

            if (registry.has< Box_Collider >(entity)) ui::hint ("The Box Collider of this entity is used instead.");
            return true;
        }

        if (type == "Character")
        {
            Character & character = registry.get< Character >(entity);

            ui::drag   ("Radius",      character.radius,      0.01f, 0.05f, 100.f);
            ui::drag   ("Height",      character.height,      0.01f, character.radius * 2.f, 100.f);
            ui::drag   ("Step height", character.step_height, 0.01f, 0.f,   character.height);
            ui::slider ("Max slope",   character.max_slope,   0.f,   89.f,  "%.0f deg");
            ui::drag   ("Gravity",     character.gravity,     0.1f,  0.f,   200.f);
            ui::drag   ("Push force",  character.push_force,  1.f,   0.f,   10000.f, "%.0f N");
            draw_layer (services.project.layers, character.layer);

            const Transform * transform = registry.try_get< Transform >(entity);
            if (transform && transform->parent != null_entity) ui::hint ("It only works without a parent.");

            if (services.editor.get_mode () != Editor::Mode::editing) ui::hint (character.is_grounded ? "It is on the ground." : "It is in the air.");
            return true;
        }

        if (type == "Joint")
        {
            Joint    & joint   = registry.get< Joint >(entity);
            Ui_Archive archive (registry, &services.resources, &thumbnails);

            choose         (archive, "type", joint.type, { "fixed", "ball", "hinge", "slider", "spring" });
            archive.entity ("joined to", joint.other);
            if (joint.other == null_entity) ui::hint ("To a point of the world.");

            ui::edit ("Anchor", joint.anchor, 0.01f);

            const bool turns = joint.type == Joint_Type::hinge, slides = joint.type == Joint_Type::slider;

            if (turns || slides)
            {
                const char * unit  = turns ? "%.0f deg"   : "%.2f";
                const char * speed = turns ? "%.0f deg/s" : "%.2f /s";

                ui::edit   ("Axis",   joint.axis, 0.01f);
                ui::toggle ("Limits", joint.has_limits);

                if (joint.has_limits)
                {
                    ui::drag ("Lowest",  joint.min, turns ? 1.f : 0.01f, 0.f, 0.f, unit);
                    ui::drag ("Highest", joint.max, turns ? 1.f : 0.01f, 0.f, 0.f, unit);
                }

                ui::drag ("Motor force", joint.motor_force, 1.f, 0.f, 100000.f);
                if (joint.motor_force > 0.f) ui::drag ("Motor speed", joint.motor_speed, turns ? 1.f : 0.01f, 0.f, 0.f, speed);
            }

            if (joint.type == Joint_Type::spring)
            {
                ui::drag ("Stiffness", joint.stiffness, 0.5f, 0.f, 100000.f);
                ui::drag ("Damping",   joint.damping,   0.05f, 0.f, 1000.f);
            }

            ui::drag   ("Breaks with", joint.break_force, 1.f, 0.f, 1000000.f, joint.break_force > 0.f ? "%.0f N" : "Never");
            ui::toggle ("They collide", joint.collide);

            if (!registry.has< Rigid_Body >(entity)) ui::hint ("It needs a Rigid Body.");
            return true;
        }

        if (type == "Rigid_Body")
        {
            Rigid_Body & body = registry.get< Rigid_Body >(entity);

            ui::drag   ("Mass",        body.mass, 0.1f, 0.01f, 1000.f);
            ui::slider ("Friction",    body.friction,    0.f, 1.f);
            ui::slider ("Restitution", body.restitution, 0.f, 1.f);
            ui::slider ("Damping",     body.damping,     0.f, 1.f);
            ui::toggle ("Kinematic",   body.is_kinematic);
            ui::toggle ("Upright",     body.is_upright);
            ui::toggle ("Fast",        body.is_fast);
            return true;
        }

        return type.starts_with ("Ui_") && draw_ui_editor (entity, type);
    }

    namespace
    {

        /// The places where an element can be held: the nine points of its parent, and stretched in a
        /// direction or in both. A click puts it there; with Shift, it only changes the anchors.
        void draw_anchors (Ui_Element & element, const Ui_Item * item)
        {
            const float  side   = ui::em () * 1.75f, gap = ui::em () * 0.25f;
            const ImVec2 corner = ImGui::GetCursorScreenPos ();

            ImDrawList & list = *ImGui::GetWindowDrawList ();

            struct Choice { float low, high; };

            static constexpr Choice      choices[] { { 0.f, 0.f }, { 0.5f, 0.5f }, { 1.f, 1.f }, { 0.f, 1.f } };
            static constexpr const char * rows   [] { "Top", "Middle", "Bottom", "Full height" };
            static constexpr const char * columns[] { "left", "center", "right", "full width" };

            for (int row = 0; row < 4; ++row)
            {
                for (int column = 0; column < 4; ++column)
                {
                    const glm::vec2 low  (choices[column].low,  choices[row].low );
                    const glm::vec2 high (choices[column].high, choices[row].high);

                    // The ones that stretch, a little apart.
                    const ImVec2 from (corner.x + float(column) * (side + gap) + (column == 3 ? gap * 2.f : 0.f), corner.y + float(row) * (side + gap) + (row == 3 ? gap * 2.f : 0.f));
                    const ImVec2 to   (from.x + side, from.y + side);

                    ImGui::SetCursorScreenPos (from);
                    ImGui::PushID (row * 4 + column);

                    const bool pressed = ImGui::InvisibleButton ("anchor", { side, side });
                    const bool hovered = ImGui::IsItemHovered ();
                    const bool chosen  = element.anchor_min == low && element.anchor_max == high;

                    ImGui::PopID ();

                    list.AddRectFilled (from, to, ui::color (chosen ? ui::theme ().get (Tint::orange) : ui::theme ().text, chosen ? 0.35f : hovered ? 0.2f : 0.08f), ui::em () * 0.3f);

                    // A small screen with the element in it.
                    const float  margin = side * 0.2f, room = side - margin * 2.f, part = room * 0.4f;
                    const ImVec2 inner (from.x + margin, from.y + margin);

                    list.AddRect (inner, { inner.x + room, inner.y + room }, ui::color (ui::theme ().text, 0.45f));

                    const auto start = [&] (int axis) { return high[axis] > low[axis] ? 0.f : low[axis] * (room - part); };
                    const auto size  = [&] (int axis) { return high[axis] > low[axis] ? room : part; };

                    list.AddRectFilled ({ inner.x + start (0), inner.y + start (1) }, { inner.x + start (0) + size (0), inner.y + start (1) + size (1) }, ui::color (Tint::orange));

                    if (hovered) ImGui::SetTooltip ("%s, %s\nShift: keep it where it is", rows[row], columns[column]);

                    if (!pressed) continue;

                    element.anchor_min = low;
                    element.anchor_max = high;

                    if (ImGui::GetIO ().KeyShift) { if (item) fit_element (element, item->rect, item->parent, item->scale); continue; }

                    element.pivot = (low + high) * 0.5f;

                    for (int axis = 0; axis < 2; ++axis)
                    {
                        const bool stretched = high[axis] > low[axis];

                        // From filling its parent to having a size of its own, the one that it has now.
                        if (stretched)                                  element.size[axis] = 0.f;
                        else if (element.size[axis] <= 0.f && item)     element.size[axis] = std::max (item->rect.size[axis] / item->scale, 20.f);

                        element.position[axis] = 0.f;
                    }
                }
            }

            ImGui::SetCursorScreenPos (corner);
            ImGui::Dummy ({ side * 4.f + gap * 5.f, side * 4.f + gap * 5.f });
        }

    }

    bool Inspector_View::draw_ui_editor (Entity entity, const std::string & type)
    {
        Registry & registry = services.registry;

        Ui_Archive archive (registry, &services.resources, &thumbnails);

        if (type == "Ui_Canvas")
        {
            Ui_Canvas & canvas = registry.get< Ui_Canvas >(entity);

            ui::toggle ("Visible", canvas.visible);
            ui::toggle ("Menu",    canvas.menu);
            if (canvas.menu) ui::hint ("The keyboard and the gamepad move through its buttons.");
            ui::drag   ("Order",   canvas.order);
            ui::edit   ("Units",   canvas.reference, 1.f);
            ui::hint   ("The size of the screen that everything is measured with. It grows or shrinks to fill any other.");
            return true;
        }

        if (type == "Ui_Element")
        {
            Ui_Element    & element = registry.get< Ui_Element >(entity);
            const Ui_Item * item    = services.ui_system.get_screen ().find (entity);

            ui::toggle ("Visible", element.visible);

            const Transform & transform = registry.get< Transform >(entity);

            if (registry.has< Ui_List >(transform.parent)) ui::hint ("Its place is given by the list where it is.");
            else
            {
                draw_anchors (element, item);
                ui::edit ("Position", element.position, 1.f);
            }

            ui::edit   ("Size",    element.size, 1.f);
            ui::slider ("Opacity", element.opacity, 0.f, 1.f);
            ui::drag   ("Order",   element.order);

            if (ImGui::TreeNodeEx ("More", ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_NoTreePushOnOpen))
            {
                ui::edit ("Anchor min", element.anchor_min, 0.01f);
                ui::edit ("Anchor max", element.anchor_max, 0.01f);
                ui::edit ("Pivot",      element.pivot,      0.01f);
            }
            return true;
        }

        if (type == "Ui_Image")
        {
            Ui_Image & image = registry.get< Ui_Image >(entity);

            archive.field  ("texture", image.texture, Texture_Use::color);
            ui::edit_color ("Color",    image.color);
            ui::toggle     ("Gradient", image.gradient);
            if (image.gradient) ui::edit_color ("Bottom", image.color_end);
            ui::slider     ("Opacity",  image.opacity,  0.f, 1.f);
            ui::slider     ("Rounding", image.rounding, 0.f, 100.f, "%.0f");
            ui::slider     ("Border",   image.border,   0.f, 20.f,  "%.1f");
            if (image.border > 0.f) ui::edit_color ("Border color", image.border_color);

            if (image.texture)
            {
                ui::toggle ("Keep aspect", image.keep_aspect);
                ui::slider ("Slice",       image.slice, 0.f, float(image.texture->get_width ()) * 0.5f, "%.0f px");
                if (image.slice > 0.f) ui::hint ("The corners of the texture are not stretched.");
            }
            return true;
        }

        if (type == "Ui_Text")
        {
            Ui_Text & text = registry.get< Ui_Text >(entity);

            ui::edit_lines ("##text", text.text);
            archive.field  ("font",  text.font);
            ui::drag       ("Size",  text.size, 0.5f, 1.f, 400.f, "%.0f");
            ui::edit_color ("Color", text.color);

            ui::slider ("Across", text.alignment.x, 0.f, 1.f, text.alignment.x == 0.f ? "left" : text.alignment.x == 0.5f ? "center" : text.alignment.x == 1.f ? "right" : "%.2f");
            ui::slider ("Down",   text.alignment.y, 0.f, 1.f, text.alignment.y == 0.f ? "top"  : text.alignment.y == 0.5f ? "middle" : text.alignment.y == 1.f ? "bottom" : "%.2f");
            ui::toggle ("Wrap",   text.wrap);

            ui::slider ("Outline", text.outline, 0.f, 8.f, "%.1f");
            if (text.outline > 0.f) ui::edit_color ("Outline color", text.outline_color);
            return true;
        }

        if (type == "Ui_Bar")
        {
            Ui_Bar & bar = registry.get< Ui_Bar >(entity);

            ui::slider     ("Value",    bar.value, 0.f, 1.f);
            ui::edit_color ("Color",    bar.color);
            ui::edit_color ("Bottom",   bar.color_end);
            ui::slider     ("Margin",   bar.padding,  0.f, 40.f,  "%.0f");
            ui::slider     ("Rounding", bar.rounding, 0.f, 100.f, "%.0f");
            ui::toggle     ("Vertical", bar.vertical);
            if (!registry.has< Ui_Button >(entity)) ui::hint ("With a Button too, the player can move it.");
            return true;
        }

        if (type == "Ui_Button")
        {
            Ui_Button & button = registry.get< Ui_Button >(entity);

            ui::property ("Action");

            if (ImGui::BeginCombo ("##action", button.action.empty () ? "None" : button.action.c_str (), ImGuiComboFlags_HeightLarge))
            {
                if (ImGui::Selectable ("None", button.action.empty ())) button.action.clear ();

                for (const Input_Action & action : services.project.input.get_actions ())
                {
                    if (ImGui::Selectable (action.name.c_str (), action.name == button.action)) button.action = action.name;
                }

                ImGui::EndCombo ();
            }

            archive.field ("sound",   button.sound);
            ui::toggle    ("Enabled", button.enabled);
            ui::hint      ("It does the same as the keys of the action. Scripts also receive Ui_Clicked.");
            return true;
        }

        return false;
    }

    void Inspector_View::draw_scripts (Entity entity)
    {
        Script_Component * component = services.registry.try_get< Script_Component >(entity);

        if (!component) return;

        std::size_t to_remove = component->scripts.size ();

        const std::vector< std::string > differences  = others.empty () ? services.scene.differences_of (entity) : std::vector< std::string >{};
        const bool                       is_different = std::ranges::find (differences, "Scripts") != differences.end ();
        bool                             bring_back   = false;

        const auto has_script = [this] (Entity other, const Type_Registry::Script_Type * type)
        {
            const Script_Component * scripts = services.registry.try_get< Script_Component >(other);
            return scripts && std::ranges::any_of (scripts->scripts, [&] (const auto & script) { return script && services.types.find_script (*script) == type; });
        };

        for (std::size_t i = 0; i < component->scripts.size (); ++i)
        {
            Script * script = component->scripts[i].get ();

            if (!script) continue;

            const Type_Registry::Script_Type * type = services.types.find_script (*script);
            const std::string                  name = type ? type->name : typeid(*script).name ();

            if (!std::ranges::all_of (others, [&] (Entity other) { return has_script (other, type); })) continue;

            ImGui::PushID (int(i));

            bool more = false;

            // A script that is a file is called like it: "scripts/door.lua" is Door.
            const bool        is_file = asset_type_of (name) == Asset_Type::script;
            const std::string label   = to_label (is_file ? Asset{ name, Asset_Type::script }.get_name () : name);

            if (ui::begin_card (label.c_str (), Icon::script, look_of_script (name).tint, &more, is_different))
            {
                if (type)
                {
                    const float before = ImGui::GetCursorPosY ();

                    Ui_Archive archive (services.registry, &services.resources, &thumbnails);
                    type->visit (*script, archive);

                    if (ImGui::GetCursorPosY () == before) ui::hint ("This script has no values.");
                }
                else ui::hint ("This script is not registered: it cannot be edited or saved.");

                if (auto * file = dynamic_cast< Lua_Script * >(script))
                {
                    if (const std::string problem = file->get_problem (); !problem.empty ())
                    {
                        const auto place = find_code_place (problem);

                        ImGui::PushStyleColor (ImGuiCol_Text, ui::color (Tint::red));
                        ImGui::TextWrapped    ("%s", problem.c_str ());
                        ImGui::PopStyleColor  ();

                        if (place && ImGui::IsItemHovered ())
                        {
                            ImGui::SetMouseCursor (ImGuiMouseCursor_Hand);
                            ImGui::SetTooltip     ("Click to open %s at line %d", place->file.c_str (), place->line);
                        }

                        if (place && ImGui::IsItemClicked ()) open_code (place->file, place->line);
                    }

                    if (ui::big_button ("Edit code", Icon::pencil, Tint::green, { -1.f, 0.f })) open_code (file->get_file (), 0);
                }
            }

            if (more) ImGui::OpenPopup ("options");

            if (ImGui::BeginPopup ("options"))
            {
                if (is_different && ui::menu_item (Icon::prefab, Tint::teal, "Scripts as in the prefab")) bring_back = true;
                if (ui::menu_item (Icon::trash, Tint::red, "Remove")) to_remove = i;
                ImGui::EndPopup ();
            }

            ui::end_card ();
            ImGui::PopID ();
        }

        if (to_remove < component->scripts.size ())
        {
            const Type_Registry::Script_Type * type = services.types.find_script (*component->scripts[to_remove]);

            component->scripts.erase (component->scripts.begin () + std::ptrdiff_t(to_remove));

            // Of the others, one of the same kind.
            for (const Entity other : others)
            {
                if (!type || !has_script (other, type)) continue;

                auto & scripts = services.registry.get< Script_Component >(other).scripts;
                scripts.erase (std::ranges::find_if (scripts, [&] (const auto & script) { return script && services.types.find_script (*script) == type; }));
            }

            services.editor.mark_changed ();
        }

        if (bring_back)
        {
            services.scene.revert_component (entity, "Scripts");
            services.editor.mark_changed ();
        }
    }

    void add_component (Editor_Services & services, const Type_Registry::Component_Type & type)
    {
        Registry & registry = services.registry;

        for (const Entity each : services.debug_ui.get_selection ()) if (registry.valid (each)) type.add (registry, each);     // nothing if it is there

        services.editor.mark_changed ();
    }

    void add_script (Editor_Services & services, const Type_Registry::Script_Type & type)
    {
        Registry & registry = services.registry;

        for (const Entity each : services.debug_ui.get_selection ())
        {
            if (!registry.valid (each)) continue;
            if (!registry.has< Script_Component >(each)) registry.add< Script_Component >(each);

            registry.get< Script_Component >(each).scripts.push_back (type.make ());
        }

        services.editor.mark_changed ();
    }

    void add_script_file (Editor_Services & services, const std::string & file, const std::vector< Entity > & entities)
    {
        const Type_Registry::Script_Type * type = services.types.find_script (file);

        if (!type) return;

        Registry & registry = services.registry;
        bool       added    = false;

        for (const Entity each : entities)
        {
            // A folder of the hierarchy only puts things in order.
            if (!registry.valid (each) || registry.has< Scene_Folder >(each)) continue;
            if (!registry.has< Script_Component >(each)) registry.add< Script_Component >(each);

            registry.get< Script_Component >(each).scripts.push_back (type->make ());
            added = true;
        }

        if (added) services.editor.mark_changed ();
    }

    void Inspector_View::draw_add_menu (Entity entity)
    {
        Registry & registry = services.registry;

        ImGui::Spacing ();

        if (ui::big_button ("Add component", Icon::plus, Tint::violet, { -1.f, ui::em () * 2.2f })) { filter[0] = 0; ImGui::OpenPopup ("add"); }

        ImGui::SetNextWindowSize ({ ui::em () * 17.f, ui::em () * 24.f });

        if (!ImGui::BeginPopup ("add")) return;

        if (ImGui::IsWindowAppearing ())
        {
            ImGui::SetKeyboardFocusHere ();

            script_files.clear ();

            for (const Asset & asset : list_assets (services.resources.get_root ()))
            {
                if (asset.type == Asset_Type::script) script_files.push_back (asset.path);
            }
        }

        ImGui::SetNextItemWidth (-1.f);
        ui::search ("filter", filter, sizeof(filter), "Search");

        ImGui::BeginChild ("types");

        ImGui::SeparatorText ("Components");

        for (const Type_Registry::Component_Type & type : services.types.components ())
        {
            const std::string label = to_label (type.name);
            const Look        look  = look_of_component (type.name);

            if (!type.is_offered || type.has (registry, entity) || !has_text (label, filter)) continue;

            if (ui::menu_item (look.icon, look.tint, label.c_str ()))
            {
                add_component (services, type);
                ImGui::CloseCurrentPopup ();
            }
        }

        ImGui::SeparatorText ("Scripts");

        for (const Type_Registry::Script_Type & type : services.types.scripts ())
        {
            const std::string label = to_label (type.name);

            if (!has_text (label, filter) || !ui::menu_item (Icon::script, look_of_script (type.name).tint, label.c_str ())) continue;

            add_script (services, type);
            ImGui::CloseCurrentPopup ();
        }

        for (const std::string & file : script_files)
        {
            const std::string label = to_label (Asset{ file, Asset_Type::script }.get_name ());

            ImGui::PushID (file.c_str ());

            if (has_text (label, filter) && ui::menu_item (Icon::script, look_of_script (file).tint, label.c_str ()))
            {
                add_script_file (services, file, services.debug_ui.get_selection ());
                ImGui::CloseCurrentPopup ();
            }

            if (ImGui::IsItemHovered ()) ImGui::SetTooltip ("%s", file.c_str ());

            ImGui::PopID ();
        }

        ImGui::EndChild ();
        ImGui::EndPopup ();
    }

}
