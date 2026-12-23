// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "Gizmo.hpp"
#include "Ui_Handles.hpp"
#include "View_Area.hpp"
#include "ecs/Registry.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

namespace engine
{

    class Debug_UI_System;
    class Kernel;
    class Mesh;
    class Render_System;
    class Renderer;
    class Resource_Manager;
    class Scene;
    class Ui_System;
    class Window;

    struct Asset;
    struct Material;

    /// Turns the debug tools into a level editor.
    ///
    /// - Play, pause, step and stop. Stopping brings back the scene as it was before playing.
    /// - While stopped: free camera, click to select, gizmos, undo and redo, save.
    /// - Shaders and textures are reloaded when their file changes.
    ///
    /// Undo keeps whole copies of the scene as text. It is simple and cannot miss a kind of
    /// change; a level of this size takes some tens of kilobytes per step.
    class Editor
    {
    public:

        enum class Mode { playing, paused, editing };

        /// What the menus can create.
        enum class Object { empty, cube, sphere, plane, light, sun, camera, sound, particles, environment, canvas, panel, image, text, button, bar, list };

    private:

        struct Snapshot
        {
            std::string scene;
            std::string materials;
            int         selected = -1;          // place of the entity in the file

            bool operator == (const Snapshot & other) const { return scene == other.scene && materials == other.materials; }
        };

        struct Free_Camera
        {
            glm::vec3 position { 0.f, 5.f, 12.f };
            float     yaw      = 0.f;           // degrees
            float     pitch    = -20.f;
            float     speed    = 8.f;
        };

        Registry         & registry;
        Kernel           & kernel;
        Window           & window;
        Scene            & scene;
        Resource_Manager & resources;
        Renderer         & renderer;
        Render_System    & render_system;
        Ui_System        & ui_system;
        Debug_UI_System  & debug_ui;

        Mode        mode = Mode::playing;
        Snapshot    before_playing;             // empty when the program started playing
        Free_Camera camera;
        bool        stops_soon      = false;
        bool        has_edit_camera = false;    // false until the first time in edit mode
        Free_Camera edit_camera;
        bool        flying = false;             // with the right button, since it was over the scene

        std::optional< Free_Camera > camera_goal;               // the camera is on its way there

        Gizmo      gizmo;
        Ui_Handles ui_handles;                  // the same for the interface of the game
        View_Area  area;
        bool       was_busy    = false;         // a widget or the gizmo was being used in the last frame
        bool       show_labels = true;
        bool       show_ui     = true;          // while editing

        Snapshot                current;
        Snapshot                saved;          // as it is in the files; empty while it is not known
        std::vector< Snapshot > undo_steps;
        std::vector< Snapshot > redo_steps;

        std::function< void () > next_frame;    // loading destroys every entity: not in the middle of drawing them
        float                    reload_timer = 0.f;

        std::shared_ptr< Mesh     > box_mesh;
        std::shared_ptr< Material > selection_material;

    public:

        Editor
        (
            Registry & registry, Kernel & kernel, Window & window, Scene & scene, Resource_Manager & resources,
            Renderer & renderer, Render_System & render_system, Ui_System & ui_system, Debug_UI_System & debug_ui
        );

        /// Called by Debug_UI_System once ImGui is ready.
        void initialize ();

        /// Starts with the scene stopped, ready to edit, instead of playing.
        void start_stopped () { stops_soon = true; }

        // Called every frame, in this order.

        /// Before the windows: what was left for this frame, files that changed, shortcuts.
        void begin_frame  (float delta_time);

        /// Inside the window of the scene: camera, handles, names, selection with the mouse.
        void draw_in_view (const View_Area & area, float delta_time);

        /// After the windows: keeps a step to undo if something changed.
        void end_frame    ();

    public:

        Mode get_mode   () const { return mode; }
        bool is_playing () const { return mode == Mode::playing; }

        void play  ();
        void pause ();
        void stop  ();
        void undo  ();
        void redo  ();
        void save  ();
        void save_as (const std::string & path);

        /// Loads another scene in the next frame. What is not saved is lost.
        void open  (const std::string & path);

        /// An empty scene with sky, sun, camera and floor. It has no file until it is saved with a name.
        void create_scene ();

        bool has_unsaved_changes () const;
        bool can_undo () const { return mode == Mode::editing && !undo_steps.empty (); }
        bool can_redo () const { return mode == Mode::editing && !redo_steps.empty (); }

        /// Remembers a step to undo when this frame ends, for changes made without a widget.
        void mark_changed () { was_busy = true; }

        /// Creates an object in front of the camera, or inside `parent`, and selects it.
        Entity create (Object object, Entity parent = null_entity);

        void duplicate        ();
        void remove_selected  ();

        /// Takes the camera to what is selected.
        void focus            ();

        /// Looks from that side (a unit vector) at what is in the middle of the view.
        void look_from        (const glm::vec3 & side);

        /// What was dragged to the scene, under the mouse.
        void drop             (const Asset & asset);

        /// Puts an asset of the assets folder in the scene, at a point: a prefab, or a model with a
        /// material. Returns null_entity, and says why in the log, if it cannot.
        Entity place (const Asset & asset, const glm::vec3 & point);

        /// The same in front of the camera.
        Entity place (const Asset & asset);

        void   place_and_select (const Asset & asset);

        Gizmo & get_gizmo        ()       { return gizmo; }
        float & get_camera_speed ()       { return camera.speed; }
        bool  & get_show_labels  ()       { return show_labels; }
        bool  & get_show_ui      ()       { return show_ui; }

        std::size_t get_undo_count () const { return undo_steps.size (); }

    private:

        void handle_shortcuts ();
        void move_camera      (float delta_time);
        void take_game_camera ();
        void pick             ();
        void draw_labels      ();
        void draw_selection   ();
        void record_changes   ();
        void draw_compass     ();
        void go_to            (const Free_Camera & goal);

        Entity create_ui      (Object object, Entity parent);

        /// The element of the interface under the mouse, or null_entity.
        Entity find_ui_under_mouse () const;

        /// The point where something new is put.
        glm::vec3 find_place_ahead () const;

        /// What is under the mouse, and where. Without an entity, the point is on the ground.
        std::pair< Entity, glm::vec3 > find_under_mouse () const;

        Snapshot take_snapshot () const;
        void     restore       (const Snapshot & snapshot);
    };

}
