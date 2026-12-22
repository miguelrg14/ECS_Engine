// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "systems/Physics_System.hpp"

#include "components/Box_Collider.hpp"
#include "components/Rigid_Body.hpp"
#include "components/Transform.hpp"
#include "events/Collision_Events.hpp"
#include "systems/Collision_System.hpp"
#include "systems/Transform_System.hpp"

#include <btBulletDynamicsCommon.h>

#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/vector_relational.hpp>

#include <algorithm>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

namespace engine
{

    namespace
    {

        constexpr float fixed_step        = 1.f / 60.f;
        constexpr int   max_steps         = 8;              // below 7.5 FPS the simulation slows down instead of piling up work
        constexpr float teleport_distance = 2.f;            // a longer move in one frame is not a push
        constexpr float min_half_extent   = 0.001f;
        constexpr float size_tolerance    = 0.0001f;        // relative; rotating a matrix changes its scale by a rounding error
        constexpr float foot_clearance    = 0.04f;
        constexpr float min_mass          = 0.001f;

        enum class Role
        {
            fixed,              // static collider that has never moved
            moving,             // kinematic body, or a static collider that a script moves
            character,          // dynamic Box_Collider without Rigid_Body: pushes, does not drag
            simulated,          // moved by Bullet
        };

        btVector3    to_bullet (const glm::vec3    & v) { return { v.x, v.y, v.z }; }
        btQuaternion to_bullet (const glm::quat    & q) { return { q.x, q.y, q.z, q.w }; }
        glm::vec3    to_glm    (const btVector3    & v) { return { v.x (), v.y (), v.z () }; }
        glm::quat    to_glm    (const btQuaternion & q) { return { q.w (), q.x (), q.y (), q.z () }; }

        btTransform pose_of (const Oriented_Box & box)
        {
            return btTransform (to_bullet (glm::normalize (glm::quat_cast (box.axes))), to_bullet (box.center));
        }

        glm::vec3 clamp_half (const glm::vec3 & half)
        {
            return glm::max (half, glm::vec3(min_half_extent));
        }

        bool same_size (const glm::vec3 & a, const glm::vec3 & b)
        {
            return glm::all (glm::lessThanEqual (glm::abs (a - b), b * size_tolerance));
        }

        /// A standing character sinks a little every frame and Collision_System lifts it back.
        /// Bullet would see an unstoppable press squeezing the body under its feet, so it gets
        /// the box with the feet slightly raised.
        Oriented_Box raise_feet (Oriented_Box box)
        {
            const float clearance = std::min (foot_clearance, box.half.y * 0.5f);

            box.center += box.axes[1] * (clearance * 0.5f);
            box.half.y -= clearance * 0.5f;

            return box;
        }

    }

    struct Physics_System::Simulation
    {
        struct Body
        {
            Role      role;
            glm::vec3 built_half;                       // size the shape was created with; later ones are a scaling of it
            glm::vec3 half;
            float     mass;

            // What Physics_System wrote last: anything else in the Transform is a teleport.
            glm::vec3 position { 0.f };
            glm::quat rotation { 1.f, 0.f, 0.f, 0.f };

            std::uint32_t frame = 0;                    // last frame the entity was seen

            std::unique_ptr< btBoxShape           > shape;
            std::unique_ptr< btDefaultMotionState > motion;
            std::unique_ptr< btRigidBody          > body;
        };

        // Destroyed in reverse order: the world goes first, then what it uses.
        std::unordered_map< Entity, Body >  bodies;
        btDefaultCollisionConfiguration     configuration;
        btCollisionDispatcher               dispatcher { &configuration };
        btDbvtBroadphase                    broadphase;
        btSequentialImpulseConstraintSolver solver;
        btDiscreteDynamicsWorld             world { &dispatcher, &broadphase, &solver, &configuration };

        std::uint32_t frame = 0;

       ~Simulation ()
        {
            for (auto & [entity, body] : bodies) world.removeRigidBody (body.body.get ());
        }

        void create (Entity entity, Role role, const Oriented_Box & box, float mass)
        {
            Body & body = bodies[entity];

            body.role       = role;
            body.half       = clamp_half (box.half);
            body.built_half = body.half;
            body.mass       = mass;
            body.shape      = std::make_unique< btBoxShape           >(to_bullet (body.half));
            body.motion     = std::make_unique< btDefaultMotionState >(pose_of (box));

            const bool simulated = role == Role::simulated;

            btVector3 inertia (0, 0, 0);
            if (simulated) body.shape->calculateLocalInertia (mass, inertia);

            btRigidBody::btRigidBodyConstructionInfo info
            (
                simulated ? mass : 0.f, simulated ? body.motion.get () : nullptr, body.shape.get (), inertia
            );
            info.m_startWorldTransform = pose_of (box);

            body.body = std::make_unique< btRigidBody >(info);
            body.body->setUserIndex  (int(entity));
            body.body->setUserIndex2 (int(role));

            if (role == Role::moving || role == Role::character) make_kinematic (body);

            world.addRigidBody (body.body.get ());
        }

