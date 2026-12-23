// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "ui/Ui_Layout.hpp"

#include "components/Scene_Tags.hpp"
#include "components/Transform.hpp"
#include "components/Ui_Components.hpp"

#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/vec4.hpp>

#include <algorithm>
#include <cmath>
#include <tuple>

namespace engine
{

    const Ui_Item * Ui_Screen::find (Entity entity) const
    {
        const auto found = std::ranges::find (items, entity, &Ui_Item::entity);
        return found != items.end () ? &*found : nullptr;
    }

    Ui_Rect place_element (const Ui_Element & element, const Ui_Rect & parent, float scale)
    {
        const glm::vec2 from = parent.position + parent.size * element.anchor_min;
        const glm::vec2 to   = parent.position + parent.size * element.anchor_max;
        const glm::vec2 size = glm::max (to - from + element.size * scale, glm::vec2(0.f));

        const glm::vec2 anchor = glm::mix (from, to, element.pivot);

        return { anchor + element.position * scale - size * element.pivot, size };
    }

    void fit_element (Ui_Element & element, const Ui_Rect & rect, const Ui_Rect & parent, float scale)
    {
        const glm::vec2 from   = parent.position + parent.size * element.anchor_min;
        const glm::vec2 to     = parent.position + parent.size * element.anchor_max;
        const glm::vec2 anchor = glm::mix (from, to, element.pivot);

        element.size     = (rect.size - (to - from)) / scale;
        element.position = (rect.position + rect.size * element.pivot - anchor) / scale;
    }

    namespace
    {

        struct Node
        {
            Entity             entity;
            Entity             parent;              // null_entity: directly in the screen
            const Ui_Element * element;
        };

        class Layout
        {
            Registry        & registry;
            const glm::vec2   screen;
            const glm::mat4 * view_projection;

            std::vector< Node >   nodes;            // sorted by parent, and then by order
            std::vector< Entity > revealed;
            Ui_Screen             result;

        public:

            Layout (Registry & given_registry, const glm::vec2 & given_screen, const glm::mat4 * given_matrix, Entity to_reveal)
            :
                registry       (given_registry),
                screen         (given_screen  ),
                view_projection(given_matrix  )
            {
                while (registry.has< Transform >(to_reveal) && revealed.size () < 32)
                {
                    revealed.push_back (to_reveal);
                    to_reveal = registry.get< Transform >(to_reveal).parent;
                }
            }

            Ui_Screen run ()
            {
                registry.view< Transform, Ui_Element >().each ([this] (Entity entity, const Transform & transform, const Ui_Element & element)
                {
                    if (registry.has< Editor_Hidden >(entity)) return;

                    const bool inside = registry.has< Ui_Element >(transform.parent) || registry.has< Ui_Canvas >(transform.parent);

                    nodes.push_back ({ entity, inside ? transform.parent : null_entity, &element });
                });

                std::ranges::sort (nodes, {}, [] (const Node & node) { return std::tuple(node.parent, node.element->order, entity::index_of (node.entity)); });

                struct Root { Entity entity; Ui_Canvas canvas; };

                std::vector< Root > roots { { null_entity, {} } };                      // for elements without a canvas

                registry.view< Ui_Canvas >().each ([&] (Entity entity, const Ui_Canvas & canvas) { if (!registry.has< Editor_Hidden >(entity) && is_visible (entity, canvas.visible)) roots.push_back ({ entity, canvas }); });

                std::sort (roots.begin () + 1, roots.end (), [] (const Root & a, const Root & b)
                {
                    return std::tuple(a.canvas.order, entity::index_of (a.entity)) < std::tuple(b.canvas.order, entity::index_of (b.entity));
                });

                for (const Root & root : roots)
                {
                    const glm::vec2 ratio = screen / glm::max (root.canvas.reference, glm::vec2(1.f));

                    Ui_Item item;
                    item.entity = item.canvas = root.entity;
                    item.rect   = { { 0.f, 0.f }, screen };
                    item.scale  = std::min (ratio.x, ratio.y);

                    if (root.canvas.menu) result.menu = root.entity;

                    place_children (item, 0);
                }

                return std::move(result);
            }

        private:

            auto children_of (Entity parent) const { return std::ranges::equal_range (nodes, parent, {}, &Node::parent); }

            bool is_visible (Entity entity, bool visible) const { return visible || std::ranges::find (revealed, entity) != revealed.end (); }

