// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "ecs/Registry.hpp"
#include "editor/Workspace.hpp"

#include <unordered_set>
#include <utility>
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
        std::pair< Entity, Entity > moved { null_entity, null_entity };         // child and its new parent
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
    };

    /// The items of the menus that create objects, inside `parent` if there is one.
    void draw_create_menu (Editor_Services & services, Entity parent = null_entity);

}