        void make_kinematic (Body & body)
        {
            body.body->setCollisionFlags  ((body.body->getCollisionFlags () & ~btCollisionObject::CF_STATIC_OBJECT) | btCollisionObject::CF_KINEMATIC_OBJECT);
            body.body->setActivationState (DISABLE_DEACTIVATION);
        }

        void remove (std::unordered_map< Entity, Body >::iterator iterator)
        {
            world.removeRigidBody (iterator->second.body.get ());
            bodies.erase (iterator);
        }

        /// Bullet does not wake what was resting on something that has gone.
        void wake_all ()
        {
            for (auto & [entity, body] : bodies)
            {
                if (body.role == Role::simulated) body.body->activate (true);
            }
        }

        void resize (Body & body, const glm::vec3 & half)
        {
            body.half = half;
            body.shape->setLocalScaling (to_bullet (half / body.built_half));

            if (body.role == Role::simulated) set_mass (body, body.mass);
        }

        void set_mass (Body & body, float mass)
        {
            body.mass = mass;

            btVector3 inertia (0, 0, 0);
            body.shape->calculateLocalInertia (mass, inertia);
            body.body->setMassProps        (mass, inertia);
            body.body->updateInertiaTensor ();
            body.body->activate            (true);
        }

        void teleport (Body & body, const btTransform & pose)
        {
            body.body->setWorldTransform              (pose);
            body.body->setInterpolationWorldTransform (pose);
            body.body->setLinearVelocity              (btVector3(0, 0, 0));
            body.body->setAngularVelocity             (btVector3(0, 0, 0));
            body.body->setInterpolationLinearVelocity (btVector3(0, 0, 0));
            body.body->setInterpolationAngularVelocity(btVector3(0, 0, 0));
            body.motion->setWorldTransform            (pose);
        }
    };

    Physics_System::Physics_System (Registry & given_registry, Event_Bus & given_events, Transform_System & given_transforms)
    :
        System    ("Physics_System", Priority::physics, given_registry),
        events    (given_events    ),
        transforms(given_transforms)
    {
        set_simulation (true);
    }

    Physics_System::~Physics_System () = default;

    void Physics_System::set_gravity (const glm::vec3 & value)
    {
        gravity = value;

        if (simulation) simulation->wake_all ();
    }

    std::size_t Physics_System::get_body_count () const
    {
        if (!simulation) return 0;

        return std::size_t(std::count_if (simulation->bodies.begin (), simulation->bodies.end (), [] (const auto & entry)
        {
            return entry.second.role == Role::simulated;
        }));
    }

    std::size_t Physics_System::get_awake_count () const
    {
        if (!simulation) return 0;

        return std::size_t(std::count_if (simulation->bodies.begin (), simulation->bodies.end (), [] (const auto & entry)
        {
            return entry.second.role == Role::simulated && entry.second.body->isActive ();
        }));
    }

    void Physics_System::execute (float delta_time)
    {
        if (registry.view< Transform, Box_Collider, Rigid_Body >().count () == 0)
        {
            simulation.reset ();
            previous_pairs.clear ();
            return;
        }

        if (!simulation) simulation = std::make_unique< Simulation >();

        mirror_colliders ();

        simulation->world.setGravity     (to_bullet (gravity));
        simulation->world.stepSimulation (delta_time, max_steps, fixed_step);

        copy_transforms  ();
        publish_contacts ();
    }

    void Physics_System::mirror_colliders ()
    {
        Simulation & sim   = *simulation;
        const auto   frame = ++sim.frame;
        bool         wake  = false;

        registry.view< Transform, Box_Collider >().each ([&] (Entity entity, Transform & transform, Box_Collider & collider)
        {
            if (collider.is_trigger) return;

            const Rigid_Body * rigid = registry.try_get< Rigid_Body >(entity);
            const float        mass  = rigid ? std::max (rigid->mass, min_mass) : 0.f;

            const Role role = rigid ? (rigid->is_kinematic  ? Role::moving : Role::simulated)
                                    : (collider.is_static   ? Role::fixed  : Role::character);

            Oriented_Box box = Collision_System::compute_oriented_box (transform, collider);

            if (role == Role::character) box = raise_feet (box);

            auto found = sim.bodies.find (entity);

            // A fixed collider that moved once stays in the moving role.
            const bool same_role = found != sim.bodies.end ()
                                && (found->second.role == role || (role == Role::fixed && found->second.role == Role::moving));

            if (!same_role)
            {
                if (found != sim.bodies.end ()) { sim.remove (found); wake = true; }

                sim.create (entity, role, box, mass);
                found = sim.bodies.find (entity);
                found->second.position = transform.position;
                found->second.rotation = transform.rotation;
            }

            Simulation::Body & body = found->second;

            body.frame = frame;
            body.body->setFriction    (rigid ? rigid->friction : body.role == Role::character ? 0.f : 1.f);
            body.body->setRestitution (rigid ? rigid->restitution : 1.f);

            if (const glm::vec3 half = clamp_half (box.half); !same_size (half, body.half))
            {
                sim.resize (body, half);
                wake = wake || body.role != Role::character;
            }

            if (body.role == Role::simulated)
            {
                if (mass != body.mass) sim.set_mass (body, mass);

                if (transform.position != body.position || transform.rotation != body.rotation)
                {
                    sim.teleport (body, pose_of (box));
                    body.position = transform.position;
                    body.rotation = transform.rotation;
                    wake = true;
                }

                return;
            }

            const btTransform pose = pose_of (box);

            if (pose == body.body->getWorldTransform ()) return;

            if (body.role == Role::fixed)
            {
                // From now on Bullet derives its speed from its movement, so it carries and pushes.
                body.role = Role::moving;
                sim.make_kinematic (body);
                wake = true;
            }

            const float distance = float(pose.getOrigin ().distance (body.body->getWorldTransform ().getOrigin ()));

            if (distance > teleport_distance) sim.teleport (body, pose);
            else                              body.body->setWorldTransform (pose);
        });

        for (auto iterator = sim.bodies.begin (); iterator != sim.bodies.end (); )
        {
            const auto current = iterator++;

            if (current->second.frame != frame) { sim.remove (current); wake = true; }
        }

        if (wake) sim.wake_all ();
    }

