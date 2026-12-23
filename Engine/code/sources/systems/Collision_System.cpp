// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "systems/Collision_System.hpp"

#include "Physics_Shapes.hpp"

#include "components/Box_Collider.hpp"
#include "components/Character.hpp"
#include "components/Rigid_Body.hpp"
#include "components/Shape_Collider.hpp"
#include "components/Transform.hpp"
#include "core/Collision_Layers.hpp"
#include "events/Collision_Events.hpp"
#include "systems/Transform_System.hpp"

#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/mat3x3.hpp>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <numeric>
#include <optional>
#include <utility>
#include <vector>

namespace engine
{

    namespace
    {

        Collision_System::Pair make_ordered_pair (Entity a, Entity b)
        {
            return a < b ? Collision_System::Pair{ a, b } : Collision_System::Pair{ b, a };
        }

    }

    Aabb Collision_System::compute_world_box (const Transform & transform, const Box_Collider & collider)
    {
        const glm::vec3 center = glm::vec3(transform.world * glm::vec4(collider.offset, 1.f));

        // Each local axis, scaled and rotated, contributes |axis| * half extent to the world half size.
        const glm::mat3 axes (transform.world);

        const glm::vec3 half = glm::abs (axes[0]) * collider.half_extents.x
                             + glm::abs (axes[1]) * collider.half_extents.y
                             + glm::abs (axes[2]) * collider.half_extents.z;

        return { center - half, center + half };
    }

    Oriented_Box Collision_System::compute_oriented_box (const Transform & transform, const Box_Collider & collider)
    {
        Oriented_Box box;

        box.center = glm::vec3(transform.world * glm::vec4(collider.offset, 1.f));
        box.axes   = glm::mat3(transform.world);

        for (int i = 0; i < 3; ++i)
        {
            const float scale = glm::length (box.axes[i]);

            box.half[i] = collider.half_extents[i] * scale;

            // An axis scaled to zero has no direction left: use the world's.
            box.axes[i] = scale > 0.f ? box.axes[i] / scale : glm::mat3(1.f)[i];
        }

        return box;
    }

    std::optional< glm::vec3 > Collision_System::find_separation (const Oriented_Box & box, const Oriented_Box & other)
    {
        const glm::vec3 between = box.center - other.center;

        float     least = std::numeric_limits< float >::max ();
        glm::vec3 result (0.f);

        // False when the boxes are apart along this axis: then they do not overlap.
        auto overlaps_along = [&] (glm::vec3 axis, float bias)
        {
            const float length = glm::length (axis);

            if (length < 1e-4f) return true;            // cross product of parallel edges: nothing to test

            axis /= length;

            float reach = 0.f;

            for (int i = 0; i < 3; ++i)
            {
                reach += std::abs (glm::dot (box  .axes[i], axis)) * box  .half[i];
                reach += std::abs (glm::dot (other.axes[i], axis)) * other.half[i];
            }

            const float distance = glm::dot (between, axis);
            const float depth    = reach - std::abs (distance);

            if (depth <= 0.f) return false;

            if (depth * bias < least)
            {
                least  = depth * bias;
                result = axis * (distance >= 0.f ? depth : -depth);
            }

            return true;
        };

        for (int i = 0; i < 3; ++i) if (!overlaps_along (other.axes[i], 1.f)) return std::nullopt;
        for (int i = 0; i < 3; ++i) if (!overlaps_along (box  .axes[i], 1.f)) return std::nullopt;

        // Edge against edge. Slightly penalized: on a tie, the direction of a face is steadier.
        for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
        {
            if (!overlaps_along (glm::cross (box.axes[i], other.axes[j]), 1.05f)) return std::nullopt;
        }

        return result;
    }

    Collision_System::Collision_System (Registry & given_registry, Event_Bus & given_events, Transform_System & given_transforms)
    :
        System    ("Collision_System", Priority::collision, given_registry),
        events    (given_events    ),
        transforms(given_transforms)
    {
        set_simulation (true);
    }

