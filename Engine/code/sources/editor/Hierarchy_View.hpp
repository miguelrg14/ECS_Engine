// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "ecs/Registry.hpp"
#include "editor/Editor.hpp"
#include "editor/Icons.hpp"
#include "editor/Scene_Folders.hpp"
#include "editor/Theme.hpp"
#include "editor/Workspace.hpp"

#include <array>
#include <span>
#include <string>
#include <vector>

namespace engine
{

    /// Every entity as a tree that follows Transform::parent, with the folders first.
    ///
    /// Only the rows that are seen are drawn, so it works with tens of thousands of entities.
    class Hierarchy_View
    {
        struct Row
        {
            Entity entity;
            int    depth;
            bool   has_children;
            bool   is_folder = false;
            int    count     = 0;               // of a folder: its objects, and the ones of the folders inside
            bool   hidden    = false;           // of a folder: because of one above
            bool   locked    = false;
        };

        Editor_Services & services;

        std::vector< Row >           rows;
        char                         filter[64] {};

        std::array< bool, std::size_t(Object_Kind::count) > filters {};     // only these kinds; none: everything

        Entity                      chosen_folder = null_entity;                // highlighted, until something else is selected
        unsigned                    chosen_at     = 0;                          // the count of selections when it was chosen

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

        /// One for each Object_Kind.
        std::array< bool, std::size_t(Object_Kind::count) > & get_filters () { return filters; }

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

        void draw_filters        ();
        void draw_folder_row     (const Row & row, float height);
        void draw_folder_context (Entity folder);
        void draw_move_menu      (Entity entity);
        void draw_name_field     (Entity entity, float left, float top, float right, float height);
        void choose_folder       (Entity folder);
        void start_new_folder    (Entity folder);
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