    void Physics_System::copy_transforms ()
    {
        bool moved = false;

        for (auto & [entity, body] : simulation->bodies)
        {
            if (body.role != Role::simulated) continue;

            btTransform pose;
            body.motion->getWorldTransform (pose);          // interpolated between fixed steps

            Transform          & transform = registry.get< Transform    >(entity);
            const Box_Collider & collider  = registry.get< Box_Collider >(entity);

            // Bullet moves the centre of the box; the Transform is its origin.
            const glm::quat rotation = to_glm (pose.getRotation ());
            const glm::vec3 position = to_glm (pose.getOrigin ()) - rotation * (collider.offset * transform.scale);

            if (position == body.position && rotation == body.rotation) continue;

            transform.position = body.position = position;
            transform.rotation = body.rotation = rotation;

            moved = true;
        }

        if (moved) transforms.update ();
    }

    void Physics_System::publish_contacts ()
    {
        std::vector< Contact > contacts;

        for (int i = 0; i < simulation->dispatcher.getNumManifolds (); ++i)
        {
            const btPersistentManifold & manifold = *simulation->dispatcher.getManifoldByIndexInternal (i);

            const btCollisionObject & first  = *manifold.getBody0 ();
            const btCollisionObject & second = *manifold.getBody1 ();

            // Collision_System separates characters from bodies and reports those contacts.
            if (first .getUserIndex2 () == int(Role::character)) continue;
            if (second.getUserIndex2 () == int(Role::character)) continue;

            if (manifold.getNumContacts () == 0) continue;

            const Entity a = Entity(first .getUserIndex ());
            const Entity b = Entity(second.getUserIndex ());

            const Pair pair = a < b ? Pair{ a, b } : Pair{ b, a };

            int deepest = 0;

            for (int point = 1; point < manifold.getNumContacts (); ++point)
            {
                if (manifold.getContactPoint (point).getDistance () < manifold.getContactPoint (deepest).getDistance ()) deepest = point;
            }

            const btManifoldPoint & point = manifold.getContactPoint (deepest);

            // A contact starts when the boxes touch and lasts while Bullet keeps them together,
            // so a resting body that trembles by a hair does not start one every frame.
            const bool touching = point.getDistance () <= 0.f
                               || std::binary_search (previous_pairs.begin (), previous_pairs.end (), pair);

            if (!touching) continue;

            const glm::vec3 normal = to_glm (point.m_normalWorldOnB);       // from second to first

            // The impulse that separated them, turned into the change of speed it caused.
            float impulse = 0.f;
            for (int k = 0; k < manifold.getNumContacts (); ++k) impulse += manifold.getContactPoint (k).getAppliedImpulse ();

            const btRigidBody * first_body  = btRigidBody::upcast (&first );
            const btRigidBody * second_body = btRigidBody::upcast (&second);

            const float inverse_mass = (first_body  ? float(first_body ->getInvMass ()) : 0.f)
                                     + (second_body ? float(second_body->getInvMass ()) : 0.f);

            contacts.push_back ({ pair, a < b ? normal : -normal, impulse * inverse_mass });
        }

        std::sort (contacts.begin (), contacts.end (), [] (const Contact & a, const Contact & b) { return a.pair < b.pair; });

        std::vector< Pair > pairs;
        pairs.reserve (contacts.size ());

        for (const Contact & contact : contacts)
        {
            if (!pairs.empty () && pairs.back () == contact.pair) continue;

            pairs.push_back (contact.pair);

            if (!std::binary_search (previous_pairs.begin (), previous_pairs.end (), contact.pair))
            {
                events.publish (Collision_Enter{ contact.pair.first, contact.pair.second, contact.normal, contact.impact_speed });
            }
        }

        previous_pairs.swap (pairs);
    }

}