    void Collision_System::execute (float )
    {
        gather_bodies ();

        std::vector< Aabb > boxes;
        boxes.reserve (bodies.size ());
        for (const Body & body : bodies) boxes.push_back (body.box);

        pair_tests = 0;

        const auto overlaps = find_overlaps (boxes, &pair_tests);

        trigger_pairs.clear ();
        contact_pairs.clear ();

        bool moved = false;

        for (const auto & [first, second] : overlaps)
        {
            Body & a = bodies[first ];
            Body & b = bodies[second];

            // Boxes move while pairs are resolved: check again with the current ones.
            if (!a.box.overlaps (b.box)) continue;

            const bool a_trigger = a.is_trigger;
            const bool b_trigger = b.is_trigger;

            if (a_trigger && b_trigger) continue;                       // triggers ignore each other

            if (layers && !layers->collide (a.layer, b.layer)) continue;

            if (a_trigger || b_trigger)
            {
                // Two boxes touch if the ones around them do. The other shapes are looked at closely.
                if ((!a.collider || !b.collider) && !are_really_touching (a, b)) continue;

                const Entity trigger = a_trigger ? a.entity : b.entity;
                const Entity other   = a_trigger ? b.entity : a.entity;

                // Ordered (trigger, other) so enter/exit always name the trigger first.
                trigger_pairs.emplace_back (trigger, other);
                continue;
            }

            if (!a.collider || !b.collider) continue;                       // of Physics_System

            if (a.collider->is_static && b.collider->is_static) continue;   // walls touching walls

            if (a.is_rigid || b.is_rigid)
            {
                Body & rigid = a.is_rigid ? a : b;
                Body & other = a.is_rigid ? b : a;

                // Bodies against bodies and against static colliders are Physics_System's.
                if (!other.is_rigid && !other.collider->is_static) resolve_rigid (other, rigid, moved);
                continue;
            }

            contact_pairs.push_back (make_ordered_pair (a.entity, b.entity));
            resolve (a, b, moved);
        }

        // Children of pushed entities must follow in this same frame.
        if (moved) transforms.update ();

        publish_changes ();
    }

    void Collision_System::gather_bodies ()
    {
        bodies.clear ();

        registry.view< Transform, Box_Collider >().each ([this] (Entity entity, Transform & transform, Box_Collider & collider)
        {
            collider.last_push = glm::vec3(0.f);

            if (registry.has< Character >(entity)) return;

            bodies.push_back ({ entity, compute_world_box (transform, collider), &collider, registry.has< Rigid_Body >(entity), collider.is_trigger, collider.layer });
        });

        // Without a trigger, nobody would ask for the others.

        bool has_triggers = std::ranges::any_of (bodies, &Body::is_trigger);

        registry.view< Transform, Shape_Collider >().each ([&] (Entity , const Transform & , const Shape_Collider & collider) { has_triggers = has_triggers || collider.is_trigger; });

        if (has_triggers)
        {
            const auto add = [this] (Entity entity, const std::optional< Collider_View > & view)
            {
                if (view) bodies.push_back ({ entity, box_around (*view), nullptr, registry.has< Rigid_Body >(entity), view->is_trigger, view->layer });
            };

            registry.view< Transform, Shape_Collider >().each ([&] (Entity entity, const Transform & , const Shape_Collider & )
            {
                if (!registry.has< Box_Collider >(entity) && !registry.has< Character >(entity)) add (entity, view_collider (registry, entity));
            });

            registry.view< Transform, Character >().each ([&] (Entity entity, const Transform & , const Character & ) { add (entity, view_character (registry, entity)); });
        }

        // The view walks pools backwards; sort for a stable, creation-ordered result.
        std::sort (bodies.begin (), bodies.end (), [] (const Body & a, const Body & b) { return a.entity < b.entity; });
    }

    bool Collision_System::are_really_touching (const Body & a, const Body & b) const
    {
        const auto view = [this] (Entity entity) { return registry.has< Character >(entity) ? view_character (registry, entity) : view_collider (registry, entity); };

        const auto first = view (a.entity), second = view (b.entity);

        return first && second && are_overlapping (*first, *second);
    }

    std::vector< std::pair< std::size_t, std::size_t > > Collision_System::find_overlaps (const std::vector< Aabb > & boxes, std::size_t * tests)
    {
        // Sweep and prune on X: after sorting by min.x, box i can only overlap the boxes
        // that start before it ends; the inner loop stops at the first one that does not.

        std::vector< std::size_t > order (boxes.size ());
        std::iota (order.begin (), order.end (), std::size_t(0));

        std::stable_sort (order.begin (), order.end (), [&boxes] (std::size_t a, std::size_t b)
        {
            return boxes[a].min.x < boxes[b].min.x;
        });

        std::vector< std::pair< std::size_t, std::size_t > > result;

        for (std::size_t i = 0; i < order.size (); ++i)
        {
            const Aabb & box = boxes[order[i]];

            for (std::size_t j = i + 1; j < order.size (); ++j)
            {
                const Aabb & other = boxes[order[j]];

                if (other.min.x >= box.max.x) break;          // sorted: no later box can overlap in x

                if (tests) ++*tests;

                if (box.overlaps (other))
                {
                    result.emplace_back (std::min (order[i], order[j]), std::max (order[i], order[j]));
                }
            }
        }

        // Deterministic order regardless of positions.
        std::sort (result.begin (), result.end ());

        return result;
    }

