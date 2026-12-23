// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Character_Mover.hpp"

#include "Physics_Shapes.hpp"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>

namespace engine
{

    namespace
    {

        constexpr float skin = 0.01f;                       // it stays this far from everything

        using Filter = std::function< bool (const btCollisionObject & ) >;

        const btCollisionObject & object_of (const btBroadphaseProxy * proxy) { return *static_cast< const btCollisionObject * >(proxy->m_clientObject); }

        /// The first thing in the way. What it already touches does not count if it moves away from it.
        struct Closest_Sweep final : btCollisionWorld::ConvexResultCallback
        {
            const Filter            & touches;
            btVector3                 direction;
            btVector3                 normal { 0, 0, 0 };
            btVector3                 point  { 0, 0, 0 };
            const btCollisionObject * object = nullptr;

            Closest_Sweep (const Filter & given_touches, const btVector3 & given_direction) : touches(given_touches), direction(given_direction) {}

            bool needsCollision (btBroadphaseProxy * proxy) const override { return touches (object_of (proxy)); }

            btScalar addSingleResult (btCollisionWorld::LocalConvexResult & result, bool is_world_normal) override
            {
                const btVector3 world_normal = is_world_normal ? result.m_hitNormalLocal : result.m_hitCollisionObject->getWorldTransform ().getBasis () * result.m_hitNormalLocal;

                if (world_normal.dot (direction) > -0.0001f) return m_closestHitFraction;

                m_closestHitFraction = result.m_hitFraction;
                normal               = world_normal;
                point                = result.m_hitPointLocal;
                object               = result.m_hitCollisionObject;

                return m_closestHitFraction;
            }
        };

        struct Closest_Ray final : btCollisionWorld::ClosestRayResultCallback
        {
            const Filter & touches;

            Closest_Ray (const btVector3 & from, const btVector3 & to, const Filter & given_touches) : ClosestRayResultCallback(from, to), touches(given_touches) {}

            bool needsCollision (btBroadphaseProxy * proxy) const override { return touches (object_of (proxy)); }
        };

        /// The deepest one: leaving it is often enough to leave the others.
        struct Deepest_Contact final : btCollisionWorld::ContactResultCallback
        {
            const Filter            & touches;
            const btCollisionObject & self;
            float                     depth = 0.f;
            btVector3                 way_out { 0, 0, 0 };

            Deepest_Contact (const Filter & given_touches, const btCollisionObject & given_self) : touches(given_touches), self(given_self) {}

            bool needsCollision (btBroadphaseProxy * proxy) const override { return touches (object_of (proxy)); }

            btScalar addSingleResult (btManifoldPoint & contact, const btCollisionObjectWrapper * first, int, int, const btCollisionObjectWrapper * , int, int) override
            {
                if (-contact.getDistance () > depth)
                {
                    depth   = -contact.getDistance ();
                    way_out = contact.m_normalWorldOnB * (first->getCollisionObject () == &self ? 1.f : -1.f);
                }

                return 0;
            }
        };

    }

    Character_Mover::Character_Mover (const btCollisionWorld & given_world, const Filter & given_touches, const Settings & given_settings)
    :
        world   (given_world   ),
        touches (given_touches ),
        settings(given_settings),
        capsule (std::max (given_settings.radius - skin, 0.01f), std::max (given_settings.height - given_settings.radius * 2.f, 0.f))
    {
    }

    std::optional< Character_Mover::Hit > Character_Mover::sweep (const glm::vec3 & feet, const glm::vec3 & delta) const
    {
        const float length = glm::length (delta);

        if (length < 1e-6f) return std::nullopt;

        // A little further, to stop before touching.
        const glm::vec3 direction = delta / length;
        const glm::vec3 from      = feet + glm::vec3(0.f, settings.height * 0.5f, 0.f);
        const glm::vec3 to        = from + direction * (length + skin);

        Closest_Sweep result (touches, to_bullet (direction));

        world.convexSweepTest (&capsule, btTransform(btQuaternion::getIdentity (), to_bullet (from)), btTransform(btQuaternion::getIdentity (), to_bullet (to)), result);

        if (!result.object) return std::nullopt;

        return Hit{ std::max (result.m_closestHitFraction * (length + skin) - skin, 0.f), glm::normalize (to_glm (result.normal)), to_glm (result.point), result.object };
    }

    bool Character_Mover::is_floor (const Hit & hit) const
    {
        if (hit.normal.y >= settings.min_ground_y) return true;
        if (hit.normal.y <= 0.f)                   return false;

        // The round end of the capsule on the edge of a step gives a slanted normal. The real one is
        // the one of the surface, a bit further inside.

        const glm::vec3 inwards = glm::vec3(-hit.normal.x, 0.f, -hit.normal.z);
        const glm::vec3 above   = hit.point + glm::normalize (inwards) * 0.02f + glm::vec3(0.f, 0.05f, 0.f);

        const btVector3 from = to_bullet (above), to = to_bullet (above - glm::vec3(0.f, 0.1f, 0.f));

        Closest_Ray ray (from, to, touches);
        world.rayTest (from, to, ray);

        return ray.hasHit () && ray.m_hitNormalWorld.y () >= settings.min_ground_y;
    }

