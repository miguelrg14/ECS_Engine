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
#include <optional>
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
    class Material_View;
    class First_Steps_View;
    class Script_Help_View;
    enum class First_Step;
    class Notices;
    class Paints;
    class Palette_View;
    class Physics_System;
    class Preferences_View;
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
    class Theme_Library;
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
    /// The places of the windows are kept in editor.ini, in the working folder; the theme, the size
    /// and the rest of what the user chooses, in the preferences, the same in every project.
    class Workspace
    {
    public:

        /// A project that was opened before.
        struct Recent_Project
        {
            std::string folder;                                 // absolute, UTF-8
            std::string name, where;                            // of the folder
            bool        exists  = false;
            bool        is_here = false;                        // the one that is open
        };

        enum class Panel { scene, hierarchy, inspector, world, assets, console, profiler, stats, project, material, count };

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
        std::unique_ptr< Paints         > paints;               // the pictures of the gradient of the theme
        std::unique_ptr< Scene_View     > scene_view;
        std::unique_ptr< Hierarchy_View > hierarchy_view;
        std::unique_ptr< Inspector_View > inspector_view;
        std::unique_ptr< World_View     > world_view;
        std::unique_ptr< Stats_View     > stats_view;
        std::unique_ptr< Asset_Browser  > asset_browser;
        std::unique_ptr< Material_View  > material_view;
        std::unique_ptr< Console_View   > console_view;
        std::unique_ptr< Profiler_View  > profiler_view;
        std::unique_ptr< Project_View   > project_view;
        std::unique_ptr< Palette_View   > palette;
        std::unique_ptr< Preferences_View > preferences_view;   // null in an exported game
        std::unique_ptr< Notices >        notices;              // null in an exported game

        std::unique_ptr< First_Steps_View > first_steps_view;
        std::unique_ptr< Script_Help_View > script_help_view;
        bool seen_editing = false;                              // the editor starts playing, without anyone asking

        std::array< bool, std::size_t(Panel::count) > open;

        std::unique_ptr< User_Files >    files;                 // null in an exported game
        std::unique_ptr< Theme_Library > themes;                // with them

        std::optional< Theme > preview;                         // a theme that is being made

        std::vector< std::string > own_layouts;                 // the files of "layouts", without their extension
        std::string                next_layout_text;            // of one of them, to load before the next frame
        std::string                layout_to_save;              // with this name, before the next frame

        Preferences preferences;
        float       save_timer          = 0.f;                  // until what changed is written
        bool        preferences_changed = false;
        bool        keys_changed        = false;
        bool        records_recent      = true;
        bool        shows_first_steps   = false;                // asked before its window exists
        std::vector< Recent_Project > recent_read;

        bool        reads_old_look = false;                     // theme and size of an editor.ini, without preferences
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
        bool wrote_script_support = false;

        std::function< void () > waiting;                       // for an answer about the changes that are not saved
        std::string              waiting_for;
        std::function< void () > after_saving;
        bool                     asks_name = false;
        bool                     asks_project = false;             // for the name of a new one
        std::string              problem;                          // that a dialog shows
        char                     new_name[96] {};

        std::string   last_message;                             // of the log, in the status bar
        int           last_level  = 0;
        std::uint64_t log_version  = 0;
        bool          console_seen = false;                 // its messages are on the screen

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

        /// Layouts of the user: the places of the windows with a name. They are saved and loaded before the next frame.
        void save_layout   (const std::string & name);
        void load_layout   (const std::string & name);
        void remove_layout (const std::string & name);
        const std::vector< std::string > & get_own_layouts () const { return own_layouts; }
        void set_theme  (const std::string & name);
        void set_scale  (float value);

        /// The whole editor with these colours until another call without them.
        void preview_theme (std::optional< Theme > theme);

        Preferences & get_preferences () { return preferences; }

        /// The disk is looked at only with `again`, or when the list is another one.
        const std::vector< Recent_Project > & read_recent (bool again);

        /// Something of the first steps has been done.
        void complete_step (First_Step step);

        /// The window of the preferences, at the page of the theme that is wanted.
        void open_preferences (int page = 0);

        /// After the themes of the user change.
        void themes_changed ();

        /// A small message in a corner. `on_click` is what pressing it does; without it, the console opens.
        void notify (Icon icon, Tint tint, std::string text, std::function< void () > on_click = {});

        /// After changing them: the style is made again, and they are written a second later.
        void change_preferences ();

        /// Before initialize. A measurement does not count as a project that was opened.
        void set_records_recent (bool value) { records_recent = value; }

        /// Opens a scene or closes the program, after asking if there are changes to save.
        void open_scene (const std::string & path);
        void new_scene  ();
        void quit       ();

        /// Another project is another process: this one ends when it has started.
        void open_project  ();
        void open_project  (const std::string & folder);
        void new_project   ();

        /// Files dragged from Windows and dropped on a point of the desktop.
        void drop_files    (std::vector< std::string > files, const glm::vec2 & point);

        /// Asks for a folder and writes the finished game in it.
        void build_game    ();

        /// Shows an asset in the inspector.
        void show_asset (const Asset & asset);

        /// What a double click on it does; if it does nothing, it is shown.
        void use_asset  (const Asset & asset);

        /// The window of the material, with that one.
        /// Opens a file of code (its full path) with the code editor of the user, at a line (0: none).
        void edit_code (const std::string & file, int line = 0);

        void show_material (const std::string & name);

        /// Asks what takes their place, and deletes them.
        void ask_material_removal (std::vector< std::string > names);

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
        void draw_recent_menu ();
        void watch_first_steps ();
        void read_log        (bool tools_visible);
        void notify_saved    ();
        void play_full       ();
        void draw_dialogs    ();
        void draw_project_dialogs ();
        void draw_keys       ();
        void draw_about      ();
        void write_script_support_once ();
        void add_actions     ();
        void load_user_files ();
        void flush_preferences ();
        void refresh_own_actions ();
        void apply_style     ();
        void apply_layout_files ();
        void list_layouts    ();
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
