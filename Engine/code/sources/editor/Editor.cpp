// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "editor/Editor.hpp"

#include "Asset_Drag.hpp"

#include "components.hpp"
#include "core/Kernel.hpp"
#include "core/Log.hpp"
#include "core/Window.hpp"
#include "editor/Asset_List.hpp"
#include "editor/Tools_Panel.hpp"
#include "editor/Ui_Archive.hpp"
#include "resources/Resource_Manager.hpp"
#include "scene/Scene.hpp"
#include "systems/Debug_UI_System.hpp"
#include "systems/Raycast.hpp"
#include "systems/Render_System.hpp"

#include <imgui.h>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cmath>
#include <exception>
#include <optional>
#include <utility>

namespace engine
{

    namespace
    {

        constexpr std::size_t max_undo_steps = 100;

        const char * const flat_vertex_shader = R"(
            #version 330 core
            layout(location = 0) in vec3 vertex_position;
            layout(location = 3) in mat4 model_matrix;
            uniform mat4 view_matrix;
            uniform mat4 projection_matrix;
            void main () { gl_Position = projection_matrix * view_matrix * model_matrix * vec4(vertex_position, 1.0); }
        )";

        const char * const flat_fragment_shader = R"(
            #version 330 core
            struct Material { vec3 color; };
            uniform Material material;
            out vec4 fragment_color;
            void main () { fragment_color = vec4(material.color, 1.0); }
        )";

        glm::quat orientation (float yaw, float pitch)
        {
            return glm::angleAxis (glm::radians (yaw), glm::vec3(0.f, 1.f, 0.f)) * glm::angleAxis (glm::radians (pitch), glm::vec3(1.f, 0.f, 0.f));
        }

        /// Box around what the entity draws, or else its collider, or else a small one.
        Oriented_Box box_of (Registry & registry, Entity entity)
        {
            const Transform     & transform     = registry.get< Transform >(entity);
            const Mesh_Renderer * mesh_renderer = registry.try_get< Mesh_Renderer >(entity);

            Box_Collider shape;
            shape.half_extents = glm::vec3(0.15f);

            if (mesh_renderer && mesh_renderer->mesh)
            {
                shape.half_extents = mesh_renderer->mesh->get_bounds ().get_size () * 0.5f;
                shape.offset       = mesh_renderer->mesh->get_bounds ().get_center ();

                return Collision_System::compute_oriented_box (transform, shape);
            }

            if (const Box_Collider * collider = registry.try_get< Box_Collider >(entity)) return Collision_System::compute_oriented_box (transform, *collider);

            // Without the scale: a light with a scale of 0.01 has to be visible too.
            return { transform.get_world_position (), glm::mat3(1.f), shape.half_extents };
        }

        /// For a model that is put in the scene: the material with its name, or a new one with its textures.
        std::shared_ptr< Material > material_for (Resource_Manager & resources, const Asset & asset)
        {
            std::string name = asset.get_name ();
            for (char & c : name) if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');

            const auto names = resources.material_names ();

            if (std::ranges::find (names, name) != names.end ()) return resources.material (name);

            auto material    = std::make_shared< Material >();
            material->shader = resources.shader ("lit");

            if (asset.path.ends_with (".glb") || asset.path.ends_with (".gltf"))
            {
                const auto model = resources.model (asset.path);

                if (model->texture     ) material->albedo       = resources.texture (asset.path, Texture_Use::color   );
                if (model->normal_map  ) material->normal_map   = resources.texture (asset.path, Texture_Use::normal  );
                if (model->surface_map ) material->surface_map  = resources.texture (asset.path, Texture_Use::surface );
                if (model->emission_map) material->emission_map = resources.texture (asset.path, Texture_Use::emission);
            }

            resources.add_material (name, material);

            log_info ("Editor: new material '%s'", name.c_str ());

            return material;
        }

    }

    Editor::Editor
    (
        Registry & given_registry, Kernel & given_kernel, Window & given_window, Scene & given_scene, Resource_Manager & given_resources,
        Renderer & given_renderer, Render_System & given_render_system, Debug_UI_System & given_debug_ui
    )
    :
        registry     (given_registry     ),
        kernel       (given_kernel       ),
        window       (given_window       ),
        scene        (given_scene        ),
        resources    (given_resources    ),
        renderer     (given_renderer     ),
        render_system(given_render_system),
        debug_ui     (given_debug_ui     )
    {
    }

    void Editor::initialize ()
    {
        box_mesh                   = Mesh::create_cube ();
        selection_material         = std::make_shared< Material >();
        selection_material->shader = std::make_shared< Shader >(flat_vertex_shader, flat_fragment_shader, "selection");
        selection_material->color  = { 1.f, 0.6f, 0.1f };

        render_system.add_pass ([this] { draw_selection (); });
    }

    // ------------------------------------------------------------------------
    // Playing and stopping

    void Editor::play ()
    {
        if (mode == Mode::editing) { record_changes (); before_playing = take_snapshot (); edit_camera = camera; has_edit_camera = true; }

        gizmo.cancel ();
        mode = Mode::playing;
        kernel.set_simulation_running (true);
        render_system.set_free_view (std::nullopt);
    }

    void Editor::pause ()
    {
        if (mode != Mode::playing) return;

        mode = Mode::paused;
        kernel.set_simulation_running (false);
        window.set_mouse_captured (false);
        take_game_camera ();
    }

    void Editor::stop ()
    {
        if (mode == Mode::editing) return;

        if (has_edit_camera) camera = edit_camera;
        else                 take_game_camera ();

        mode = Mode::editing;
        kernel.set_simulation_running (false);
        window.set_mouse_captured (false);
        debug_ui.set_visible (true);

        next_frame = [this]
        {
            // The program starts playing: then what comes back is the file.
            if (before_playing.scene.empty ()) scene.reload ();
            else                               restore (before_playing);

            current = take_snapshot ();

            if (before_playing.scene.empty ()) saved = current;
        };
    }

    void Editor::open (const std::string & path)
    {
        next_frame = [this, path]
        {
            scene    .load           (path);
            resources.load_materials ("materials.json");

            undo_steps.clear ();
            redo_steps.clear ();

            before_playing = {};
            current        = saved = mode == Mode::editing ? take_snapshot () : Snapshot{};
        };
    }

    bool Editor::has_unsaved_changes () const
    {
        const Snapshot & edited = mode == Mode::editing ? current : before_playing;

        return !edited.scene.empty () && !(edited == saved);
    }

    void Editor::take_game_camera ()
    {
        const glm::mat4 placement = glm::inverse (renderer.get_frame ().view);
        const glm::vec3 forward   = -glm::vec3(placement[2]);

        camera.position = glm::vec3(placement[3]);
        camera.pitch    = glm::degrees (std::asin (std::clamp (forward.y, -1.f, 1.f)));
        camera.yaw      = glm::degrees (std::atan2 (-forward.x, -forward.z));
    }

    // ------------------------------------------------------------------------
    // Undo

    Editor::Snapshot Editor::take_snapshot () const
    {
        return { scene.to_text (), resources.materials_to_text (), scene.position_of (debug_ui.get_selected ()) };
    }

    void Editor::restore (const Snapshot & snapshot)
    {
        resources.materials_from_text (snapshot.materials, true);
        scene    .from_text           (snapshot.scene);
        debug_ui .set_selected        (scene.entity_at (snapshot.selected));
    }

    void Editor::record_changes ()
    {
        Snapshot now = take_snapshot ();

        if (now == current) { current.selected = now.selected; return; }

        undo_steps.push_back (std::exchange (current, std::move(now)));
        redo_steps.clear ();

        if (undo_steps.size () > max_undo_steps) undo_steps.erase (undo_steps.begin ());
    }

    void Editor::undo ()
    {
        if (mode != Mode::editing || undo_steps.empty ()) return;

        next_frame = [this]
        {
            redo_steps.push_back (std::exchange (current, undo_steps.back ()));
            undo_steps.pop_back ();
            restore (current);
        };
    }

    void Editor::redo ()
    {
        if (mode != Mode::editing || redo_steps.empty ()) return;

        next_frame = [this]
        {
            undo_steps.push_back (std::exchange (current, redo_steps.back ()));
            redo_steps.pop_back ();
            restore (current);
        };
    }

    void Editor::save ()
    {
        if (mode != Mode::editing) { log_warning ("Editor: stop the game before saving"); return; }

        try
        {
            record_changes ();
            scene    .save           (scene.get_path ());
            resources.save_materials ("materials.json");

            saved = current;
        }
        catch (const std::exception & exception)
        {
            log_error ("Editor: %s", exception.what ());
        }
    }

    // ------------------------------------------------------------------------
    // Every frame

    void Editor::update (float delta_time)
    {
        if (next_frame)
        {
            try { std::exchange (next_frame, nullptr) (); }
            catch (const std::exception & exception) { log_error ("Editor: %s", exception.what ()); }
        }

        reload_timer += delta_time;

        if (reload_timer > 0.5f)
        {
            reload_timer = 0.f;
            resources.reload_changed ();
        }

        handle_shortcuts ();

        if (!debug_ui.is_visible ()) return;

        draw_toolbar ();

        if (mode == Mode::playing) return;

        move_camera (delta_time);
        draw_labels ();

        const Entity      selected  = debug_ui.get_selected ();
        Transform       * transform = registry.try_get< Transform >(selected);
        const bool        free      = !ImGui::GetIO ().WantCaptureMouse && !ImGui::IsMouseDown (ImGuiMouseButton_Right);

        over_gizmo = false;

        if (transform)
        {
            const Transform * parent = registry.try_get< Transform >(transform->parent);

            over_gizmo = gizmo.update (*transform, parent ? parent->world : glm::mat4(1.f),
                                       renderer.get_frame ().view, renderer.get_frame ().projection, free);
        }
        else
        {
            gizmo.cancel ();
        }

        if (free && !over_gizmo && ImGui::IsMouseClicked (ImGuiMouseButton_Left)) pick ();

        accept_drop ();

        // A change is recorded when it ends: dragging a slider is one step, not one per frame.

        const bool busy = ImGui::IsAnyItemActive () || gizmo.is_dragging ();

        if (mode == Mode::editing && was_busy && !busy && !next_frame) record_changes ();

        was_busy = busy;
    }

    void Editor::handle_shortcuts ()
    {
        const ImGuiIO & io = ImGui::GetIO ();

        if (ImGui::IsKeyPressed (ImGuiKey_F2, false)) { if (mode == Mode::editing) play (); else stop (); }
        if (ImGui::IsKeyPressed (ImGuiKey_F3, false)) { if (mode == Mode::playing) pause (); else if (mode == Mode::paused) play (); }

        if (mode == Mode::playing || io.WantTextInput) return;

        if (io.KeyCtrl)
        {
            if (ImGui::IsKeyPressed (ImGuiKey_Z)) undo ();
            if (ImGui::IsKeyPressed (ImGuiKey_Y)) redo ();
            if (ImGui::IsKeyPressed (ImGuiKey_S, false)) save ();
            if (ImGui::IsKeyPressed (ImGuiKey_D, false)) duplicate ();
            return;
        }

        if (ImGui::IsMouseDown (ImGuiMouseButton_Right)) return;            // the same keys fly the camera

        if (ImGui::IsKeyPressed (ImGuiKey_W, false)) gizmo.mode = Gizmo::Mode::move;
        if (ImGui::IsKeyPressed (ImGuiKey_E, false)) gizmo.mode = Gizmo::Mode::rotate;
        if (ImGui::IsKeyPressed (ImGuiKey_R, false)) gizmo.mode = Gizmo::Mode::scale;
        if (ImGui::IsKeyPressed (ImGuiKey_F, false)) focus ();

        if (ImGui::IsKeyPressed (ImGuiKey_Delete, false) && registry.valid (debug_ui.get_selected ()))
        {
            destroy_branch (registry, debug_ui.get_selected ());
            debug_ui.set_selected (null_entity);
            if (mode == Mode::editing) record_changes ();
        }
    }

    void Editor::duplicate ()
    {
        if (!registry.valid (debug_ui.get_selected ())) return;

        debug_ui.set_selected (scene.duplicate (debug_ui.get_selected ()));
        if (mode == Mode::editing) record_changes ();
    }

    void Editor::focus ()
    {
        if (!registry.has< Transform >(debug_ui.get_selected ())) return;

        const Oriented_Box box = box_of (registry, debug_ui.get_selected ());

        const glm::vec3 forward = orientation (camera.yaw, camera.pitch) * glm::vec3(0.f, 0.f, -1.f);

        camera.position = box.center - forward * std::clamp (glm::length (box.half) * 3.f, 2.f, 60.f);
    }

    void Editor::move_camera (float delta_time)
    {
        const ImGuiIO & io = ImGui::GetIO ();

        if (ImGui::IsMouseDown (ImGuiMouseButton_Right) && !io.WantCaptureMouse)
        {
            camera.yaw   -= io.MouseDelta.x * 0.2f;
            camera.pitch  = std::clamp (camera.pitch - io.MouseDelta.y * 0.2f, -89.f, 89.f);

            glm::vec3 direction { 0.f };
            if (ImGui::IsKeyDown (ImGuiKey_W)) direction.z -= 1.f;
            if (ImGui::IsKeyDown (ImGuiKey_S)) direction.z += 1.f;
            if (ImGui::IsKeyDown (ImGuiKey_A)) direction.x -= 1.f;
            if (ImGui::IsKeyDown (ImGuiKey_D)) direction.x += 1.f;
            if (ImGui::IsKeyDown (ImGuiKey_Q)) direction.y -= 1.f;
            if (ImGui::IsKeyDown (ImGuiKey_E)) direction.y += 1.f;

            const float speed = camera.speed * (io.KeyShift ? 3.f : 1.f);

            if (glm::length (direction) > 0.f) camera.position += orientation (camera.yaw, camera.pitch) * glm::normalize (direction) * speed * delta_time;
        }

        if (!io.WantCaptureMouse) camera.position += orientation (camera.yaw, camera.pitch) * glm::vec3(0.f, 0.f, -1.f) * io.MouseWheel;

        const glm::mat4 placement = glm::translate (glm::mat4(1.f), camera.position) * glm::mat4_cast (orientation (camera.yaw, camera.pitch));

        render_system.set_free_view (glm::inverse (placement));
    }

    std::pair< Entity, glm::vec3 > Editor::find_under_mouse () const
    {
        const ImGuiIO         & io    = ImGui::GetIO ();
        const Renderer::Frame & frame = renderer.get_frame ();

        const Ray ray = ray_through_screen ({ io.MousePos.x / io.DisplaySize.x, io.MousePos.y / io.DisplaySize.y }, frame.view, frame.projection);

        Entity found    = null_entity;
        float  distance = 1e9f;

        registry.view< Transform >().each ([&] (Entity entity, const Transform & )
        {
            const auto hit = intersect (ray, box_of (registry, entity));

            // 0: the camera is inside, for example of the walls of a room.
            if (hit && hit->distance > 0.f && hit->distance < distance) { distance = hit->distance; found = entity; }
        });

        if (registry.valid (found)) return { found, ray.at (distance) };

        // The ground, if the mouse is not over the horizon or too far.
        const float to_ground = ray.direction.y < 0.f ? -ray.origin.y / ray.direction.y : -1.f;

        return { null_entity, ray.at (to_ground > 0.f && to_ground < 100.f ? to_ground : 10.f) };
    }

    void Editor::accept_drop ()
    {
        // Windows take what is dropped on them. This is for the rest of the screen, the scene.

        if (!ImGui::IsMouseReleased (ImGuiMouseButton_Left)) return;
        if (ImGui::IsWindowHovered (ImGuiHoveredFlags_AnyWindow | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem)) return;

        const std::optional< Asset > asset = get_dragged_asset ();

        if (!asset) return;

        const auto [entity, point] = find_under_mouse ();

        if (asset->type == Asset_Type::material)
        {
            Mesh_Renderer * mesh_renderer = registry.try_get< Mesh_Renderer >(entity);

            if (!mesh_renderer) return;

            mesh_renderer->material = resources.material (asset->path);
            debug_ui.set_selected (entity);
        }
        else if (const Entity placed = place (*asset, point); placed != null_entity)
        {
            debug_ui.set_selected (placed);
        }
    }

    void Editor::place_and_select (const Asset & asset)
    {
        if (const Entity placed = place (asset); placed != null_entity) debug_ui.set_selected (placed);
    }

    void Editor::edit_material (Material & material)
    {
        Ui_Archive archive (registry, &resources);

        archive.field ("albedo",       material.albedo,       Texture_Use::color   );
        archive.field ("normal_map",   material.normal_map,   Texture_Use::normal  );
        archive.field ("surface_map",  material.surface_map,  Texture_Use::surface );
        archive.field ("emission_map", material.emission_map, Texture_Use::emission);

        ImGui::ColorEdit3  ("Color",     glm::value_ptr (material.color), ImGuiColorEditFlags_NoInputs);
        ImGui::DragFloat2  ("Tiling",    glm::value_ptr (material.uv_tiling), 0.05f);
        ImGui::SliderFloat ("Relief",    &material.normal_strength, 0.f, 3.f);
        ImGui::SliderFloat ("Metallic",  &material.metallic,  0.f, 1.f);
        ImGui::SliderFloat ("Roughness", &material.roughness, 0.f, 1.f);
        ImGui::SliderFloat ("Emission",  &material.emission,  0.f, 10.f);
    }

    Entity Editor::place (const Asset & asset)
    {
        const glm::mat4 placement = glm::inverse (renderer.get_frame ().view);

        const Ray ray { glm::vec3(placement[3]), -glm::normalize (glm::vec3(placement[2])) };

        const float to_ground = ray.direction.y < 0.f ? -ray.origin.y / ray.direction.y : -1.f;

        return place (asset, ray.at (to_ground > 0.f && to_ground < 15.f ? to_ground : 8.f));
    }

    Entity Editor::place (const Asset & asset, const glm::vec3 & point)
    {
        try
        {
            if (asset.type == Asset_Type::prefab)
            {
                const Entity root = scene.instantiate (asset.path);

                if (Transform * transform = registry.try_get< Transform >(root)) transform->position = point;
                return root;
            }

            if (asset.type != Asset_Type::model)
            {
                log_warning ("Editor: %s cannot be placed in the scene", asset.path.c_str ());
                return null_entity;
            }

            const auto mesh     = resources.mesh (asset.path);
            const auto material = material_for (resources, asset);

            const Entity entity = registry.create ();

            // Many files are in centimetres or in units of their own: tens until it has a reasonable size.

            const glm::vec3 size    = mesh->get_bounds ().get_size ();
            const float     largest = std::max ({ size.x, size.y, size.z });

            float scale = 1.f;
            while (largest * scale > 10.f)                    scale *= 0.1f;
            while (largest * scale < 0.05f && scale < 1e4f)   scale *= 10.f;

            // Standing on the point. The box of a mesh with a skeleton has room for its movements.
            const float bottom = mesh->is_skinned () ? 0.f : mesh->get_bounds ().min.y * scale;

            Transform transform;
            transform.position = point - glm::vec3(0.f, bottom, 0.f);
            transform.scale    = glm::vec3(scale);

            registry.add< Name          >(entity, asset.get_name ());
            registry.add< Transform     >(entity, transform);
            registry.add< Mesh_Renderer >(entity, mesh, material);

            return entity;
        }
        catch (const std::exception & exception)
        {
            log_error ("Editor: %s", exception.what ());
            return null_entity;
        }
    }

    void Editor::pick ()
    {
        const Entity found = find_under_mouse ().first;

        // First click on a group selects its root; the next ones go down towards the part under the mouse.

        std::vector< Entity > branch { found };

        while (registry.valid (branch.back ()))
        {
            const Entity parent = registry.get< Transform >(branch.back ()).parent;
            if (!registry.has< Transform >(parent) || branch.size () > 64) break;
            branch.push_back (parent);
        }

        const auto selected = std::ranges::find (branch, debug_ui.get_selected ());

        debug_ui.set_selected (selected == branch.end () || selected == branch.begin () ? branch.back () : *(selected - 1));
    }

    // ------------------------------------------------------------------------
    // Drawing

    void Editor::draw_selection ()
    {
        if (!debug_ui.is_visible () || !registry.has< Transform >(debug_ui.get_selected ())) return;

        const Oriented_Box box = box_of (registry, debug_ui.get_selected ());

        glm::mat4 model = glm::translate (glm::mat4(1.f), box.center) * glm::mat4(box.axes);
        model = glm::scale (model, box.half * 2.f + 0.02f);

        renderer.submit (*box_mesh, *selection_material, model);
        renderer.flush  (true);
    }

    void Editor::draw_labels ()
    {
        // Lights, cameras and empty entities cannot be seen: their name marks where they are.

        const Renderer::Frame & frame   = renderer.get_frame ();
        const ImVec2            display = ImGui::GetIO ().DisplaySize;

        registry.view< Transform, Name >().each ([&] (Entity entity, const Transform & transform, const Name & name)
        {
            if (registry.has< Mesh_Renderer >(entity) || !children_of (registry, entity).empty ()) return;

            const glm::vec4 clip = frame.projection * frame.view * glm::vec4(transform.get_world_position (), 1.f);
            if (clip.w < 0.1f) return;

            const ImVec2 point ((clip.x / clip.w * 0.5f + 0.5f) * display.x, (0.5f - clip.y / clip.w * 0.5f) * display.y);

            ImGui::GetBackgroundDrawList ()->AddCircleFilled (point, 4.f, IM_COL32(255, 220, 120, 255));
            ImGui::GetBackgroundDrawList ()->AddText ({ point.x + 8.f, point.y - 8.f }, IM_COL32(255, 235, 190, 255), name.value.c_str ());
        });
    }

    void Editor::draw_toolbar ()
    {
        const ImVec2 display = ImGui::GetIO ().DisplaySize;

        ImGui::SetNextWindowPos ({ display.x * 0.5f, display.y - 10.f }, ImGuiCond_Always, { 0.5f, 1.f });

        const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing;

        if (!ImGui::Begin ("Editor", nullptr, flags)) { ImGui::End (); return; }

        const bool editing = mode == Mode::editing;

        if (ImGui::Button (editing ? "Play  F2" : "Stop  F2")) { if (editing) play (); else stop (); }

        ImGui::SameLine ();
        ImGui::BeginDisabled (editing);
        if (ImGui::Button (mode == Mode::paused ? "Resume  F3" : "Pause  F3")) { if (mode == Mode::paused) play (); else pause (); }
        ImGui::SameLine ();
        ImGui::BeginDisabled (mode != Mode::paused);
        if (ImGui::Button ("Step")) kernel.step_simulation ();
        ImGui::EndDisabled ();
        ImGui::EndDisabled ();

        ImGui::SameLine (0.f, 20.f);
        ImGui::BeginDisabled (!editing || undo_steps.empty ());
        if (ImGui::Button ("Undo")) undo ();
        ImGui::EndDisabled ();
        ImGui::SameLine ();
        ImGui::BeginDisabled (!editing || redo_steps.empty ());
        if (ImGui::Button ("Redo")) redo ();
        ImGui::EndDisabled ();
        ImGui::SameLine ();
        ImGui::BeginDisabled (!editing);
        if (ImGui::Button (has_unsaved_changes () ? "Save *###save" : "Save###save")) save ();
        ImGui::EndDisabled ();

        if (panel)
        {
            ImGui::SameLine (0.f, 20.f);
            if (ImGui::Button ("Panel")) panel->set_open (!panel->is_open ());
            if (ImGui::IsItemHovered ()) ImGui::SetTooltip ("Console, profiler and assets.\nAlso with the key to the left of the 1");
        }

        ImGui::BeginDisabled (mode == Mode::playing);

        const auto choice = [this] (const char * label, Gizmo::Mode value)
        {
            if (ImGui::RadioButton (label, gizmo.mode == value)) gizmo.mode = value;
            ImGui::SameLine ();
        };

        choice ("Move  W",   Gizmo::Mode::move  );
        choice ("Rotate  E", Gizmo::Mode::rotate);
        choice ("Scale  R",  Gizmo::Mode::scale );

        ImGui::Checkbox ("Local", &gizmo.local);
        ImGui::EndDisabled ();

        ImGui::SameLine ();
        ImGui::TextDisabled ("(keys)");

        if (ImGui::IsItemHovered ())
        {
            ImGui::SetTooltip ("Right mouse + WASD QE   fly, Shift faster\nWheel                   forwards and backwards\n"
                               "Click                   select; again, a part of it\nF                       go to the selection\n"
                               "Ctrl while dragging     snap\nCtrl+D  Del             duplicate, delete\nCtrl+Z  Ctrl+Y  Ctrl+S  undo, redo, save");
        }

        ImGui::End ();
    }

}
