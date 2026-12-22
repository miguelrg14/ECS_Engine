// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "System.hpp"

#include <array>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace engine
{

    class Collision_System;
    class Editor;
    class Input;
    class Input_System;
    class Kernel;
    class Mesh;
    class Physics_System;
    class Renderer;
    class Render_System;
    class Resource_Manager;
    class Tools_Panel;
    class Type_Registry;
    class Window;

    struct Material;

    /// Dear ImGui tools drawn over the game, toggled with F1:
    ///
    /// - Stats:     FPS and frame-time graph, time spent in each task, entity,
    ///              draw call, rigid body, collider and broad-phase counts.
    /// - Scene:     every entity as a tree that follows Transform::parent, with a filter.
    /// - Inspector: the selected entity's components, editable live. The ones registered in
    ///              Type_Registry can also be added and removed.
    /// - Render:    sky, fog, bloom, shadows, occlusion, wireframe, vsync and collider boxes.
    ///
    /// The game can add its own always-visible overlays (a HUD) with add_overlay
    /// and editors for its own components with add_inspector.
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

        Kernel           & kernel;
        Window           & window;
        const Input      & input;
        Input_System     & input_system;
        Renderer         & renderer;
        Render_System    & render_system;
        Physics_System   & physics_system;
        Collision_System & collision_system;

        const Type_Registry * types     = nullptr;          // null: only the engine's inspectors
        Resource_Manager    * resources = nullptr;
        Editor              * editor    = nullptr;
        Tools_Panel         * panel     = nullptr;

        bool        initialized    = false;
        bool        visible        = true;
        bool        show_colliders = false;
        bool        skip_text      = false;             // while the key of the panel is down
        Entity      selected       = null_entity;
        std::string filter;
        std::pair< Entity, Entity > dropped { null_entity, null_entity };       // child and its new parent

        std::array< float, 120 > frame_times {};
        std::size_t              frame_index = 0;

        std::vector< Inspector >               inspectors;
        std::vector< std::function< void () > > overlays;

        std::shared_ptr< Mesh     > box_mesh;
        std::shared_ptr< Material > static_box_material;
        std::shared_ptr< Material > dynamic_box_material;
        std::shared_ptr< Material > trigger_box_material;
        std::shared_ptr< Material > rigid_box_material;

    public:

        Debug_UI_System
        (
            Registry & registry, Kernel & kernel, Window & window, const Input & input, Input_System & input_system,
            Renderer & renderer, Render_System & render_system,
            Physics_System & physics_system, Collision_System & collision_system
        );

       ~Debug_UI_System () override;

        void initialize ()                 override;
        void execute    (float delta_time) override;

    public:

        /// Drawn every frame, also when the debug tools are hidden. Use ImGui calls inside.
        void add_overlay (std::function< void () > overlay) { overlays.push_back (std::move(overlay)); }

        /// Adds an editor for a component type to the inspector.
        template< typename T, typename Function >
        void add_inspector (std::string label, Function && editor)
        {
            inspectors.push_back
            ({
                std::move(label),
                [] (Registry & world, Entity entity) { return world.has< T >(entity); },
                [editor = std::forward< Function >(editor)] (Registry & world, Entity entity) { editor (world.get< T >(entity)); }
            });
        }

        /// Lets the inspector edit any registered type, add components and scripts, and draws the editor.
        void set_editor (const Type_Registry & given_types, Resource_Manager & given_resources, Editor & given_editor)
        {
            types     = &given_types;
            resources = &given_resources;
            editor    = &given_editor;
        }

        /// Console, profiler and assets. It is drawn also when the rest is hidden.
        void set_panel (Tools_Panel & given_panel) { panel = &given_panel; }

        bool   is_visible   () const { return visible; }
        void   set_visible  (bool value) { visible = value; }
        Entity get_selected () const { return selected; }
        void   set_selected (Entity entity) { selected = entity; }

    private:

        void add_engine_inspectors ();

        void draw_stats     ();
        void draw_scene     ();
        void draw_entity    (Entity entity, const std::unordered_map< Entity, std::vector< Entity > > & children);
        void draw_inspector ();
        void draw_scripts   ();
        void draw_add_menu  ();
        void draw_render    ();
        void draw_colliders ();

        std::string label_of (Entity entity) const;
    };

}
