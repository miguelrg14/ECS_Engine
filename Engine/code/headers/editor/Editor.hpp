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
#include <unordered_set>
#include <utility>
#include <vector>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

namespace engine
{

    class Debug_UI_System;
    class Kernel;
    class Lua_Runtime;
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
        enum class Object { empty, cube, sphere, capsule, cylinder, plane, character, light, sun, camera, sound, particles, environment, canvas, panel, image, text, button, bar, list };

    private:

        struct Snapshot
        {
            std::string scene;
            std::string materials;
            std::vector< std::string > selected;        // addresses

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
        Lua_Runtime      * scripts = nullptr;

        Mode        mode = Mode::playing;
        Snapshot    before_playing;             // empty when the program started playing
        std::string edited_path;                // the scene that Stop goes back to: a script can load another
        Free_Camera camera;
        bool        stops_soon      = false;
        std::size_t folders_made    = 0;
        bool        has_edit_camera = false;    // false until the first time in edit mode
        Free_Camera edit_camera;
        bool        flying = false;             // with the right button, since it was over the scene

        std::optional< Free_Camera > camera_goal;               // the camera is on its way there

        Gizmo      gizmo;
        Ui_Handles ui_handles;                  // the same for the interface of the game
        View_Area  area;

        /// What is changed with the handles together with the active one, as it was when the drag began.
        struct Follower { Entity entity; Transform start; glm::mat4 parent; };

        std::vector< Follower > followers;
        Transform               leader_start;

        std::optional< glm::vec2 > box_start;   // the button was pressed there, and nothing was under it to drag
        std::vector< Entity >      before_box;  // what a box adds to
        bool       was_busy    = false;         // a widget or the gizmo was being used in the last frame
        bool       show_labels = true;
        bool       show_ui     = true;          // while editing

        Snapshot                current;
        Snapshot                saved;          // as it is in the files; empty while it is not known
        std::vector< Snapshot > undo_steps;
        std::vector< Snapshot > redo_steps;

        std::unordered_set< Entity >      unfolded;         // what is open in the hierarchy
        std::unordered_set< std::string > open_folders;     // by their names: a removed one that comes back opens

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

        /// Its files are read again when they change, as the shaders are.
        void set_scripts (Lua_Runtime & runtime) { scripts = &runtime; }

        /// The object under the mouse in the scene window, or null_entity.
        Entity get_under_mouse () const { return find_under_mouse ().first; }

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
        void toggle_play  ();                               // from editing to playing, or back
        void toggle_pause ();
        bool is_flying () const { return flying; }          // the mouse is turning the camera, and keys move it

        /// How many folders have been made since it started.
        std::size_t get_folders_made () const { return folders_made; }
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

        /// Everything that is not inside something else, or the whole interface if that is what is being edited.
        void select_all       ();

        /// Puts what is selected inside a new object, in the middle of it.
        void group            ();

        /// What is selected, without what is inside something that is selected too.
        std::vector< Entity > get_selected_roots () const;

        // Prefabs. All of them wait for the next frame, because they can load the scene again.

        /// Saves an entity with everything inside as a new prefab, and leaves a copy of it in its place.
        void make_prefab      (Entity entity, const std::string & path);

        /// The changes of a copy go to its prefab. It cannot be undone.
        void apply_to_prefab  (Entity instance);
        void revert_to_prefab (Entity instance);
        void unpack           (Entity instance);

        // Folders of the hierarchy. A folder is never selected: what is chosen is what it has inside.

        /// A new folder inside another one or, without one, where what goes into it was. `with_selection`
        /// puts what is selected in it.
        Entity create_folder       (Entity inside = null_entity, bool with_selection = true);

        void   put_in_folder       (const std::vector< Entity > & entities, Entity folder);
        void   remove_folder       (Entity folder, bool with_content);
        void   duplicate_folder    (Entity folder);

        /// Selects its objects and the ones of the folders inside, added to the selection with `adds`.
        void   select_folder       (Entity folder, bool adds = false);

        void   show_all_folders    ();

        /// Opens it in the hierarchy, and the folders above.
        void   unfold_folder       (Entity folder);

        std::unordered_set< Entity > & get_unfolded () { return unfolded; }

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

        // Assets. They also wait for the next frame, and `then` is called if it could be done.

        /// Moves or renames a file or a folder of the assets. The scene that is open, and the steps to
        /// undo, receive the new path.
        void move_asset      (const std::string & from, const std::string & to, std::function< void () > then = {});

        /// Several at once: one step, one load of the scene. `then` receives the ones that could be moved.
        using Moves = std::vector< std::pair< std::string, std::string > >;
        void move_assets     (Moves moves, std::function< void (const Moves & done) > then = {});

        /// Writes a new scene in the assets, without opening it. False if it is there or cannot be written.
        bool create_scene_file (const std::string & path);
        void rename_material (const std::string & from, const std::string & to, std::function< void () > then = {});

        /// Out of the library. What used them, in the scene, in the files and in the steps to undo, has
        /// `replacement` now. It cannot be undone.
        void remove_materials (std::vector< std::string > names, const std::string & replacement, std::function< void () > then = {});

        Gizmo & get_gizmo        ()       { return gizmo; }
        float & get_camera_speed ()       { return camera.speed; }
        bool  & get_show_labels  ()       { return show_labels; }
        bool  & get_show_ui      ()       { return show_ui; }

        std::size_t get_undo_count () const { return undo_steps.size (); }

    private:

        /// Before something that can take folders away.
        void remember_open_folders ();

        /// Neither hidden nor locked by its folder: the mouse in the scene can take it.
        bool can_touch        (Entity entity) const;

        void move_camera      (float delta_time);
        void take_game_camera ();
        void pick             ();
        void draw_labels      ();
        void move_together    (Entity leader, const std::vector< Entity > & roots, const std::function< void () > & change);
        void update_box       (bool can_start);
        void select_in_box    (const glm::vec2 & from, const glm::vec2 & to);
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

        /// Changes the text of the scene that is open and of every step, and loads it again. The library of
        /// materials of each one receives `change_library`, or the same change.
        using Text_Change = std::function< std::string (const std::string &) >;
        void change_texts (const Text_Change & change, const Text_Change & change_library = {});

        Snapshot take_snapshot () const;
        void     restore       (const Snapshot & snapshot);
    };

}