    void Character_Mover::leave_solids (glm::vec3 & feet)
    {
        btCollisionObject self;
        self.setCollisionShape (&capsule);

        for (int i = 0; i < 4; ++i)
        {
            self.setWorldTransform (btTransform(btQuaternion::getIdentity (), to_bullet (feet + glm::vec3(0.f, settings.height * 0.5f, 0.f))));

            Deepest_Contact deepest (touches, self);

            // It only looks at the world, but Bullet does not say so.
            const_cast< btCollisionWorld & >(world).contactTest (&self, deepest);

            if (deepest.depth < 0.0005f) return;

            feet += to_glm (deepest.way_out) * deepest.depth;
        }
    }

    bool Character_Mover::slide (glm::vec3 & feet, glm::vec3 delta, Way way)
    {
        const glm::vec3 wanted  = delta;
        bool            blocked = false;
        glm::vec3       last    { 0.f };

        for (int i = 0; i < 5 && glm::length (delta) > 1e-5f; ++i)
        {
            const std::optional< Hit > hit = sweep (feet, delta);

            if (!hit) { feet += delta; break; }

            contacts.push_back ({ hit->object, hit->point, hit->normal });

            const glm::vec3 direction = glm::normalize (delta);

            feet  += direction * hit->distance;
            delta -= direction * std::min (hit->distance, glm::length (delta));

            glm::vec3 normal = hit->normal;

            if (normal.y >= settings.min_ground_y)
            {
                // A slope: the same distance on the plan, following the floor.
                if (way == Way::ground) { delta.y = -(normal.x * delta.x + normal.z * delta.z) / normal.y; continue; }
            }
            else
            {
                blocked = true;

                // A wall that leans is not a ramp, nor is the edge of a step.
                if (way != Way::falling && (normal.x != 0.f || normal.z != 0.f)) normal = glm::normalize (glm::vec3(normal.x, 0.f, normal.z));
            }

            delta -= normal * glm::dot (delta, normal);

            // Between two walls, only along the edge of both.
            if (i > 0 && glm::dot (delta, last) < 0.f)
            {
                const glm::vec3 edge   = glm::cross (normal, last);
                const float     length = glm::length (edge);

                delta = length > 0.001f ? edge / length * glm::dot (delta, edge / length) : glm::vec3(0.f);
            }

            last = normal;

            if (glm::dot (delta, wanted) <= 0.f) break;                     // never backwards
        }

        return blocked;
    }

    void Character_Mover::walk (glm::vec3 & feet, const glm::vec3 & delta, bool on_ground)
    {
        const glm::vec3 start = feet;

        if (!slide (feet, delta, on_ground ? Way::ground : Way::air) || !on_ground || settings.step_height <= 0.f) return;

        // The same, from above: if it gets further and ends on a floor, it was a step.

        const std::size_t touched = contacts.size ();
        const glm::vec3   up      { 0.f, settings.step_height, 0.f };
        const auto        ceiling = sweep (start, up);

        glm::vec3   raised = start + (ceiling ? glm::vec3(0.f, ceiling->distance, 0.f) : up);
        const float rise   = raised.y - start.y;

        slide (raised, delta, Way::ground);

        const auto step = sweep (raised, { 0.f, -rise - skin, 0.f });

        const auto advance = [&] (const glm::vec3 & place) { return (place.x - start.x) * delta.x + (place.z - start.z) * delta.z; };

        // Its round end can rest on an edge that is too high: what counts is where the edge is.
        const bool is_low = step && step->point.y <= start.y + settings.step_height + skin;

        if (is_low && is_floor (*step) && advance (raised) > advance (feet) + 1e-6f)
        {
            feet = raised - glm::vec3(0.f, step->distance, 0.f);
            return;
        }

        contacts.resize (touched);
    }

    std::optional< Character_Mover::Hit > Character_Mover::fall (glm::vec3 & feet, float distance)
    {
        has_hit_head = false;

        const glm::vec3 delta { 0.f, distance, 0.f };
        const auto      hit = sweep (feet, delta);

        if (!hit) { feet += delta; return std::nullopt; }

        contacts.push_back ({ hit->object, hit->point, hit->normal });

        const float sign = distance < 0.f ? -1.f : 1.f;

        feet.y += sign * hit->distance;

        if (sign > 0.f) { has_hit_head = true; return std::nullopt; }

        if (is_floor (*hit)) return hit;

        // Too steep: it goes on down along it.

        glm::vec3 rest { 0.f, distance + hit->distance, 0.f };
        rest -= hit->normal * glm::dot (rest, hit->normal);

        slide (feet, rest, Way::falling);

        return std::nullopt;
    }

    std::optional< Character_Mover::Hit > Character_Mover::stick (glm::vec3 & feet, float distance)
    {
        const auto hit = sweep (feet, { 0.f, -distance, 0.f });

        if (!hit || !is_floor (*hit)) return std::nullopt;

        contacts.push_back ({ hit->object, hit->point, hit->normal });

        feet.y -= hit->distance;

        return hit;
    }

}
