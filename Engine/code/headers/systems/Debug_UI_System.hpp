// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "core/Input_Map.hpp"
#include "System.hpp"
#include "editor/View_Area.hpp"
#include "ui/Ui_Layout.hpp"

#include <functional>
#include <optional>
#include <memory>
#include <string>
#include <utility>
#include <unordered_set>
#include <vector>

namespace engine
{

    class Editor;
    class Input_System;
    class Mesh;
    class Renderer;
    class Render_System;
    class Window;
    class Workspace;

    struct Material;

    /// Draws with Dear ImGui over the game, or around it.
    ///
    /// - With the tools visible, the scene is inside a window of the editor (Workspace).
    /// - With the tools hidden (F1), the game takes the whole window.
    ///
    /// The game can add overlays of its own (a HUD) with add_overlay, always over the scene,
    /// and editors for its components with add_inspector.
    class Debug_UI_System final : public System
    {
    public:

        struct Inspector
        {
            std::string                                  label;
            std::function< bool (Registry &, Entity) >   has;
            std::function< void (Registry &, Entity) >   draw;
        };

    private:

        Window        & window;
        Input_System  & input_system;
        Renderer      & renderer;
        Render_System & render_system;

        Editor    * editor    = nullptr;
        Workspace * workspace = nullptr;

        bool      initialized    = false;
        bool      visible        = true;
        bool      show_colliders = false;
        bool      skip_text      = false;               // while the key of the console is down
        std::vector< std::string >   dropped;           // files that are being dropped from Windows
        std::vector< Entity >        selection;         // the last one is the active one
        std::unordered_set< Entity > is_in_selection;
        unsigned  selections     = 0;
        View_Area area;
        bool      locked         = false;

        std::optional< Binding > last_pressed;

        std::vector< Inspector >                inspectors;
        std::vector< std::function< void () > > overlays;

        std::shared_ptr< Mesh     > box_mesh;
        std::shared_ptr< Mesh     > half_ball_mesh;         // the wires of the round shapes
        std::shared_ptr< Mesh     > tube_mesh;
        std::shared_ptr< Material > static_box_material;
        std::shared_ptr< Material > dynamic_box_material;
        std::shared_ptr< Material > trigger_box_material;
        std::shared_ptr< Material > rigid_box_material;
        std::shared_ptr< Material > joint_material;

    public:

        Debug_UI_System
        (
            Registry & registry, Window & window, Input_System & input_system,
            Renderer & renderer, Render_System & render_system
        );

       ~Debug_UI_System () override;

        void initialize ()                 override;
        void execute    (float delta_time) override;

    public:

        /// Drawn every frame, also when the tools are hidden. It is called inside an ImGui window that
        /// covers the scene exactly: place things from its corner (SetCursorPos) and measure with
        /// GetWindowSize. It does not take the mouse.
        void add_overlay (std::function< void () > overlay) { overlays.push_back (std::move(overlay)); }

        /// Adds an editor for a component type to the inspector.
        template< typename T, typename Function >
        void add_inspector (std::string label, Function && draw)
        {
            inspectors.push_back
            ({
                std::move(label),
                [] (Registry & world, Entity entity) { return world.has< T >(entity); },
                [draw = std::forward< Function >(draw)] (Registry & world, Entity entity) { draw (world.get< T >(entity)); }
            });
        }

        void set_editor (Editor & given_editor, Workspace & given_workspace)
        {
            editor    = &given_editor;
            workspace = &given_workspace;
        }

        bool   is_visible   () const { return visible; }
        void   set_visible  (bool value) { visible = value && !locked; }

        /// For a finished game: the player cannot open the editor or the console.
        void   lock         ()       { locked = true; visible = false; }
        bool   is_locked    () const { return locked; }

        /// The active one: the last that was selected, whose values are in the inspector.
        Entity get_selected () const { return selection.empty () ? null_entity : selection.back (); }

        /// Selects only this one, or nothing with null_entity.
        void   set_selected (Entity entity) { set_selection (entity == null_entity ? std::vector< Entity >{} : std::vector< Entity >{ entity }); }

        /// All of them. Some may have been destroyed since they were selected.
        const std::vector< Entity > & get_selection () const { return selection; }

        bool   is_selected   (Entity entity) const { return is_in_selection.contains (entity); }

        /// Without the ones that are repeated or do not exist.
        void   set_selection (const std::vector< Entity > & entities);

        /// Adds it, as the active one, or takes it away.
        void   toggle_selected (Entity entity);

        /// Changes every time something is selected, also when it is what was selected before.
        unsigned get_selection_count () const { return selections; }

        /// The key or button of the keyboard or the mouse that went down in this frame, whoever it was for.
        const std::optional< Binding > & get_last_pressed () const { return last_pressed; }

        bool & get_show_colliders () { return show_colliders; }

        const std::vector< Inspector > & get_inspectors () const { return inspectors; }

        /// Where the scene is, from the corner of the main window.
        Ui_Rect get_area_in_window () const;

        // Called by the window of the scene.

        void set_area      (const View_Area & new_area) { area = new_area; }
        void draw_overlays (const View_Area & where);

    private:

        void draw_game      ();
        void draw_colliders ();
        void draw_solid  (Entity entity, const Material & material);
        void draw_joints ();
    };

}