    void Collision_System::resolve (Body & a, Body & b, bool & moved)
    {
        // Penetration along each axis; the smallest one is the cheapest way out.
        const glm::vec3 depth = glm::min (a.box.max, b.box.max) - glm::max (a.box.min, b.box.min);

        int axis = 0;
        if (depth.y < depth[axis]) axis = 1;
        if (depth.z < depth[axis]) axis = 2;

        const float a_center = (a.box.min[axis] + a.box.max[axis]) * 0.5f;
        const float b_center = (b.box.min[axis] + b.box.max[axis]) * 0.5f;

        // Normal from b to a.
        glm::vec3 normal (0.f);
        normal[axis] = a_center >= b_center ? 1.f : -1.f;

        const bool a_moves = !a.collider->is_static;
        const bool b_moves = !b.collider->is_static;

        // Both dynamic: half each. One static: the other takes it all.
        const float a_share = a_moves ? (b_moves ? 0.5f : 1.f) : 0.f;
        const float b_share = b_moves ? (a_moves ? 0.5f : 1.f) : 0.f;

        push (a,  normal * depth[axis] * a_share, moved);
        push (b, -normal * depth[axis] * b_share, moved);

        // Remember the normal for the enter event (published later, only for new pairs).
        // Stored for the (lower, higher) order of the pair: from the higher entity towards the lower.
        last_normal_of_pair[make_ordered_pair (a.entity, b.entity)] = a.entity < b.entity ? normal : -normal;
    }

    void Collision_System::resolve_rigid (Body & character, Body & rigid, bool & moved)
    {
        const Oriented_Box character_box = compute_oriented_box (registry.get< Transform >(character.entity), *character.collider);
        const Oriented_Box rigid_box     = compute_oriented_box (registry.get< Transform >(rigid    .entity), *rigid    .collider);

        const std::optional< glm::vec3 > separation = find_separation (character_box, rigid_box);

        if (!separation) return;                        // only their axis-aligned boxes overlap

        const float     depth  = glm::length (*separation);
        const glm::vec3 normal = *separation / depth;

        // A character stands or is blocked, it does not slide: the push is either vertical or
        // horizontal, stretched to clear the same depth. Slopes up to 45 degrees hold it up.
        constexpr float steepest = 0.7f;

        if (normal.y > steepest)
        {
            push (character, { 0.f, depth / normal.y, 0.f }, moved);
        }
        else if (normal.y > -steepest)
        {
            const glm::vec3 flat { normal.x, 0.f, normal.z };

            push (character, flat * (depth / glm::dot (flat, flat)), moved);
        }
        // else: the body is on top of the character. Pushing down would bury the character
        // in the floor; Physics_System lifts the body instead.

        const Pair pair = make_ordered_pair (character.entity, rigid.entity);

        contact_pairs.push_back (pair);
        last_normal_of_pair[pair] = character.entity < rigid.entity ? normal : -normal;
    }

    void Collision_System::push (Body & body, const glm::vec3 & delta, bool & moved)
    {
        if (delta == glm::vec3(0.f)) return;

        Transform & transform = registry.get< Transform >(body.entity);

        transform.position   += delta;          // dynamic colliders are roots: local == world
        transform.world[3]   += glm::vec4(delta, 0.f);
        body.box.min         += delta;
        body.box.max         += delta;
        body.collider->last_push += delta;

        moved = true;
    }

    void Collision_System::publish_changes ()
    {
        std::sort (trigger_pairs.begin (), trigger_pairs.end ());
        std::sort (contact_pairs.begin (), contact_pairs.end ());

        trigger_pairs.erase (std::unique (trigger_pairs.begin (), trigger_pairs.end ()), trigger_pairs.end ());
        contact_pairs.erase (std::unique (contact_pairs.begin (), contact_pairs.end ()), contact_pairs.end ());

        // New pairs: in this frame, not in the previous one. Gone pairs: the opposite.

        std::vector< Pair > changed;

        std::set_difference (trigger_pairs.begin (), trigger_pairs.end (),
                             previous_trigger_pairs.begin (), previous_trigger_pairs.end (), std::back_inserter (changed));

        for (const Pair & pair : changed) events.publish (Trigger_Enter{ pair.first, pair.second });

        changed.clear ();

        std::set_difference (previous_trigger_pairs.begin (), previous_trigger_pairs.end (),
                             trigger_pairs.begin (), trigger_pairs.end (), std::back_inserter (changed));

        for (const Pair & pair : changed) events.publish (Trigger_Exit{ pair.first, pair.second });

        changed.clear ();

        std::set_difference (contact_pairs.begin (), contact_pairs.end (),
                             previous_contact_pairs.begin (), previous_contact_pairs.end (), std::back_inserter (changed));

        for (const Pair & pair : changed) events.publish (Collision_Enter{ pair.first, pair.second, last_normal_of_pair[pair] });

        previous_trigger_pairs.swap (trigger_pairs);
        previous_contact_pairs.swap (contact_pairs);
        last_normal_of_pair.clear ();
    }

}
