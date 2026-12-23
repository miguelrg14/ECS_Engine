// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "editor/Asset_List.hpp"
#include "editor/Icons.hpp"
#include "editor/Preferences.hpp"
#include "editor/Theme.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <glm/vec2.hpp>

namespace engine
{

    struct Action;
    class Actions;
    class Asset_Browser;
    class Audio;
    class Collision_System;
    class Console;
    class Console_View;
    class Debug_UI_System;
    class Editor;
    class Hierarchy_View;
    class Input;
    class Inspector_View;
    class Kernel;
    class Log_History;
    class Palette_View;
    class Physics_System;
    class Profiler_View;
    struct Project;
    class Project_View;
    class Registry;
    class Render_System;
    class Renderer;
    class Resource_Manager;
    class Scene;
    class Scene_View;
    class Stats_View;
    class Thumbnails;
    class Type_Registry;
    class Ui_System;
    class User_Files;
    class Window;
    class World_View;
    struct Key_Moment;

    /// What the windows of the editor work with.
    struct Editor_Services
    {
        Registry            & registry;
        Kernel              & kernel;
        Window              & window;
        Scene               & scene;
        const Type_Registry & types;
        Resource_Manager    & resources;
        Audio               & audio;
        Renderer            & renderer;
        Render_System       & render_system;
        Physics_System      & physics_system;
        Collision_System    & collision_system;
        Ui_System           & ui_system;
        Debug_UI_System     & debug_ui;
        Editor              & editor;
        Console             & console;
        Log_History         & log;
        Project             & project;
        const Input         & input;
        Actions             & actions;
    };

    /// The main window of the editor: menus, toolbar, status bar, and the windows that are docked
    /// between them. Each one can be moved, put with others as a tab, resized, closed, or taken out
    /// of the main window to another screen.
    ///
    /// The places, the theme and the size of the text are kept in editor.ini, in the working folder.
    class Workspace
    {
    public:

        enum class Panel { scene, hierarchy, inspector, world, assets, console, profiler, stats, project, count };

        /// Ready-made places for the windows.
        enum class Layout
        {
            classic,                            // the scene in the middle, everything around it
            director,                           // a wide scene, the rest in one column
            artist,                             // the assets in a tall column
            engineer,                           // profiler and console at hand
            stage,                              // only the scene
            count
        };

    private:

        Editor_Services services;

        std::unique_ptr< Thumbnails     > thumbnails;           // created the first time they are needed
        std::unique_ptr< Scene_View     > scene_view;
        std::unique_ptr< Hierarchy_View > hierarchy_view;
        std::unique_ptr< Inspector_View > inspector_view;
        std::unique_ptr< World_View     > world_view;
        std::unique_ptr< Stats_View     > stats_view;
        std::unique_ptr< Asset_Browser  > asset_browser;
        std::unique_ptr< Console_View   > console_view;
        std::unique_ptr< Profiler_View  > profiler_view;
        std::unique_ptr< Project_View   > project_view;
        std::unique_ptr< Palette_View   > palette;

        std::array< bool, std::size_t(Panel::count) > open;

        std::unique_ptr< User_Files > files;                    // null in an exported game
        Preferences preferences;
        float       save_timer          = 0.f;                  // until what changed is written
        bool        preferences_changed = false;
        bool        keys_changed        = false;
        bool        records_recent      = true;

        std::size_t theme_index   = 0;
        float       scale         = 1.f;
        float       screen_scale  = 1.f;               // the one the docked windows are sized for
        bool        style_changed = true;

        int  next_layout    = -1;                               // to apply in this frame
        bool layout_checked = false;
        int  panel_to_focus = -1;

        bool quick_console = false;                             // over the game, with the tools hidden
        bool just_opened   = false;
        bool console_focused = false;
        bool was_playing   = false;
        bool shows_keys    = false;
        bool shows_about   = false;

