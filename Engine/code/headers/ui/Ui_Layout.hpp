// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "ecs/Registry.hpp"

#include <vector>

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>

namespace engine
{

    struct Ui_Element;

    /// In pixels from the top left corner of the screen.
    struct Ui_Rect
    {
        glm::vec2 position { 0.f };
        glm::vec2 size     { 0.f };

        glm::vec2 end      () const { return position + size;        }
        glm::vec2 center   () const { return position + size * 0.5f; }

        bool contains (const glm::vec2 & point) const
        {
            return point.x >= position.x && point.y >= position.y && point.x < position.x + size.x && point.y < position.y + size.y;
        }

        /// Around its center.
        Ui_Rect grown (const glm::vec2 & by) const { return { position - by, size + by * 2.f }; }
    };

    /// Where an element is in this frame.
    struct Ui_Item
    {
        Entity  entity  = null_entity;
        Entity  canvas  = null_entity;
        Ui_Rect rect;
        Ui_Rect parent;
        float   scale   = 1.f;                      // pixels of a unit
        float   opacity = 1.f;
        bool    placed  = false;                    // by a list, or over something of the world
    };

    struct Ui_Screen
    {
        std::vector< Ui_Item > items;               // the first ones are under the next ones
        Entity                 menu = null_entity;  // the canvas that has the keyboard, if any

        const Ui_Item * find (Entity entity) const;
    };

    Ui_Rect place_element (const Ui_Element & element, const Ui_Rect & parent, float scale);

    /// Changes the position and the size of an element so that it takes that rectangle.
    void    fit_element   (Ui_Element & element, const Ui_Rect & rect, const Ui_Rect & parent, float scale);

    /// Every visible element. `view_projection` places the ones that follow something of the world.
    /// `revealed` and the ones where it is are there even if they are hidden, to edit them.
    Ui_Screen lay_out_ui (Registry & registry, const glm::vec2 & screen, const glm::mat4 * view_projection = nullptr, Entity revealed = null_entity);

    /// The one that is reached from `from` in a direction (x to the right, y downwards), or null_entity.
    Entity find_neighbour (const std::vector< Ui_Item > & options, const Ui_Item & from, const glm::vec2 & direction);

}
