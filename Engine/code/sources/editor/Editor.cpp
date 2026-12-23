// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "editor/Editor.hpp"

#include "Look.hpp"
#include "Widgets.hpp"

#include "components.hpp"
#include "core/Project.hpp"
#include "core/Kernel.hpp"
#include "core/Log.hpp"
#include "core/Window.hpp"
#include "editor/Asset_List.hpp"
#include "resources/Resource_Manager.hpp"
#include "scene/Scene.hpp"
#include "systems/Debug_UI_System.hpp"
#include "systems/Raycast.hpp"
#include "systems/Render_System.hpp"
#include "systems/Ui_System.hpp"

#include <imgui.h>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cmath>
#include <exception>
#include <optional>
#include <stdexcept>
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

        /// Its place is the one in the interface, not the one of its Transform.
        bool is_ui (const Registry & registry, Entity entity) { return registry.has< Ui_Element >(entity) || registry.has< Ui_Canvas >(entity); }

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

        /// The one of the objects that are created from a menu.
        std::shared_ptr< Material > plain_material (Resource_Manager & resources)
        {
            const std::string name  = "plain";
            const auto        names = resources.material_names ();

            if (std::ranges::find (names, name) != names.end ()) return resources.material (name);

            auto material       = std::make_shared< Material >();
            material->shader    = resources.shader ("lit");
            material->color     = glm::vec3(0.82f);
            material->roughness = 0.6f;

            resources.add_material (name, material);

            return material;
        }

    }

    Editor::Editor
    (
        Registry & given_registry, Kernel & given_kernel, Window & given_window, Scene & given_scene, Resource_Manager & given_resources,
        Renderer & given_renderer, Render_System & given_render_system, Ui_System & given_ui_system, Debug_UI_System & given_debug_ui
    )
    :
        registry     (given_registry     ),
        kernel       (given_kernel       ),
        window       (given_window       ),
        scene        (given_scene        ),
        resources    (given_resources    ),
        renderer     (given_renderer     ),
        render_system(given_render_system),
        ui_system    (given_ui_system    ),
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

        gizmo     .cancel ();
        ui_handles.cancel ();
        ui_system.get_visible () = true;
        ui_system.reveal (null_entity);
        camera_goal.reset ();
        flying = false;
        mode   = Mode::playing;
        kernel.set_simulation_running (true);
        render_system.set_free_view (std::nullopt);
    }

    void Editor::pause ()
    {
        if (mode != Mode::playing) return;

        mode = Mode::paused;
        kernel.set_simulation_running (false);
        window.set_mouse_captured (false);
        debug_ui.set_visible (true);
        take_game_camera ();
    }

    void Editor::stop ()
    {
        if (mode == Mode::editing) return;

        camera_goal.reset ();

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

    void Editor::create_scene ()
    {
        if (mode != Mode::editing) stop ();

        next_frame = [this]
        {
            plain_material (resources);                  // the floor has it

            scene.from_text (get_default_scene ());
            scene.set_path  ("");

            undo_steps.clear ();
            redo_steps.clear ();

            debug_ui.set_selected (null_entity);

            camera         = {};
            before_playing = {};
            saved          = {};
            current        = take_snapshot ();
        };
    }

    void Editor::save_as (const std::string & path)
    {
        const std::string before = scene.get_path ();

        scene.set_path (path);
        save ();

        // It could not be written: the scene is still the other one.
        if (has_unsaved_changes ()) scene.set_path (before);
    }

    void Editor::save ()
    {
        if (mode != Mode::editing) { log_warning ("Editor: stop the game before saving"); return; }

        try
        {
            if (scene.get_path ().empty ()) throw std::runtime_error ("this scene needs a name: File, Save as");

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

    void Editor::begin_frame (float delta_time)
    {
        if (next_frame)
        {
            try { std::exchange (next_frame, nullptr) (); }
            catch (const std::exception & exception) { log_error ("Editor: %s", exception.what ()); }
        }

        if (std::exchange (stops_soon, false)) stop ();          // here the camera of the game has already been used once

        reload_timer += delta_time;

        if (reload_timer > 0.5f)
        {
            reload_timer = 0.f;
            resources.reload_changed ();
        }

        handle_shortcuts ();
    }

    void Editor::draw_in_view (const View_Area & given_area, float delta_time)
    {
        area = given_area;

        if (mode == Mode::playing) return;

        move_camera (delta_time);

        const Entity      selected  = debug_ui.get_selected ();
        Transform       * transform = registry.try_get< Transform >(selected);
        const bool        free      = area.hovered && !flying;

        // Over the interface they would only be in the way of editing it.
        if (show_labels && !is_ui (registry, selected)) draw_labels ();

        ui_system.get_visible () = show_ui;
        ui_system.reveal (selected);                                        // what is hidden can be edited too

        bool over_gizmo = false;

        if (is_ui (registry, selected))
        {
            gizmo.cancel ();

            over_gizmo = ui_handles.update (registry, selected, ui_system.get_screen (), area, free);

            if (ui_handles.was_clicked ()) pick ();
        }
        else if (transform)
        {
            const Transform * parent = registry.try_get< Transform >(transform->parent);

            over_gizmo = gizmo.update (*transform, parent ? parent->world : glm::mat4(1.f),
                                       renderer.get_frame ().view, renderer.get_frame ().projection, area, free);
        }
        else
        {
            gizmo.cancel ();
        }

        if (free && !over_gizmo && ImGui::IsMouseClicked (ImGuiMouseButton_Left)) pick ();

        draw_compass ();
    }

    void Editor::end_frame ()
    {
        // A change is recorded when it ends: dragging a slider is one step, not one per frame.

        const bool busy = ImGui::IsAnyItemActive () || gizmo.is_dragging () || ui_handles.is_dragging ();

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
            if (ImGui::IsKeyPressed (ImGuiKey_S, false) && !scene.get_path ().empty ()) save ();        // without a name, the menu asks for one
            if (ImGui::IsKeyPressed (ImGuiKey_D, false)) duplicate ();
            return;
        }

        if (flying) return;                                                 // the same keys fly the camera

        if (ImGui::IsKeyPressed (ImGuiKey_W, false)) gizmo.mode = Gizmo::Mode::move;
        if (ImGui::IsKeyPressed (ImGuiKey_E, false)) gizmo.mode = Gizmo::Mode::rotate;
        if (ImGui::IsKeyPressed (ImGuiKey_R, false)) gizmo.mode = Gizmo::Mode::scale;
        if (ImGui::IsKeyPressed (ImGuiKey_F, false)) focus ();

        if (ImGui::IsKeyPressed (ImGuiKey_Delete, false)) remove_selected ();
    }

    void Editor::remove_selected ()
    {
        if (!registry.valid (debug_ui.get_selected ())) return;

        destroy_branch (registry, debug_ui.get_selected ());
        debug_ui.set_selected (null_entity);
        mark_changed ();
    }

    void Editor::duplicate ()
    {
        if (!registry.valid (debug_ui.get_selected ())) return;

        debug_ui.set_selected (scene.duplicate (debug_ui.get_selected ()));
        mark_changed ();
    }

    void Editor::focus ()
    {
        if (!registry.has< Transform >(debug_ui.get_selected ()) || is_ui (registry, debug_ui.get_selected ())) return;

        const Oriented_Box box = box_of (registry, debug_ui.get_selected ());

        const glm::vec3 forward = orientation (camera.yaw, camera.pitch) * glm::vec3(0.f, 0.f, -1.f);

        Free_Camera goal = camera;
        goal.position = box.center - forward * std::clamp (glm::length (box.half) * 3.f, 2.f, 60.f);
        go_to (goal);
    }

    void Editor::go_to (const Free_Camera & goal)
    {
        // The short way round.
        camera.yaw += std::round ((goal.yaw - camera.yaw) / 360.f) * 360.f;
        camera_goal = goal;
    }

    void Editor::look_from (const glm::vec3 & side)
    {
        // Around what is selected, if there is something, or else around a point ahead.

        const glm::vec3 forward = orientation (camera.yaw, camera.pitch) * glm::vec3(0.f, 0.f, -1.f);

        glm::vec3 center = camera.position + forward * 12.f;

        if (registry.has< Transform >(debug_ui.get_selected ()) && !is_ui (registry, debug_ui.get_selected ())) center = box_of (registry, debug_ui.get_selected ()).center;

        Free_Camera goal = camera;
        goal.position = center + side * std::max (glm::distance (camera.position, center), 2.f);
        goal.pitch    = glm::degrees (std::asin (std::clamp (-side.y, -1.f, 1.f))) * 0.99f;
        if (std::abs (side.y) < 0.9f) goal.yaw = glm::degrees (std::atan2 (side.x, side.z));

        go_to (goal);
    }

    void Editor::move_camera (float delta_time)
    {
        const ImGuiIO & io = ImGui::GetIO ();

        if (area.hovered && ImGui::IsMouseClicked (ImGuiMouseButton_Right)) flying = true;
        if (!ImGui::IsMouseDown (ImGuiMouseButton_Right))                   flying = false;

        const bool zooms = area.hovered && io.MouseWheel != 0.f;

        if (flying || zooms) camera_goal.reset ();

        if (camera_goal)
        {
            const float part = 1.f - std::exp (-delta_time * 14.f);

            camera.position = glm::mix (camera.position, camera_goal->position, part);
            camera.yaw      = glm::mix (camera.yaw,      camera_goal->yaw,      part);
            camera.pitch    = glm::mix (camera.pitch,    camera_goal->pitch,    part);

            if (glm::distance (camera.position, camera_goal->position) < 0.005f && std::abs (camera.yaw - camera_goal->yaw) + std::abs (camera.pitch - camera_goal->pitch) < 0.05f)
            {
                camera.position = camera_goal->position;
                camera.yaw      = camera_goal->yaw;
                camera.pitch    = camera_goal->pitch;
                camera_goal.reset ();
            }
        }

        if (flying)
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

        if (zooms) camera.position += orientation (camera.yaw, camera.pitch) * glm::vec3(0.f, 0.f, -1.f) * io.MouseWheel;

        const glm::mat4 placement = glm::translate (glm::mat4(1.f), camera.position) * glm::mat4_cast (orientation (camera.yaw, camera.pitch));

        render_system.set_free_view (glm::inverse (placement));
    }

    std::pair< Entity, glm::vec3 > Editor::find_under_mouse () const
    {
        const ImVec2            mouse = ImGui::GetIO ().MousePos;
        const Renderer::Frame & frame = renderer.get_frame ();

        const Ray ray = ray_through_screen (area.to_unit ({ mouse.x, mouse.y }), frame.view, frame.projection);

        Entity found    = null_entity;
        float  distance = 1e9f;

        registry.view< Transform >().each ([&] (Entity entity, const Transform & )
        {
            if (is_ui (registry, entity)) return;

            const auto hit = intersect (ray, box_of (registry, entity));

            // 0: the camera is inside, for example of the walls of a room.
            if (hit && hit->distance > 0.f && hit->distance < distance) { distance = hit->distance; found = entity; }
        });

        if (registry.valid (found)) return { found, ray.at (distance) };

        // The ground, if the mouse is not over the horizon or too far.
        const float to_ground = ray.direction.y < 0.f ? -ray.origin.y / ray.direction.y : -1.f;

        return { null_entity, ray.at (to_ground > 0.f && to_ground < 100.f ? to_ground : 10.f) };
    }

    void Editor::drop (const Asset & asset)
    {
        if (asset.type == Asset_Type::texture)
        {
            // Over an image, it becomes its texture.

            const Entity under = find_ui_under_mouse ();

            if (Ui_Image * image = registry.try_get< Ui_Image >(under)) { image->texture = resources.texture (asset.path); debug_ui.set_selected (under); }
            else if (const Entity placed = place (asset); placed != null_entity)
            {
                const ImVec2 mouse = ImGui::GetIO ().MousePos;

                debug_ui.set_selected (placed);

                if (const Ui_Element * parent = registry.try_get< Ui_Element >(registry.get< Transform >(placed).parent); !parent)
                {
                    // Its center where it was dropped. The scale is the one of its canvas.
                    const Ui_Canvas & canvas = registry.get< Ui_Canvas >(registry.get< Transform >(placed).parent);
                    const glm::vec2   ratio  = area.size / glm::max (canvas.reference, glm::vec2(1.f));

                    registry.get< Ui_Element >(placed).position = glm::round ((area.to_unit ({ mouse.x, mouse.y }) - 0.5f) * area.size / std::min (ratio.x, ratio.y));
                }
            }

            mark_changed ();
            return;
        }

        const auto [entity, point] = find_under_mouse ();

        if (asset.type == Asset_Type::material)
        {
            Mesh_Renderer * mesh_renderer = registry.try_get< Mesh_Renderer >(entity);

            if (!mesh_renderer) return;

            mesh_renderer->material = resources.material (asset.path);
            debug_ui.set_selected (entity);
        }
        else if (const Entity placed = place (asset, point); placed != null_entity)
        {
            debug_ui.set_selected (placed);
        }

        mark_changed ();
    }

    void Editor::place_and_select (const Asset & asset)
    {
        if (const Entity placed = place (asset); placed != null_entity) debug_ui.set_selected (placed);

        mark_changed ();
    }

    glm::vec3 Editor::find_place_ahead () const
    {
        const glm::mat4 placement = glm::inverse (renderer.get_frame ().view);

        const Ray ray { glm::vec3(placement[3]), -glm::normalize (glm::vec3(placement[2])) };

        const float to_ground = ray.direction.y < 0.f ? -ray.origin.y / ray.direction.y : -1.f;

        return ray.at (to_ground > 0.f && to_ground < 15.f ? to_ground : 8.f);
    }

    Entity Editor::create (Object object, Entity parent)
    {
        if (object >= Object::canvas) return create_ui (object, parent);

        static constexpr const char * names[] = { "Entity", "Cube", "Sphere", "Plane", "Light", "Sun", "Camera", "Sound", "Particles", "Environment" };

        const Entity entity = registry.create ();

        registry.add< Name >(entity, names[std::size_t(object)]);

        if (object == Object::environment)
        {
            registry.add< Environment_Component >(entity);
        }
        else
        {
            Transform & transform = registry.add< Transform >(entity);

            if (registry.has< Transform >(parent) && !is_ui (registry, parent)) transform.parent = parent;
            else                                   transform.position = find_place_ahead ();

            const auto draws = [&] (const char * mesh) { registry.add< Mesh_Renderer >(entity, resources.mesh (mesh), plain_material (resources)); };

            // Resting on the floor.
            const bool on_floor = transform.parent == null_entity;

            switch (object)
            {
                case Object::cube:      draws ("cube");   if (on_floor) transform.position.y += 0.5f; registry.add< Box_Collider >(entity); break;
                case Object::sphere:    draws ("sphere"); if (on_floor) transform.position.y += 0.5f; registry.add< Box_Collider >(entity); break;
                case Object::plane:     draws ("plane");  transform.scale = glm::vec3(5.f, 1.f, 5.f); break;
                case Object::light:     registry.add< Light_Component   >(entity); if (on_floor) transform.position.y += 2.5f; break;
                case Object::sun:       registry.add< Directional_Light >(entity); transform.rotation = glm::quat (glm::radians (glm::vec3(-45.f, 35.f, 0.f))); break;
                case Object::sound:     registry.add< Audio_Source      >(entity); break;
                case Object::particles: registry.add< Particle_Emitter  >(entity); break;

                case Object::camera:
                {
                    // Sees what the editor sees, and waits for its turn.
                    registry.add< Camera_Component >(entity).active = false;

                    if (on_floor) { transform.position = camera.position; transform.rotation = orientation (camera.yaw, camera.pitch); }
                    break;
                }

                default: break;
            }
        }

        debug_ui.set_selected (entity);
        mark_changed ();

        return entity;
    }

    Entity Editor::create_ui (Object object, Entity parent)
    {
        const auto make = [this] (const char * name, Entity owner)
        {
            const Entity entity = registry.create ();

            registry.add< Name      >(entity, name);
            registry.add< Transform >(entity).parent = owner;
            return entity;
        };

        const auto finish = [this] (Entity entity)
        {
            debug_ui.set_selected (entity);
            mark_changed ();
            return entity;
        };

        if (object == Object::canvas)
        {
            const Entity canvas = make ("Interface", null_entity);
            registry.add< Ui_Canvas >(canvas);
            return finish (canvas);
        }

        // Inside what is given or selected if it can have something inside, or else next to it, or
        // else in the first canvas. Without one, a new one.

        const auto can_hold = [this] (Entity entity)
        {
            return registry.has< Ui_Canvas >(entity) || registry.has< Ui_List >(entity)
                || (registry.has< Ui_Image >(entity) && !registry.has< Ui_Button >(entity) && !registry.has< Ui_Bar >(entity));
        };

        if (!is_ui (registry, parent)) parent = debug_ui.get_selected ();

        while (is_ui (registry, parent) && !can_hold (parent)) parent = registry.get< Transform >(parent).parent;

        if (!is_ui (registry, parent))
        {
            parent = null_entity;
            registry.view< Ui_Canvas, Transform >().each ([&parent] (Entity entity, const Ui_Canvas & , const Transform & ) { if (parent == null_entity) parent = entity; });
        }

        if (parent == null_entity) { parent = make ("Interface", null_entity); registry.add< Ui_Canvas >(parent); }

        static constexpr const char * names[] = { "Panel", "Image", "Text", "Button", "Bar", "List" };

        const Entity entity = make (names[std::size_t(object) - std::size_t(Object::panel)], parent);

        Ui_Element & element = registry.add< Ui_Element >(entity);

        const auto add_background = [&] (const glm::vec3 & top, const glm::vec3 & bottom, float opacity, float rounding)
        {
            Ui_Image & image = registry.add< Ui_Image >(entity);
            image.color     = top;
            image.color_end = bottom;
            image.gradient  = top != bottom;
            image.opacity   = opacity;
            image.rounding  = rounding;
        };

        switch (object)
        {
            case Object::panel:  element.size = { 600.f, 400.f }; add_background ({ 0.16f, 0.12f, 0.32f }, { 0.08f, 0.06f, 0.18f }, 0.85f, 28.f); break;
            case Object::image:  element.size = { 200.f, 200.f }; registry.add< Ui_Image >(entity); break;
            case Object::text:   element.size = { 300.f,  60.f }; registry.add< Ui_Text  >(entity); break;

            case Object::button:
                element.size = { 320.f, 80.f };
                add_background ({ 0.98f, 0.42f, 0.55f }, { 0.78f, 0.22f, 0.62f }, 1.f, 24.f);
                registry.add< Ui_Button >(entity);
                registry.add< Ui_Text   >(entity).text = "Button";
                break;

            case Object::bar:
            {
                element.size = { 400.f, 36.f };
                add_background ({ 0.06f, 0.05f, 0.14f }, { 0.06f, 0.05f, 0.14f }, 0.75f, 18.f);

                Ui_Bar & bar  = registry.add< Ui_Bar >(entity);
                bar.value     = 0.7f;
                bar.color     = { 0.45f, 0.95f, 0.60f };
                bar.color_end = { 0.15f, 0.70f, 0.55f };
                bar.rounding  = 14.f;
                break;
            }

            case Object::list:
                element.size = { 420.f, 100.f };
                add_background ({ 0.16f, 0.12f, 0.32f }, { 0.08f, 0.06f, 0.18f }, 0.85f, 28.f);
                registry.add< Ui_List >(entity);
                break;

            default: break;
        }

        return finish (entity);
    }

    Entity Editor::place (const Asset & asset) { return place (asset, find_place_ahead ()); }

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

            if (asset.type == Asset_Type::texture)
            {
                const Entity image = create_ui (Object::image, null_entity);

                registry.get< Name     >(image).value       = asset.get_name ();
                registry.get< Ui_Image >(image).texture     = resources.texture (asset.path);
                registry.get< Ui_Image >(image).keep_aspect = true;
                return image;
            }

            if (asset.type == Asset_Type::sound)
            {
                const Entity source = registry.create ();

                registry.add< Name         >(source, asset.get_name ());
                registry.add< Transform    >(source).position = point + glm::vec3(0.f, 0.5f, 0.f);
                registry.add< Audio_Source >(source).sound    = resources.sound (asset.path);

                return source;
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

    Entity Editor::find_ui_under_mouse () const
    {
        const ImVec2    mouse = ImGui::GetIO ().MousePos;
        const glm::vec2 point = glm::vec2(mouse.x, mouse.y) - area.position;

        const auto & items = ui_system.get_screen ().items;

        // The last ones are on top. The ones that cannot be seen are selected in the hierarchy.

        const auto found = std::find_if (items.rbegin (), items.rend (), [&] (const Ui_Item & item)
        {
            return item.rect.contains (point) && registry.valid (item.entity)
                && (registry.has< Ui_Image >(item.entity) || registry.has< Ui_Text >(item.entity) || registry.has< Ui_Bar >(item.entity) || registry.has< Ui_Button >(item.entity));
        });

        return found != items.rend () ? found->entity : null_entity;
    }

    void Editor::pick ()
    {
        if (const Entity element = find_ui_under_mouse (); element != null_entity)
        {
            debug_ui.set_selected (element);

            if (ImGui::IsMouseDown (ImGuiMouseButton_Left)) ui_handles.grab (element, ui_system.get_screen ());
            return;
        }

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
        if (!debug_ui.is_visible () || !registry.has< Transform >(debug_ui.get_selected ()) || is_ui (registry, debug_ui.get_selected ())) return;

        const Oriented_Box box = box_of (registry, debug_ui.get_selected ());

        glm::mat4 model = glm::translate (glm::mat4(1.f), box.center) * glm::mat4(box.axes);
        model = glm::scale (model, box.half * 2.f + 0.02f);

        renderer.submit (*box_mesh, *selection_material, model);
        renderer.flush  (true);
    }

    void Editor::draw_labels ()
    {
        // Lights, cameras and empty entities cannot be seen: an icon and their name mark where they are.

        const Renderer::Frame & frame = renderer.get_frame ();
        ImDrawList            & list  = *ImGui::GetWindowDrawList ();
        const float             size  = ui::em () * 1.35f;

        registry.view< Transform, Name >().each ([&] (Entity entity, const Transform & transform, const Name & name)
        {
            if (registry.has< Mesh_Renderer >(entity) || is_ui (registry, entity) || !children_of (registry, entity).empty ()) return;

            const glm::vec4 clip = frame.projection * frame.view * glm::vec4(transform.get_world_position (), 1.f);
            if (clip.w < 0.1f) return;

            const glm::vec2 point = area.to_screen (glm::vec2(clip) / clip.w);
            const Look      look  = look_of (registry, entity);
            const bool      is_on = entity == debug_ui.get_selected ();
            const ImVec2    text  = ImGui::CalcTextSize (name.value.c_str ());

            const ImVec2 corner (point.x - size * 0.5f, point.y - size * 0.5f);

            // A dark pill under it: the scene can have any colour.
            list.AddRectFilled ({ corner.x - 4.f, corner.y - 3.f }, { corner.x + size + text.x + 12.f, corner.y + size + 3.f }, is_on ? ui::color (look.tint, 0.85f) : IM_COL32(12, 10, 24, 150), size);

            const ImU32 front = is_on ? ui::color (choose_text_color (ui::theme ().get (look.tint))) : IM_COL32(255, 255, 255, 235);

            ui::draw_icon (list, look.icon, corner, size, is_on ? front : ui::color (look.tint));
            list.AddText  ({ corner.x + size + 5.f, point.y - text.y * 0.5f }, front, name.value.c_str ());
        });
    }

    void Editor::draw_compass ()
    {
        // The axes of the world as the camera sees them. A click looks from that side.

        const float     radius = ui::em () * 2.9f, ball = ui::em () * 0.62f;
        const glm::vec2 center (area.position.x + area.size.x - radius - ui::em (), area.position.y + radius + ui::em ());

        if (area.size.x < radius * 5.f || area.size.y < radius * 4.f) return;

        const glm::mat3 view  = glm::mat3(renderer.get_frame ().view);
        const ImVec2    mouse = ImGui::GetIO ().MousePos;

        struct Tip { glm::vec3 side; glm::vec2 point; float depth; int axis; bool positive; };

        std::vector< Tip > tips;

        for (int axis = 0; axis < 3; ++axis)
        {
            for (const float sign : { 1.f, -1.f })
            {
                glm::vec3 side (0.f);
                side[axis] = sign;

                const glm::vec3 seen = view * side;

                tips.push_back ({ side, center + glm::vec2(seen.x, -seen.y) * (radius - ball), seen.z, axis, sign > 0.f });
            }
        }

        std::ranges::sort (tips, {}, &Tip::depth);                          // the nearest at the end, on top

        ImGui::SetCursorScreenPos ({ center.x - radius, center.y - radius });

        const bool pressed = ImGui::InvisibleButton ("compass", { radius * 2.f, radius * 2.f });
        const bool hovered = ImGui::IsItemHovered ();

        const Tip * chosen = nullptr;
        if (hovered) for (const Tip & tip : tips) if (glm::distance (tip.point, glm::vec2(mouse.x, mouse.y)) < ball * 1.3f) chosen = &tip;

        ImDrawList & list = *ImGui::GetWindowDrawList ();

        list.AddCircleFilled ({ center.x, center.y }, radius, IM_COL32(12, 10, 24, hovered ? 150 : 90));

        static constexpr Tint         tints[] = { Tint::red, Tint::green, Tint::blue };
        static constexpr const char * names[] = { "X", "Y", "Z" };

        for (const Tip & tip : tips)
        {
            const float strength = 0.55f + 0.45f * std::clamp (tip.depth + 0.5f, 0.f, 1.f);
            const ImU32 color    = ui::color (tints[tip.axis], &tip == chosen ? 1.f : strength);

            if (tip.positive)
            {
                list.AddLine         ({ center.x, center.y }, { tip.point.x, tip.point.y }, color, 2.5f);
                list.AddCircleFilled ({ tip.point.x, tip.point.y }, ball, color);

                const ImVec2 text = ImGui::CalcTextSize (names[tip.axis]);
                list.AddText ({ tip.point.x - text.x * 0.5f, tip.point.y - text.y * 0.5f }, ui::color (choose_text_color (ui::theme ().get (tints[tip.axis]))), names[tip.axis]);
            }
            else
            {
                list.AddCircleFilled ({ tip.point.x, tip.point.y }, ball * 0.8f, ui::color (tints[tip.axis], &tip == chosen ? 0.9f : 0.25f));
                list.AddCircle       ({ tip.point.x, tip.point.y }, ball * 0.8f, color, 0, 1.5f);
            }
        }

        if (chosen && pressed) look_from (chosen->side);
        if (chosen)            ImGui::SetTooltip ("Look from %s%s", chosen->positive ? "" : "-", names[chosen->axis]);
    }

}