        std::function< void () > waiting;                       // for an answer about the changes that are not saved
        std::string              waiting_for;
        std::function< void () > after_saving;
        bool                     asks_name = false;
        bool                     asks_project = false;             // for the name of a new one
        std::string              problem;                          // that a dialog shows
        std::string              written_game;                     // folder of the last game that was built
        char                     new_name[96] {};

        std::string   last_message;                             // of the log, in the status bar
        int           last_level  = 0;
        std::uint64_t log_version = 0;

    public:

        explicit Workspace (const Editor_Services & services);
                ~Workspace ();

        Workspace (const Workspace & ) = delete;
        Workspace & operator = (const Workspace & ) = delete;

        // Called by Debug_UI_System.

        /// Once, after creating the context of ImGui.
        void initialize   ();

        /// Runs the commands that were written in the last frame, when nothing is being drawn.
        void run_commands ();

        /// Before the frame of ImGui: a change of theme cannot happen in the middle of it.
        void begin_frame  ();

        /// Inside the frame of ImGui, before anything is drawn: what was chosen in the last frame and the keys.
        void run_actions  (float delta_time);

        /// Every window, inside the frame of ImGui.
        void draw         (float delta_time);

        /// The whole window with the last image of the scene, when the tools have just been hidden.
        void draw_last_image    ();

        /// The console over the game, if it is open.
        void draw_quick_console ();

        /// When everything is on the screen: the image of the scene takes the size of its window.
        void end_frame    ();

        /// The next frame is drawn inside the editor, which is about to be shown.
        void prepare_scene ();

    public:

        /// Opens or closes the console: its window in the editor, or one over the game.
        void toggle_console ();

        bool is_open  (Panel panel) const { return open[std::size_t(panel)]; }
        void set_open (Panel panel, bool value);
        void focus    (Panel panel);

        void set_layout (Layout layout) { next_layout = int(layout); }
        void set_theme  (std::size_t index);
        void set_scale  (float value);

        Preferences & get_preferences () { return preferences; }

        /// After changing them: they are written a second later.
        void change_preferences ();

        /// Before initialize. A measurement does not count as a project that was opened.
        void set_records_recent (bool value) { records_recent = value; }

        /// Opens a scene or closes the program, after asking if there are changes to save.
        void open_scene (const std::string & path);
        void new_scene  ();
        void quit       ();

        /// Another project is another process: this one ends when it has started.
        void open_project  ();
        void new_project   ();

        /// Files dragged from Windows and dropped on a point of the desktop.
        void drop_files    (std::vector< std::string > files, const glm::vec2 & point);

        /// Asks for a folder and writes the finished game in it.
        void build_game    ();

        /// Shows an asset in the inspector.
        void show_asset (const Asset & asset);

        /// What a double click on it does; if it does nothing, it is shown.
        void use_asset  (const Asset & asset);

        static const char * to_text (Panel panel);
        static const char * to_text (Layout layout);
        static Icon         icon_of (Panel panel);
        static Tint         tint_of (Panel panel);

    private:

        void draw_menus      ();
        void draw_toolbar    ();
        void draw_status_bar ();
        void draw_layout_menu ();
        void draw_theme_menu ();
        void play_full       ();
        void draw_dialogs    ();
        void draw_project_dialogs ();
        void draw_keys       ();
        void draw_about      ();
        void add_actions     ();
        void load_user_files ();
        void flush_preferences ();
        void toggle_panel    (Panel panel);

        /// An item of a menu with everything from the action. `system_keys` is shown if it has none.
        void item (const char * id, const char * label = nullptr, const char * system_keys = nullptr);

        Key_Moment read_moment () const;
        void build_layout    (unsigned dock, Layout layout);

        /// Now, or after the user has decided what to do with the changes.
        void protect_changes (const std::string & action, std::function< void () > then);
        void save            (std::function< void () > then = {});
        void change_project  (const std::string & folder);

        void add_settings    ();
    };

}
