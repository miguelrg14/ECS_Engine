// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "ecs/Registry.hpp"
#include "editor/Editor.hpp"
#include "editor/Icons.hpp"
#include "editor/Theme.hpp"
#include "editor/Workspace.hpp"

#include <span>
#include <string>
#include <unordered_set>
#include <vector>

namespace engine
{

    /// Every entity as a tree that follows Transform::parent.
    ///
    /// Only the rows that are seen are drawn, so it works with tens of thousands of entities.
    class Hierarchy_View
    {
        struct Row
        {
            Entity entity;
            int    depth;
            bool   has_children;
        };

        Editor_Services & services;

        std::vector< Row >           rows;
        std::unordered_set< Entity > unfolded;
        char                         filter[64] {};

        Entity                      renamed       = null_entity;
        bool                        rename_starts = false;
        char                        new_name[128] {};
        std::vector< Entity >       moved;                                      // the ones that were dropped somewhere
        Entity                      moved_to      = null_entity;
        Entity                      range_start   = null_entity;                // the last one that was clicked without Shift
        Entity                      revealed      = null_entity;                // the last one that was selected from outside
        bool                        scrolls       = false;
        float                       spacing       = 0.f;                        // of the menus: the rows have none

    public:

        explicit Hierarchy_View (Editor_Services & given_services) : services (given_services) {}

        void draw (bool & open);

    private:

        void gather_rows  ();
        void reveal       (Entity entity);
        void draw_row     (const Row & row, float height);
        void draw_context (Entity entity);
        void move_with_keys ();
        void accept_drop  (Entity parent);
        void start_rename (Entity entity);
        void click        (Entity entity);
        void draw_prefab_menu (Entity entity);
    };

    /// "prefabs/red_car.json" for "Red car", or with a number after it if there is one.
    std::string find_free_prefab_path (const std::string & assets_folder, const std::string & name, const std::string & folder = "prefabs");

    /// Something that can be created: what the menus and the actions list.
    struct Create_Item
    {
        Editor::Object object;
        const char   * id;                                  // "cube"
        const char   * name;
        Icon           icon;
        Tint           tint;
    };

    /// In the order of the menu. The ones from the canvas on are of the interface.
    std::span< const Create_Item > get_create_items ();

    /// The items of the menus that create objects, inside `parent` if there is one.
    void draw_create_menu (Editor_Services & services, Entity parent = null_entity);

}
