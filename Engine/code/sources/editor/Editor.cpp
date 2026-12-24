// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "editor/Editor.hpp"

#include "Look.hpp"
#include "Widgets.hpp"

#include "components.hpp"
#include "core/Project.hpp"
#include "core/Kernel.hpp"
#include "core/Log.hpp"
#include "core/Platform.hpp"
#include "core/Profiler.hpp"
#include "core/Window.hpp"
#include "editor/Asset_List.hpp"
#include "editor/Scene_Folders.hpp"
#include "resources/Asset_Paths.hpp"
#include "resources/Resource_Manager.hpp"
#include "scripting/Lua_Runtime.hpp"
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
#include <filesystem>
#include <fstream>
#include <optional>
#include <stdexcept>
#include <unordered_set>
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
        if (mode == Mode::editing)
        {
            record_changes ();
            before_playing  = take_snapshot ();
            edit_camera     = camera;
            has_edit_camera = true;
            edited_path     = scene.get_path ();
        }

        mark_folders (registry, false);                  // the first image of the game is complete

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

        if (scripts) (void) scripts->take_scene ();             // one asked for and not loaded yet

        next_frame = [this, path = std::exchange (edited_path, {})]
        {
            // The program starts playing: then what comes back is the file.
            if (before_playing.scene.empty ())
            {
                if (path.empty ()) scene.reload ();
                else               scene.load   (path);
            }
            else
            {
                restore        (before_playing);
                scene.set_path (path);
            }

            current = take_snapshot ();

            if (before_playing.scene.empty ()) saved = current;
        };
    }

    void Editor::toggle_play ()
    {
        if (mode == Mode::editing) play ();
        else                       stop ();
    }

    void Editor::toggle_pause ()
    {
        if      (mode == Mode::playing) pause ();
        else if (mode == Mode::paused)  play  ();
    }

    void Editor::open (const std::string & path)
    {
        next_frame = [this, path]
        {
            scene    .load           (path);
            resources.load_materials ("materials.json");

            if (mode != Mode::editing) edited_path = scene.get_path ();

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
        return { scene.to_text (), resources.materials_to_text (), scene.addresses_of (debug_ui.get_selection ()) };
    }

    void Editor::restore (const Snapshot & snapshot)
    {
        // Loading changes every entity: what was open in the hierarchy is found again after it.

        std::vector< Entity > objects;

        for (const Entity entity : unfolded) if (registry.valid (entity) && !registry.has< Scene_Folder >(entity)) objects.push_back (entity);

        const std::vector< std::string > open_objects = scene.addresses_of (objects);
        const std::vector< Entity      > before       = all_folders (registry);

        std::vector< std::size_t > open_places;

        for (std::size_t i = 0; i < before.size (); ++i) if (unfolded.contains (before[i])) open_places.push_back (i);

        remember_open_folders ();

        resources.materials_from_text (snapshot.materials, true);
        scene    .from_text           (snapshot.scene);
        debug_ui .set_selection       (scene.entities_at (snapshot.selected));

        unfolded.clear ();

        for (const Entity entity : scene.entities_at (open_objects)) unfolded.insert (entity);

        const std::vector< Entity > after = all_folders (registry);

        // With the same folders they are in the same order, even if one has another name now.
        if (after.size () == before.size ()) for (const std::size_t i : open_places) unfolded.insert (after[i]);
        else for (const Entity folder : after) if (open_folders.contains (folder_path (registry, folder))) unfolded.insert (folder);
    }

    void Editor::remember_open_folders ()
    {
        for (const Entity folder : all_folders (registry))
        {
            if (unfolded.contains (folder)) open_folders.insert (folder_path (registry, folder));
            else                            open_folders.erase  (folder_path (registry, folder));
        }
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

        // A program that starts playing: this is the scene it started with.
        if (mode != Mode::editing && edited_path.empty () && before_playing.scene.empty ()) edited_path = scene.get_path ();

        reload_timer += delta_time;

        if (reload_timer > 0.5f)
        {
            reload_timer = 0.f;
            resources.reload_changed ();

            if (scripts && !scripts->reload_changed ().empty ())
            {
                // Other fields: the prefabs are read again, and what there is now is where undo starts.
                scene.forget_prefabs ();

                if (mode == Mode::editing && !next_frame)
                {
                    const bool was_saved = current == saved;

                    current = take_snapshot ();

                    if (was_saved) saved = current;
                }
            }
        }
    }

    void Editor::draw_in_view (const View_Area & given_area, float delta_time)
    {
        area = given_area;

        if (mode == Mode::playing) return;

        move_camera (delta_time);

        const Entity selected = debug_ui.get_selected ();
        const bool   free     = area.hovered && !flying;
        const bool   adds     = ImGui::GetIO ().KeyCtrl || ImGui::GetIO ().KeyShift;

        ui_system.get_visible () = show_ui;
        ui_system.reveal (selected);                                        // what is hidden can be edited too

        // The handles are on the active one, or on what it is inside of if that is selected too.

        const std::vector< Entity > roots = get_selected_roots ();

        Entity leader = selected;

        for (Entity above = selected; registry.has< Transform >(above); above = registry.get< Transform >(above).parent)
        {
            if (std::ranges::find (roots, above) != roots.end ()) leader = above;
        }

        bool over_gizmo = false;

        if (!can_touch (leader))
        {
            gizmo     .cancel ();                                           // what is locked has no handles
            ui_handles.cancel ();
        }
        else if (is_ui (registry, leader))
        {
            gizmo.cancel ();

            for (const Entity entity : roots)
            {
                const Ui_Item * item = entity != leader ? ui_system.get_screen ().find (entity) : nullptr;

                if (!item) continue;

                const glm::vec2 from = area.position + item->rect.position, to = from + item->rect.size;
                ImGui::GetWindowDrawList ()->AddRect ({ from.x, from.y }, { to.x, to.y }, ui::color (Tint::pink, 0.7f), 0.f, ui::px (1.5f));
            }

            move_together (leader, roots, [&] { over_gizmo = ui_handles.update (registry, leader, roots, ui_system.get_screen (), area, free && !adds); });

            if (ui_handles.was_clicked ()) pick ();
        }
        else if (Transform * const transform = registry.try_get< Transform >(leader))
        {
            const Transform * parent = registry.try_get< Transform >(transform->parent);

            move_together (leader, roots, [&]
            {
                over_gizmo = gizmo.update (*transform, parent ? parent->world : glm::mat4(1.f),
                                           renderer.get_frame ().view, renderer.get_frame ().projection, area, free);
            });
        }
        else
        {
            gizmo.cancel ();
        }

        update_box (free && !over_gizmo);

        // After the handles, so that no axis crosses a name. Over the interface they would only be
        // in the way of editing it.
        if (show_labels && !is_ui (registry, selected)) draw_labels ();

        draw_compass ();
    }

    void Editor::move_together (Entity leader, const std::vector< Entity > & roots, const std::function< void () > & change)
    {
        if (is_ui (registry, leader))
        {
            Ui_Element * element = registry.try_get< Ui_Element >(leader);

            const Ui_Element before = element ? *element : Ui_Element{};

            change ();

            if (!element || (element->position == before.position && element->size == before.size)) return;

            for (const Entity entity : roots)
            {
                Ui_Element * other = entity != leader && can_touch (entity) ? registry.try_get< Ui_Element >(entity) : nullptr;

                if (!other) continue;

                other->position += element->position - before.position;
                other->size     += element->size     - before.size;
            }

            return;
        }

        Transform     & transform = registry.get< Transform >(leader);
        const Transform before    = transform;
        const bool      dragging  = gizmo.is_dragging ();

        change ();

        if (!gizmo.is_dragging ()) { followers.clear (); return; }

        const auto parent_of = [this] (const Transform & child)
        {
            const Transform * parent = registry.try_get< Transform >(child.parent);
            return parent ? parent->world : glm::mat4(1.f);
        };

        if (!dragging)
        {
            leader_start = before;
            followers.clear ();

            for (const Entity entity : roots)
            {
                if (entity == leader || is_ui (registry, entity) || !can_touch (entity) || !registry.has< Transform >(entity)) continue;

                const Transform & start = registry.get< Transform >(entity);
                followers.push_back ({ entity, start, parent_of (start) });
            }
        }

        // From how they were at the start, as the handles do: errors do not add up.

        for (const Follower & follower : followers)
        {
            if (registry.has< Transform >(follower.entity)) registry.get< Transform >(follower.entity) = Gizmo::follow (leader_start, transform, parent_of (transform), follower.start, follower.parent);
        }
    }

    void Editor::update_box (bool can_start)
    {
        const ImGuiIO & io = ImGui::GetIO ();
        const glm::vec2 mouse (io.MousePos.x, io.MousePos.y);

        if (can_start && ImGui::IsMouseClicked (ImGuiMouseButton_Left))
        {
            // An element of the interface is dragged at once; anything else can be the corner of a box.
            if (find_ui_under_mouse () != null_entity) { pick (); return; }

            box_start  = mouse;
            before_box = io.KeyCtrl || io.KeyShift ? debug_ui.get_selection () : std::vector< Entity >{};
        }

        if (!box_start) return;

        const glm::vec2 from = glm::min (*box_start, mouse), to = glm::max (*box_start, mouse);
        const bool      is_a_box = glm::distance (from, to) > ui::px (5.f);

        if (!ImGui::IsMouseDown (ImGuiMouseButton_Left))
        {
            box_start.reset ();
            if (!is_a_box) pick ();
            return;
        }

        if (!is_a_box) return;

        select_in_box (from, to);

        ImDrawList & list = *ImGui::GetWindowDrawList ();
        list.AddRectFilled ({ from.x, from.y }, { to.x, to.y }, ui::color (ui::theme ().accent, 0.18f), ui::px (3.f));
        list.AddRect       ({ from.x, from.y }, { to.x, to.y }, ui::color (ui::theme ().accent), ui::px (3.f), ui::px (1.5f));
    }

    void Editor::select_in_box (const glm::vec2 & from, const glm::vec2 & to)
    {
        std::vector< Entity > chosen = before_box;

        const auto is_inside = [&] (const glm::vec2 & point) { return glm::all (glm::greaterThanEqual (point, from)) && glm::all (glm::lessThanEqual (point, to)); };

        // While the interface is being edited, only of the interface; if not, only of the world.

        if (is_ui (registry, debug_ui.get_selected ()))
        {
            for (const Ui_Item & item : ui_system.get_screen ().items)
            {
                const glm::vec2 corner = area.position + item.rect.position;

                if (registry.has< Ui_Element >(item.entity) && can_touch (item.entity) && is_inside (corner) && is_inside (corner + item.rect.size)) chosen.push_back (item.entity);
            }

            if (!chosen.empty ()) debug_ui.set_selection (chosen);              // or the next box would be of the world
            return;
        }

        const glm::mat4 to_clip = renderer.get_frame ().projection * renderer.get_frame ().view;

        registry.view< Transform >().each ([&] (Entity entity, const Transform & )
        {
            const Mesh_Renderer * mesh_renderer = registry.try_get< Mesh_Renderer >(entity);

            if (is_ui (registry, entity) || !can_touch (entity) || (mesh_renderer && !mesh_renderer->visible)) return;

            // The whole of it: the floor is behind everything.

            const Oriented_Box box = box_of (registry, entity);

            for (int corner = 0; corner < 8; ++corner)
            {
                const glm::vec3 side (corner & 1 ? 1.f : -1.f, corner & 2 ? 1.f : -1.f, corner & 4 ? 1.f : -1.f);
                const glm::vec4 clip = to_clip * glm::vec4(box.center + box.axes * (box.half * side), 1.f);

                if (clip.w < 0.05f || !is_inside (area.to_screen (glm::vec2(clip) / clip.w))) return;
            }

            // As with a click, of a group its root.

            Entity root = entity;
            for (int depth = 0; depth < 64 && registry.has< Transform >(registry.get< Transform >(root).parent); ++depth) root = registry.get< Transform >(root).parent;

            chosen.push_back (root);
        });

        debug_ui.set_selection (chosen);
    }

    std::vector< Entity > Editor::get_selected_roots () const
    {
        std::vector< Entity > roots;

        for (const Entity entity : debug_ui.get_selection ())
        {
            if (!registry.valid (entity)) continue;

            bool              inside    = false;
            const Transform * transform = registry.try_get< Transform >(entity);

            for (int depth = 0; depth < 64 && transform && !inside; ++depth)
            {
                inside    = debug_ui.is_selected (transform->parent);
                transform = registry.try_get< Transform >(transform->parent);
            }

            if (!inside) roots.push_back (entity);
        }

        return roots;
    }

    bool Editor::can_touch (Entity entity) const
    {
        return !registry.has< Editor_Hidden >(entity) && !registry.has< Editor_Locked >(entity);
    }

    void Editor::end_frame ()
    {
        // Seen by the next image, so before anything returns.
        {
            const Profile_Scope scope ("Folders");
            mark_folders (registry, mode == Mode::editing);
        }

        // A change is recorded when it ends: dragging a slider is one step, not one per frame.

        const bool busy = ui::take_touched () || ImGui::IsAnyItemActive () || gizmo.is_dragging () || ui_handles.is_dragging ();

        if (mode == Mode::editing && was_busy && !busy && !next_frame) record_changes ();

        was_busy = busy;
    }

    void Editor::remove_selected ()
    {
        const std::vector< Entity > roots = get_selected_roots ();

        if (roots.empty ()) return;

        for (const Entity entity : roots) if (registry.valid (entity)) destroy_branch (registry, entity);

        debug_ui.set_selected (null_entity);
        mark_changed ();
    }

    void Editor::duplicate ()
    {
        std::vector< Entity > copies;

        for (const Entity entity : get_selected_roots ()) copies.push_back (scene.duplicate (entity));

        if (copies.empty ()) return;

        for (const Entity copy : copies) ui::pulse (std::uint64_t(int(copy)));

        debug_ui.set_selection (copies);
        mark_changed ();
    }

    void Editor::select_all ()
    {
        const bool of_the_interface = is_ui (registry, debug_ui.get_selected ());

        std::vector< Entity > chosen;

        registry.each ([&] (Entity entity)
        {
            const Transform * transform = registry.try_get< Transform >(entity);

            if (!can_touch (entity)) return;

            if (of_the_interface) { if (registry.has< Ui_Element >(entity)) chosen.push_back (entity); }
            else if (!is_ui (registry, entity) && !(transform && registry.valid (transform->parent))) chosen.push_back (entity);
        });

        debug_ui.set_selection (chosen);
    }

    void Editor::group ()
    {
        std::vector< Entity > roots = get_selected_roots ();
        std::erase_if (roots, [this] (Entity entity) { return !registry.has< Transform >(entity) || is_ui (registry, entity); });

        if (roots.empty ()) return;

        // Inside the same thing where they were, if it is the same for all.

        Entity    parent = registry.get< Transform >(roots.front ()).parent;
        glm::vec3 center (0.f);

        for (const Entity entity : roots)
        {
            const Transform & transform = registry.get< Transform >(entity);

            if (transform.parent != parent) parent = null_entity;
            center += transform.get_world_position () / float(roots.size ());
        }

        // Asked before moving them: then they are inside the group, and it is the one in the folder.
        Entity folder = folder_of (registry, roots.front ());

        for (const Entity child : roots) if (folder_of (registry, child) != folder) folder = null_entity;

        const Entity      entity = registry.create ();
        const Transform * above  = registry.try_get< Transform >(parent);
        const glm::mat4   around = above ? above->world : glm::mat4(1.f);

        Transform place;
        place.parent   = above ? parent : null_entity;
        place.position = glm::vec3(glm::inverse (around) * glm::vec4(center, 1.f));
        place.world    = around * place.get_local_matrix ();

        registry.add< Name      >(entity, "Group");
        registry.add< Transform >(entity, place);

        for (const Entity child : roots) set_parent (registry, child, entity);

        if (!above && folder != null_entity) engine::put_in_folder (registry, entity, folder);

        debug_ui.set_selected (entity);
        mark_changed ();
    }

    namespace
    {

        /// The name, or with a number after it if there is a folder with it.
        std::string free_folder_name (const Registry & registry, std::string name)
        {
            std::unordered_set< std::string > taken;

            for (const Entity folder : all_folders (registry))
            {
                if (const Name * label = registry.try_get< Name >(folder)) taken.insert (label->value);
            }

            if (!taken.contains (name)) return name;

            const std::size_t space = name.find_last_of (' ');

            if (space != std::string::npos && space + 1 < name.size () && name.find_first_not_of ("0123456789", space + 1) == std::string::npos) name.erase (space);

            std::string found = name;

            for (int i = 2; taken.contains (found); ++i) found = name + " " + std::to_string (i);

            return found;
        }

    }

    Entity Editor::create_folder (Entity inside, bool with_selection)
    {
        std::vector< Entity > content;

        if (with_selection) content = get_selected_roots ();

        std::erase_if (content, [this] (Entity entity) { return registry.has< Ui_Element >(entity); });

        // As a group does: inside the folder where all of it was.
        if (inside == null_entity && !content.empty ())
        {
            inside = folder_of (registry, content.front ());

            for (const Entity entity : content) if (folder_of (registry, entity) != inside) inside = null_entity;
        }

        const std::string name   = free_folder_name (registry, "Folder");
        const Entity      folder = registry.create ();

        ++folders_made;
        registry.add< Name         >(folder, name);
        registry.add< Scene_Folder >(folder);

        engine::put_in_folder (registry, folder, inside);

        for (const Entity entity : content) engine::put_in_folder (registry, entity, folder);

        ui::pulse     (std::uint64_t(int(folder)));
        unfold_folder (folder);
        mark_changed  ();

        return folder;
    }

    void Editor::put_in_folder (const std::vector< Entity > & entities, Entity folder)
    {
        bool moved = false, refused = false;

        for (const Entity entity : entities)
        {
            if (!registry.valid (entity)) continue;

            if (engine::put_in_folder (registry, entity, folder)) moved = true;
            else refused |= registry.has< Ui_Element >(entity);
        }

        if (refused) log_info ("Editor: an element of an interface stays in its canvas; the canvas can go in a folder");

        if (!moved) return;

        unfold_folder (folder);
        mark_changed  ();
    }

    void Editor::remove_folder (Entity folder, bool with_content)
    {
        if (!registry.has< Scene_Folder >(folder)) return;

        remember_open_folders ();                                           // undone, it comes back open
        engine::remove_folder (registry, folder, with_content);

        debug_ui.set_selection (debug_ui.get_selection ());                 // without what is gone
        mark_changed ();
    }

    void Editor::duplicate_folder (Entity folder)
    {
        if (!registry.has< Scene_Folder >(folder)) return;

        const auto copy = [this] (const auto & self, Entity original, Entity inside, int depth) -> void
        {
            // What it has, found before the copy exists.
            const std::vector< Entity > folders = folders_in (registry, original);
            std::vector< Entity >       objects = objects_in (registry, original);

            std::erase_if (objects, [&] (Entity entity) { return folder_of (registry, entity) != original; });

            const Name       * label = registry.try_get< Name >(original);
            const std::string  given = label ? label->value : "Folder";
            const std::string  name  = depth > 0 ? given : free_folder_name (registry, given);      // inside the copy they are told apart
            const Scene_Folder data  = registry.get< Scene_Folder >(original);
            const Entity       made  = registry.create ();

            ui::pulse (std::uint64_t(int(made)));

            registry.add< Name         >(made, name);
            registry.add< Scene_Folder >(made, data);

            engine::put_in_folder (registry, made, inside);

            for (const Entity object : objects) engine::put_in_folder (registry, scene.duplicate (object), made);

            if (depth < 64) for (const Entity child : folders) self (self, child, made, depth + 1);
        };

        copy (copy, folder, registry.has< In_Folder >(folder) ? registry.get< In_Folder >(folder).folder : null_entity, 0);

        mark_changed ();
    }

    void Editor::select_folder (Entity folder, bool adds)
    {
        std::vector< Entity > chosen  = adds ? debug_ui.get_selection () : std::vector< Entity >{};
        const std::vector< Entity > objects = objects_in (registry, folder);

        // At the end, so the last one of the folder is the active one.
        for (const Entity entity : objects) std::erase (chosen, entity);

        chosen.insert (chosen.end (), objects.begin (), objects.end ());

        debug_ui.set_selection (chosen);
    }

    void Editor::show_all_folders ()
    {
        bool changed = false;

        registry.view< Scene_Folder >().each ([&] (Scene_Folder & folder)
        {
            changed |= folder.hidden || folder.locked;
            folder.hidden = folder.locked = false;
        });

        if (changed) mark_changed ();
    }

    void Editor::unfold_folder (Entity folder)
    {
        for (int depth = 0; depth < 64 && registry.has< Scene_Folder >(folder); ++depth)
        {
            unfolded.insert (folder);
            folder = folder_of (registry, folder);
        }
    }

    void Editor::make_prefab (Entity entity, const std::string & path)
    {
        if (mode != Mode::editing) { log_warning ("Editor: stop the game before making a prefab"); return; }

        next_frame = [this, entity, path]
        {
            const auto addresses = scene.addresses_of (debug_ui.get_selection ());

            if (scene.make_prefab (entity, path)) debug_ui.set_selection (scene.entities_at (addresses));

            record_changes ();
        };
    }

    void Editor::apply_to_prefab (Entity instance)
    {
        if (mode != Mode::editing || !registry.has< Prefab_Instance >(instance)) return;

        next_frame = [this, instance]
        {
            const auto addresses = scene.addresses_of (debug_ui.get_selection ());

            if (scene.make_prefab (instance, registry.get< Prefab_Instance >(instance).path)) debug_ui.set_selection (scene.entities_at (addresses));

            // The steps before this one were made with the prefab as it was.
            undo_steps.clear ();
            redo_steps.clear ();
            current = take_snapshot ();
        };
    }

    void Editor::revert_to_prefab (Entity instance)
    {
        next_frame = [this, instance]
        {
            const auto addresses = scene.addresses_of ({ instance });

            scene.revert_to_prefab (instance);
            debug_ui.set_selection (scene.entities_at (addresses));
            record_changes ();
        };
    }

    void Editor::unpack (Entity instance)
    {
        scene.unpack (instance);
        mark_changed ();
    }

    void Editor::change_texts (const Text_Change & change, const Text_Change & change_library)
    {
        const auto apply = [&] (Snapshot & snapshot)
        {
            snapshot.scene     = change (snapshot.scene);
            snapshot.materials = change_library ? change_library (snapshot.materials) : change (snapshot.materials);
        };

        for (Snapshot & step : undo_steps) apply (step);
        for (Snapshot & step : redo_steps) apply (step);

        const bool is_saved = saved == current;

        apply (saved);
        apply (current);

        restore (current);

        // The order of the materials can be another one.
        current = take_snapshot ();
        if (is_saved) saved = current;
    }

    void Editor::move_asset (const std::string & from, const std::string & to, std::function< void () > then)
    {
        if (from == to) return;

        move_assets ({ { from, to } }, [then = std::move(then)] (const Moves & done) { if (then && !done.empty ()) then (); });
    }

    void Editor::move_assets (Moves moves, std::function< void (const Moves & done) > then)
    {
        if (mode != Mode::editing) { log_warning ("Editor: stop the game before moving assets"); return; }

        if (moves.empty ()) return;

        next_frame = [this, moves = std::move(moves), then = std::move(then)]
        {
            record_changes ();

            Moves               done;
            std::vector< bool > folders;

            for (const auto & [from, to] : moves)
            {
                std::error_code error;
                const bool      is_folder = std::filesystem::is_directory (platform::from_utf8 (resources.get_root () + from), error);

                try
                {
                    resources.move_file (from, to);
                }
                catch (const std::exception & exception)
                {
                    log_error ("Editor: %s", exception.what ());
                    continue;
                }

                scene.set_path (follow_move (scene.get_path (), from, to));

                done   .emplace_back (from, to);
                folders.push_back    (is_folder);
            }

            if (done.empty ()) return;

            change_texts ([&] (std::string text)
            {
                for (std::size_t i = 0; i < done.size (); ++i) text = change_paths (std::move(text), done[i].first, done[i].second, folders[i]);
                return text;
            });

            if (then) then (done);
        };
    }

    bool Editor::create_scene_file (const std::string & path)
    {
        const std::filesystem::path file = platform::from_utf8 (resources.get_root () + path);
        std::error_code             error;

        if (std::filesystem::exists (file, error)) return false;

        // The floor has it: if it is new, the library is written with it.
        const auto names = resources.material_names ();

        if (std::ranges::find (names, "plain") == names.end ())
        {
            plain_material (resources);

            try                                      { resources.save_materials ("materials.json"); }
            catch (const std::exception & exception) { log_error ("Editor: %s", exception.what ()); }
        }

        std::filesystem::create_directories (file.parent_path (), error);

        std::ofstream output (file, std::ios::binary);
        output << get_default_scene ();

        return bool(output);
    }

    void Editor::rename_material (const std::string & from, const std::string & to, std::function< void () > then)
    {
        if (mode != Mode::editing) { log_warning ("Editor: stop the game before changing names"); return; }

        next_frame = [this, from, to, then = std::move(then)]
        {
            record_changes ();

            resources.rename_material (from, to);

            // In the library, the names are the keys.

            const std::string old_key = "\n  \"" + from + "\": ", new_key = "\n  \"" + to + "\": ";

            change_texts ([&] (const std::string & text)
            {
                std::string changed = change_material_name (text, from, to);
                if (const std::size_t at = changed.find (old_key); at != std::string::npos) changed.replace (at, old_key.size (), new_key);
                return changed;
            });

            if (then) then ();
        };
    }

    void Editor::remove_materials (std::vector< std::string > names, const std::string & replacement, std::function< void () > then)
    {
        if (mode != Mode::editing) { log_warning ("Editor: stop the game before deleting materials"); return; }

        next_frame = [this, names = std::move(names), replacement, then = std::move(then)]
        {
            record_changes ();

            std::vector< std::string > removed;

            for (const std::string & name : names)
            {
                try
                {
                    resources.remove_material (name, replacement);
                    removed.push_back (name);
                }
                catch (const std::exception & exception) { log_error ("Editor: %s", exception.what ()); }
            }

            if (removed.empty ()) return;

            const std::string library = resources.materials_to_text ();

            change_texts
            (
                [&] (std::string text)
                {
                    for (const std::string & name : removed) text = change_material_name (text, name, replacement);
                    return text;
                },
                [&] (std::string text)
                {
                    for (const std::string & name : removed) text = remove_from_library (text, name, replacement, library);
                    return text;
                }
            );

            if (then) then ();
        };
    }

    void Editor::focus ()
    {
        // A ball around everything that is selected.

        glm::vec3 low (1e9f), high (-1e9f);

        for (const Entity entity : debug_ui.get_selection ())
        {
            if (!registry.has< Transform >(entity) || is_ui (registry, entity)) continue;

            const Oriented_Box box = box_of (registry, entity);

            low  = glm::min (low,  box.center - glm::length (box.half));
            high = glm::max (high, box.center + glm::length (box.half));
        }

        if (low.x > high.x) return;

        const glm::vec3 forward = orientation (camera.yaw, camera.pitch) * glm::vec3(0.f, 0.f, -1.f);

        Free_Camera goal = camera;
        goal.position = (low + high) * 0.5f - forward * std::clamp ((high.x - low.x) * 1.5f, 2.f, std::max (60.f, glm::length (high - low)));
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
            // The mouse moves in real pixels, more for the same distance on a finer screen.
            const float turn = 0.2f / area.scale;

            camera.yaw   -= io.MouseDelta.x * turn;
            camera.pitch  = std::clamp (camera.pitch - io.MouseDelta.y * turn, -89.f, 89.f);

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
            if (is_ui (registry, entity) || !can_touch (entity)) return;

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
                ui::pulse (std::uint64_t(int(placed)));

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
            ui::pulse (std::uint64_t(int(placed)));
        }

        mark_changed ();
    }

    void Editor::place_and_select (const Asset & asset)
    {
        if (const Entity placed = place (asset); placed != null_entity)
        {
            debug_ui.set_selected (placed);
            ui::pulse (std::uint64_t(int(placed)));
        }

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
        if (registry.has< Scene_Folder >(parent))
        {
            const Entity made = create (object);

            if (engine::put_in_folder (registry, made, parent)) unfold_folder (parent);

            return made;
        }

        if (object >= Object::canvas) return create_ui (object, parent);

        static constexpr const char * names[] = { "Entity", "Cube", "Sphere", "Capsule", "Cylinder", "Plane", "Character", "Light", "Sun", "Camera", "Sound", "Particles", "Environment" };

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

            const auto rounded = [&] (Shape shape, float height)
            {
                Shape_Collider & collider = registry.add< Shape_Collider >(entity);
                collider.shape  = shape;
                collider.height = height;
            };

            // Resting on the floor.
            const bool on_floor = transform.parent == null_entity;

            switch (object)
            {
                case Object::cube:      draws ("cube");   if (on_floor) transform.position.y += 0.5f; registry.add< Box_Collider >(entity); break;
                case Object::sphere:    draws ("sphere");   if (on_floor) transform.position.y += 0.5f; rounded (Shape::sphere,   1.f); break;
                case Object::capsule:   draws ("capsule");  if (on_floor) transform.position.y += 1.f;  rounded (Shape::capsule,  2.f); break;
                case Object::cylinder:  draws ("cylinder"); if (on_floor) transform.position.y += 0.5f; rounded (Shape::cylinder, 1.f); break;

                case Object::character:
                {
                    // It moves by itself: a root, with what is seen apart.
                    transform.parent = null_entity;
                    if (!on_floor) transform.position = find_place_ahead ();

                    const Character & character = registry.add< Character >(entity);
                    const Entity      body      = registry.create ();

                    registry.add< Name          >(body, "Body");
                    registry.add< Mesh_Renderer >(body, resources.mesh ("capsule"), plain_material (resources));

                    Transform & place = registry.add< Transform >(body);
                    place.parent   = entity;
                    place.position = { 0.f, character.height * 0.5f, 0.f };
                    place.scale    = { character.radius * 2.f, character.height * 0.5f, character.radius * 2.f };
                    break;
                }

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
        ui::pulse    (std::uint64_t(int(entity)));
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
            ui::pulse    (std::uint64_t(int(entity)));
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
            return item.rect.contains (point) && registry.valid (item.entity) && can_touch (item.entity)
                && (registry.has< Ui_Image >(item.entity) || registry.has< Ui_Text >(item.entity) || registry.has< Ui_Bar >(item.entity) || registry.has< Ui_Button >(item.entity));
        });

        return found != items.rend () ? found->entity : null_entity;
    }

    void Editor::pick ()
    {
        const bool adds = ImGui::GetIO ().KeyCtrl || ImGui::GetIO ().KeyShift;

        if (const Entity element = find_ui_under_mouse (); element != null_entity)
        {
            if (adds) { debug_ui.toggle_selected (element); return; }

            // One of several that are selected takes all of them with it. If it does not move, it stays alone.

            if (ImGui::IsMouseDown (ImGuiMouseButton_Left) && debug_ui.is_selected (element))
            {
                std::vector< Entity > selection = debug_ui.get_selection ();
                std::erase (selection, element);
                selection.push_back (element);
                debug_ui.set_selection (selection);
            }
            else debug_ui.set_selected (element);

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

        if (adds)
        {
            // What was selected goes out, whatever its level is.
            const auto chosen = std::ranges::find_if (branch, [this] (Entity entity) { return debug_ui.is_selected (entity); });

            if (registry.valid (branch.back ())) debug_ui.toggle_selected (chosen != branch.end () ? *chosen : branch.back ());
            return;
        }

        const auto selected = std::ranges::find (branch, debug_ui.get_selected ());

        debug_ui.set_selected (selected == branch.end () || selected == branch.begin () ? branch.back () : *(selected - 1));
    }

    // ------------------------------------------------------------------------
    // Drawing

    void Editor::draw_selection ()
    {
        if (!debug_ui.is_visible ()) return;

        for (const Entity entity : debug_ui.get_selection ())
        {
            if (!registry.has< Transform >(entity) || is_ui (registry, entity) || registry.has< Editor_Hidden >(entity)) continue;

            const Oriented_Box box = box_of (registry, entity);

            glm::mat4 model = glm::translate (glm::mat4(1.f), box.center) * glm::mat4(box.axes);
            model = glm::scale (model, box.half * 2.f + 0.02f);

            renderer.submit (*box_mesh, *selection_material, model);
        }

        renderer.flush  (true);
    }

    void Editor::draw_labels ()
    {
        // Lights, cameras and empty entities cannot be seen: an icon and their name mark where they are.

        const Renderer::Frame & frame = renderer.get_frame ();
        ImDrawList            & list  = *ImGui::GetWindowDrawList ();
        const float             size  = ui::em () * 1.35f;

        // The ones with something inside, found once: asking for the children of each one takes too long in a big scene.

        std::unordered_set< Entity > parents;
        registry.view< Transform >().each ([&] (Entity , const Transform & transform) { if (registry.valid (transform.parent)) parents.insert (transform.parent); });

        // The selected ones at the end, so that no other label covers theirs.
        for (const bool selected : { false, true })
        registry.view< Transform, Name >().each ([&] (Entity entity, const Transform & transform, const Name & name)
        {
            if (debug_ui.is_selected (entity) != selected) return;

            if (registry.has< Mesh_Renderer >(entity) || is_ui (registry, entity) || parents.contains (entity) || registry.has< Editor_Hidden >(entity)) return;

            const glm::vec4 clip = frame.projection * frame.view * glm::vec4(transform.get_world_position (), 1.f);
            if (clip.w < 0.1f || std::abs (clip.x) > clip.w * 1.2f || std::abs (clip.y) > clip.w * 1.2f) return;

            const glm::vec2 point = area.to_screen (glm::vec2(clip) / clip.w);
            const Look      look  = look_of (registry, entity);
            const bool      is_on = debug_ui.is_selected (entity);
            const ImVec2    text  = ImGui::CalcTextSize (name.value.c_str ());

            // The one of the selected object goes under its place: the handles are there.
            const float  lower = is_on ? size * 1.5f : 0.f;
            const ImVec2 corner (point.x - size * 0.5f, point.y - size * 0.5f + lower);
            const ImVec2 from (corner.x - ui::px (4.f), corner.y - ui::px (3.f)), to (corner.x + size + text.x + ui::px (12.f), corner.y + size + ui::px (3.f));

            // A pill under it: the scene can have any colour. The selected one is solid, with the
            // text on the window colour of the theme and its own colour around.
            list.AddRectFilled (from, to, is_on ? ui::color (ui::theme ().window) : ui::color (scene_label_color, scene_label_opacity), size);

            if (is_on) list.AddRect (from, to, ui::color (look.tint), size, ui::px (2.f));

            const ImU32 front = is_on ? ui::color (ui::theme ().text) : IM_COL32(255, 255, 255, 235);

            // The selected one is over the window colour, the others over the dark pill.
            ui::draw_icon (list, look.icon, corner, size, is_on ? ui::color (look.tint) : ui::color (tint_over_scene (ui::theme (), look.tint)));
            list.AddText  ({ corner.x + size + ui::px (5.f), point.y + lower - text.y * 0.5f }, front, name.value.c_str ());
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
                list.AddLine         ({ center.x, center.y }, { tip.point.x, tip.point.y }, color, ui::px (2.5f));
                list.AddCircleFilled ({ tip.point.x, tip.point.y }, ball, color);

                const ImVec2 text = ImGui::CalcTextSize (names[tip.axis]);
                list.AddText ({ tip.point.x - text.x * 0.5f, tip.point.y - text.y * 0.5f }, ui::color (choose_text_color (ui::theme ().get (tints[tip.axis]))), names[tip.axis]);
            }
            else
            {
                list.AddCircleFilled ({ tip.point.x, tip.point.y }, ball * 0.8f, ui::color (tints[tip.axis], &tip == chosen ? 0.9f : 0.25f));
                list.AddCircle       ({ tip.point.x, tip.point.y }, ball * 0.8f, color, 0, ui::px (1.5f));
            }
        }

        if (chosen && pressed) look_from (chosen->side);
        if (chosen)            ImGui::SetTooltip ("Look from %s%s", chosen->positive ? "" : "-", names[chosen->axis]);
    }

}