            /// A list can be as long as its children.
            glm::vec2 measure (const Node & node, int depth) const
            {
                glm::vec2 size = node.element->size;

                const Ui_List * list = registry.try_get< Ui_List >(node.entity);

                if (!list || !list->fit || depth > 32) return size;

                const int along = list->vertical ? 1 : 0;

                float length = list->padding * 2.f;
                int   count  = 0;

                for (const Node & child : children_of (node.entity)) if (is_visible (child.entity, child.element->visible)) { length += measure (child, depth + 1)[along]; ++count; }

                if (count == 0) return size;                                            // empty, it can still be seen in the editor

                size[along] = length + list->spacing * float(std::max (count - 1, 0));
                return size;
            }

            void place_children (const Ui_Item & parent, int depth)
            {
                if (depth > 32) return;                                                 // a parent inside its own child

                const Ui_List * list   = registry.try_get< Ui_List >(parent.entity);
                float           cursor = list ? list->padding * parent.scale : 0.f;

                for (const Node & node : children_of (parent.entity))
                {
                    if (!is_visible (node.entity, node.element->visible)) continue;

                    Ui_Item item;
                    item.entity  = node.entity;
                    item.canvas  = parent.canvas;
                    item.parent  = parent.rect;
                    item.scale   = parent.scale;
                    item.opacity = parent.opacity * node.element->opacity;

                    Ui_Element element = *node.element;
                    element.size       = measure (node, 0);

                    if (list)
                    {
                        const int   along   = list->vertical ? 1 : 0, across = 1 - along;
                        const float padding = list->padding * parent.scale;
                        const float room    = parent.rect.size[across] - padding * 2.f;

                        item.placed            = true;
                        item.rect.size         = element.size * parent.scale;
                        item.rect.size[across] = list->stretch ? std::max (room, 0.f) : item.rect.size[across];

                        item.rect.position[along]  = parent.rect.position[along] + cursor;
                        item.rect.position[across] = parent.rect.position[across] + padding + (room - item.rect.size[across]) * element.pivot[across];

                        cursor += item.rect.size[along] + list->spacing * parent.scale;
                    }
                    else
                    {
                        if (const Ui_Follow * follow = registry.try_get< Ui_Follow >(node.entity); follow && view_projection && registry.has< Transform >(follow->target))
                        {
                            const glm::vec4 clip = *view_projection * glm::vec4(registry.get< Transform >(follow->target).get_world_position () + follow->offset, 1.f);

                            if (clip.w < 0.05f) continue;                               // behind the camera

                            const glm::vec2 device = glm::vec2(clip) / clip.w;

                            item.placed = true;
                            item.parent = { glm::vec2(device.x * 0.5f + 0.5f, 0.5f - device.y * 0.5f) * screen, glm::vec2(0.f) };
                        }

                        item.rect = place_element (element, item.parent, item.scale);
                    }

                    if (const Ui_Button * button = registry.try_get< Ui_Button >(node.entity))
                    {
                        // Around its center, with what is inside.
                        const float     grown  = 1.f + 0.05f * button->hover - 0.07f * button->press;
                        const glm::vec2 center = item.rect.center ();

                        item.scale        *= grown;
                        item.rect.size    *= grown;
                        item.rect.position = center - item.rect.size * 0.5f;
                    }

                    result.items.push_back (item);

                    place_children (item, depth + 1);
                }
            }
        };

    }

    Ui_Screen lay_out_ui (Registry & registry, const glm::vec2 & screen, const glm::mat4 * view_projection, Entity revealed)
    {
        return Layout (registry, screen, view_projection, revealed).run ();
    }

    Entity find_neighbour (const std::vector< Ui_Item > & options, const Ui_Item & from, const glm::vec2 & direction)
    {
        Entity best     = null_entity;
        float  distance = 1e9f;

        for (const Ui_Item & option : options)
        {
            if (option.entity == from.entity) continue;

            // The gap between the two in that direction, and how far it is to the side.

            const glm::vec2 way    = option.rect.center () - from.rect.center ();
            const float     ahead  = glm::dot (way, direction);
            const glm::vec2 across = glm::vec2(std::abs (direction.y), std::abs (direction.x));
            const float     aside  = std::max (glm::dot (glm::abs (way), across) - glm::dot (option.rect.size + from.rect.size, across) * 0.5f, 0.f);

            if (ahead < 1.f || aside > ahead * 2.f) continue;

            const float cost = ahead + aside * 3.f + glm::dot (glm::abs (way), across) * 0.1f;

            if (cost < distance) { distance = cost; best = option.entity; }
        }

        return best;
    }

}
