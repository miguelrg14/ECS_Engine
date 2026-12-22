// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "Gizmo.hpp"
#include "ecs/Registry.hpp"

#include <functional>
#include <memory>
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
    class Tools_Panel;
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
        Debug_UI_System  & debug_ui;
        Tools_Panel      * panel = nullptr;

        Mode        mode = Mode::playing;
        Snapshot    before_playing;             // empty when the program started playing
        Free_Camera camera;
        bool        has_edit_camera = false;    // false until the first time in edit mode
        Free_Camera edit_camera;

        Gizmo gizmo;
        bool  was_busy   = false;               // a widget or the gizmo was being used in the last frame
        bool  over_gizmo = false;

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
            Renderer & renderer, Render_System & render_system, Debug_UI_System & debug_ui
        );

        /// Called by Debug_UI_System once ImGui is ready.
        void initialize ();

        /// Called by Debug_UI_System every frame, after its own windows.
        void update (float delta_time);

    public:

        Mode get_mode   () const { return mode; }
        bool is_playing () const { return mode == Mode::playing; }

        void play  ();
        void pause ();
        void stop  ();
        void undo  ();
        void redo  ();
        void save  ();

        /// Loads another scene in the next frame. What is not saved is lost.
        void open  (const std::string & path);

        bool has_unsaved_changes () const;

        /// Puts an asset of the assets folder in the scene, at a point: a prefab, or a model with a
        /// material. Returns null_entity, and says why in the log, if it cannot.
        Entity place (const Asset & asset, const glm::vec3 & point);

        /// The same in front of the camera.
        Entity place (const Asset & asset);

        void   place_and_select (const Asset & asset);

        /// Widgets for a material, inside an ImGui window.
        void   edit_material    (Material & material);

        /// The panel that the toolbar opens and closes.
        void   set_panel (Tools_Panel & given_panel) { panel = &given_panel; }

        std::size_t get_undo_count () const { return undo_steps.size (); }

    private:

        void handle_shortcuts ();
        void move_camera      (float delta_time);
        void take_game_camera ();
        void pick             ();
        void accept_drop      ();
        void draw_toolbar     ();
        void draw_labels      ();
        void draw_selection   ();
        void record_changes   ();
        void duplicate        ();
        void focus            ();

        /// What is under the mouse, and where. Without an entity, the point is on the ground.
        std::pair< Entity, glm::vec3 > find_under_mouse () const;

        Snapshot take_snapshot () const;
        void     restore       (const Snapshot & snapshot);
    };

}
