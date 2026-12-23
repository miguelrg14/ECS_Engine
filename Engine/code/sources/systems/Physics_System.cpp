// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "systems/Physics_System.hpp"

#include "Character_Mover.hpp"
#include "Physics_Shapes.hpp"

#include "components/Box_Collider.hpp"
#include "components/Character.hpp"
#include "components/Joint.hpp"
#include "components/Rigid_Body.hpp"
#include "components/Shape_Collider.hpp"
#include "components/Transform.hpp"
#include "core/Log.hpp"
#include "events/Collision_Events.hpp"
#include "systems/Collision_System.hpp"
#include "systems/Transform_System.hpp"

#include <btBulletDynamicsCommon.h>

#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>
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
            walker,             // a Character: moved here, with sweeps
            simulated,          // moved by Bullet
        };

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
        void raise_feet (Collider_View & collider)
        {
            const float clearance = std::min (foot_clearance, collider.solid.half.y * 0.5f);

            collider.pose          = collider.pose * btTransform (btQuaternion::getIdentity (), btVector3(0, clearance * 0.5f, 0));
            collider.solid.half.y -= clearance * 0.5f;
        }

        // Three numbers of a body are free for its owner: the entity, its role and its layer.

        Entity entity_of (const btCollisionObject & object) { return Entity(object.getUserIndex ()); }
        Role   role_of   (const btCollisionObject & object) { return Role(object.getUserIndex2 ()); }
        int    layer_of  (const btCollisionObject & object) { return object.getUserIndex3 (); }

        /// Which pairs Bullet looks at.
        struct Pair_Filter final : btOverlapFilterCallback
        {
            Collision_Layers layers;

            bool needBroadphaseCollision (btBroadphaseProxy * first, btBroadphaseProxy * second) const override
            {
                const auto & a = *static_cast< const btCollisionObject * >(first ->m_clientObject);
                const auto & b = *static_cast< const btCollisionObject * >(second->m_clientObject);

                return (role_of (a) == Role::simulated || role_of (b) == Role::simulated) && layers.collide (layer_of (a), layer_of (b));
            }
        };

        /// Axes at a point, with the first one along `axis`.
        btTransform frame_of (const btVector3 & point, const glm::vec3 & axis)
        {
            // The joint works around, or along, its X.

            const float     length  = glm::length (axis);
            const glm::vec3 x       = length > 0.0001f ? axis / length : glm::vec3(0.f, 1.f, 0.f);
            const glm::vec3 helper  = std::abs (x.y) < 0.9f ? glm::vec3(0.f, 1.f, 0.f) : glm::vec3(1.f, 0.f, 0.f);
            const glm::vec3 z       = glm::normalize (glm::cross (x, helper));
            const glm::vec3 y       = glm::cross (z, x);

            return btTransform (btMatrix3x3(x.x, y.x, z.x, x.y, y.y, z.y, x.z, y.z, z.z), point);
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
            glm::vec3     local_center { 0.f };         // from the entity, without its scale

            Solid     solid;

            std::unique_ptr< btCollisionShape     > shape;
            std::unique_ptr< btDefaultMotionState > motion;
            std::unique_ptr< btRigidBody          > body;
        };

        /// A joint as it was made, to know what has changed.
        struct Link
        {
            Joint              joint;
            const btRigidBody * body  = nullptr;
            const btRigidBody * other = nullptr;
            std::uint32_t      frame = 0;

            std::unique_ptr< btTypedConstraint > constraint;
        };

        /// What a character stands on, and where that was.
        struct Walk
        {
            Entity    ground = null_entity;
            glm::mat4 place  { 1.f };
        };

        // Destroyed in reverse order: the world goes first, then what it uses.
        Shape_Factory                       factory;
        Pair_Filter                         filter;
        std::unordered_map< Entity, Body >  bodies;
        btDefaultCollisionConfiguration     configuration;
        btCollisionDispatcher               dispatcher { &configuration };
        btDbvtBroadphase                    broadphase;
        btSequentialImpulseConstraintSolver solver;
        btDiscreteDynamicsWorld             world { &dispatcher, &broadphase, &solver, &configuration };

        std::unordered_map< Entity, Link > links;
        std::unordered_map< Entity, Walk > walks;

        std::uint32_t frame = 0;

        Simulation () { broadphase.getOverlappingPairCache ()->setOverlapFilterCallback (&filter); }

       ~Simulation ()
        {
            for (auto & [entity, link] : links) world.removeConstraint (link.constraint.get ());
            for (auto & [entity, body] : bodies) world.removeRigidBody (body.body.get ());
        }

        void create (Entity entity, Role role, const Collider_View & collider, float mass)
        {
            Body & body = bodies[entity];

            body.role       = role;
            body.solid      = collider.solid;
            body.half       = clamp_half (collider.solid.half);
            body.built_half = body.half;
            body.mass       = mass;
            body.solid.half = body.half;

            const bool simulated = role == Role::simulated;

            body.shape      = factory.make (body.solid, simulated);
            body.motion     = std::make_unique< btDefaultMotionState >(collider.pose);

            btVector3 inertia (0, 0, 0);
            if (simulated) body.shape->calculateLocalInertia (mass, inertia);

            btRigidBody::btRigidBodyConstructionInfo info
            (
                simulated ? mass : 0.f, simulated ? body.motion.get () : nullptr, body.shape.get (), inertia
            );
            info.m_startWorldTransform = collider.pose;

            body.body = std::make_unique< btRigidBody >(info);
            body.body->setUserIndex  (int(entity));
            body.body->setUserIndex2 (int(role));
            body.body->setUserIndex3 (collider.layer);

            // A ball on a floor would never stop.
            if (collider.solid.kind != Solid::Kind::box) { body.body->setRollingFriction (0.01f); body.body->setSpinningFriction (0.01f); }

            if (role == Role::moving || role == Role::character || role == Role::walker) make_kinematic (body);

            world.addRigidBody (body.body.get ());
        }

        void make_kinematic (Body & body)
        {
            body.body->setCollisionFlags  ((body.body->getCollisionFlags () & ~btCollisionObject::CF_STATIC_OBJECT) | btCollisionObject::CF_KINEMATIC_OBJECT);
            body.body->setActivationState (DISABLE_DEACTIVATION);
        }

        void remove_links_of (const btRigidBody * body)
        {
            for (auto iterator = links.begin (); iterator != links.end (); )
            {
                const auto current = iterator++;
                if (current->second.body == body || current->second.other == body) remove (current);
            }
        }

        void remove (std::unordered_map< Entity, Link >::iterator iterator)
        {
            world.removeConstraint (iterator->second.constraint.get ());
            links.erase (iterator);
        }

        void remove (std::unordered_map< Entity, Body >::iterator iterator)
        {
            remove_links_of       (iterator->second.body.get ());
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

        btRigidBody * find (Entity entity)
        {
            const auto found = bodies.find (entity);
            return found != bodies.end () ? found->second.body.get () : nullptr;
        }

        /// Other rules: the pairs that Bullet had found are not valid any more.
        void set_layers (const Collision_Layers & layers)
        {
            if (filter.layers == layers) return;

            filter.layers = layers;
            for (auto & [entity, body] : bodies) world.refreshBroadphaseProxy (body.body.get ());
            wake_all ();
        }

        void resize (Body & body, const glm::vec3 & half)
        {
            body.half = body.solid.half = half;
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
        if (frames_with_queries > 0) --frames_with_queries;

        walked.clear ();

        if (!is_needed ())
        {
            simulation.reset ();
            previous_pairs.clear ();
            requests.clear ();
            return;
        }

        if (!simulation) simulation = std::make_unique< Simulation >();

        mirror_colliders ();
        update_joints    ();
        apply_requests   ();
        move_characters  (delta_time);

        simulation->world.setGravity     (to_bullet (gravity));
        simulation->world.stepSimulation (delta_time, max_steps, fixed_step);

        copy_transforms  ();
        publish_contacts ();
        remove_broken    ();
    }

    bool Physics_System::is_needed () const
    {
        return frames_with_queries > 0 || registry.view< Transform, Rigid_Body >().count () > 0 || registry.view< Transform, Character >().count () > 0;
    }

    void Physics_System::mirror_colliders ()
    {
        Simulation & sim   = *simulation;
        const auto   frame = ++sim.frame;
        bool         wake  = false;

        sim.set_layers (layers ? *layers : Collision_Layers{});

        const auto mirror = [&] (Entity entity, Collider_View collider, bool is_walker)
        {
            if (collider.is_trigger) return;

            const Transform & transform = registry.get< Transform >(entity);

            const Rigid_Body * rigid = is_walker ? nullptr : registry.try_get< Rigid_Body >(entity);
            const float        mass  = rigid ? std::max (rigid->mass, min_mass) : 0.f;

            const Role role = is_walker ? Role::walker : rigid ? (rigid->is_kinematic  ? Role::moving : Role::simulated)
                                    : (collider.is_static   ? Role::fixed  : Role::character);

            if (role == Role::character) raise_feet (collider);

            auto found = sim.bodies.find (entity);

            // A fixed collider that moved once stays in the moving role.
            const bool same_role = found != sim.bodies.end ()
                                && (found->second.role == role || (role == Role::fixed && found->second.role == Role::moving));

            if (!same_role || found->second.solid.is_another_than (collider.solid))
            {
                if (found != sim.bodies.end ()) { sim.remove (found); wake = true; }

                sim.create (entity, role, collider, mass);
                found = sim.bodies.find (entity);
                found->second.position = transform.position;
                found->second.rotation = transform.rotation;
            }

            Simulation::Body & body = found->second;

            body.frame        = frame;
            body.local_center = collider.local_center;
            body.body->setFriction    (rigid ? rigid->friction : body.role == Role::character || is_walker ? 0.f : 1.f);
            body.body->setRestitution (rigid ? rigid->restitution : 1.f);

            if (layer_of (*body.body) != collider.layer)
            {
                body.body->setUserIndex3 (collider.layer);
                sim.world.refreshBroadphaseProxy (body.body.get ());
                wake = true;
            }

            if (const glm::vec3 half = clamp_half (collider.solid.half); collider.solid.kind == Solid::Kind::box && !same_size (half, body.half))
            {
                sim.resize (body, half);
                wake = wake || body.role != Role::character;
            }

            if (body.role == Role::simulated)
            {
                if (mass != body.mass) sim.set_mass (body, mass);

                body.body->setDamping       (std::clamp (rigid->damping, 0.f, 1.f), std::clamp (rigid->damping, 0.f, 1.f));
                body.body->setAngularFactor (rigid->is_upright ? 0.f : 1.f);

                if (rigid->is_fast)
                {
                    btVector3 center;
                    btScalar  radius;
                    body.shape->getBoundingSphere (center, radius);
                    body.body->setCcdMotionThreshold   (radius * 0.5f);
                    body.body->setCcdSweptSphereRadius (radius * 0.4f);
                }
                else body.body->setCcdMotionThreshold (0.f);

                if (transform.position != body.position || transform.rotation != body.rotation)
                {
                    sim.teleport (body, collider.pose);
                    body.position = transform.position;
                    body.rotation = transform.rotation;
                    wake = true;
                }

                return;
            }

            if (is_walker) return;                          // move_characters does it

            const btTransform & pose = collider.pose;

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
        };

        registry.view< Transform, Box_Collider >().each ([&] (Entity entity, const Transform & , const Box_Collider & )
        {
            if (!registry.has< Character >(entity)) mirror (entity, *view_collider (registry, entity), false);
        });

        registry.view< Transform, Shape_Collider >().each ([&] (Entity entity, const Transform & , const Shape_Collider & )
        {
            if (registry.has< Character >(entity) || registry.has< Box_Collider >(entity)) return;
            if (const auto collider = view_collider (registry, entity)) mirror (entity, *collider, false);
        });

        registry.view< Transform, Character >().each ([&] (Entity entity, const Transform & , const Character & ) { mirror (entity, *view_character (registry, entity), true); });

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

            Transform & transform = registry.get< Transform >(entity);

            // Bullet moves the centre of the shape; the Transform is the origin of the entity.
            const glm::quat rotation = to_glm (pose.getRotation ());
            const glm::vec3 position = to_glm (pose.getOrigin ()) - rotation * (body.local_center * transform.scale);

            if (position == body.position && rotation == body.rotation) continue;

            transform.position = body.position = position;
            transform.rotation = body.rotation = rotation;

            moved = true;
        }

        if (moved) transforms.update ();
    }

    void Physics_System::publish_contacts ()
    {
        std::vector< Contact > contacts = walked;

        for (int i = 0; i < simulation->dispatcher.getNumManifolds (); ++i)
        {
            const btPersistentManifold & manifold = *simulation->dispatcher.getManifoldByIndexInternal (i);

            const btCollisionObject & first  = *manifold.getBody0 ();
            const btCollisionObject & second = *manifold.getBody1 ();

            // Collision_System separates characters from bodies and reports those contacts.
            if (first .getUserIndex2 () == int(Role::character)) continue;
            if (second.getUserIndex2 () == int(Role::character)) continue;

            // The ones of a Character are known since it moved.
            if (role_of (first) == Role::walker || role_of (second) == Role::walker) continue;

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

    // ------------------------------------------------------------------------
    // Characters

    void Physics_System::move_characters (float delta_time)
    {
        Simulation & sim   = *simulation;
        bool         moved = false;

        for (auto iterator = sim.walks.begin (); iterator != sim.walks.end (); ) iterator = registry.valid (iterator->first) && registry.has< Character >(iterator->first) ? std::next (iterator) : sim.walks.erase (iterator);

        // What they stand on has just been moved: the tree of Bullet has to know.
        sim.world.updateAabbs ();

        registry.view< Transform, Character >().each ([&] (Entity entity, Transform & transform, Character & character)
        {
            Simulation::Body & body = sim.bodies.at (entity);
            Simulation::Walk & walk = sim.walks[entity];

            const std::function< bool (const btCollisionObject & ) > touches = [&] (const btCollisionObject & object)
            {
                return &object != body.body.get () && sim.filter.layers.collide (character.layer, layer_of (object));
            };

            Character_Mover mover (sim.world, touches,
            {
                character.radius, std::max (character.height, character.radius * 2.f), character.step_height,
                std::cos (glm::radians (std::clamp (character.max_slope, 0.f, 89.f)))
            });

            glm::vec3 feet = transform.position;

            // It goes with what is under it.

            if (walk.ground != null_entity && registry.valid (walk.ground) && registry.has< Transform >(walk.ground))
            {
                const glm::mat4 & now     = registry.get< Transform >(walk.ground).world;
                const glm::vec3   carried = glm::vec3(now * glm::inverse (walk.place) * glm::vec4(feet, 1.f)) - feet;

                if (glm::length (carried) < teleport_distance) feet += carried;
            }

            mover.leave_solids (feet);

            const glm::vec3 wanted    = { character.velocity.x * delta_time, 0.f, character.velocity.z * delta_time };
            const bool      was_down  = character.is_grounded && character.velocity.y <= 0.f;

            character.landing_speed = 0.f;

            mover.walk (feet, wanted, was_down);

            const std::size_t walls = mover.contacts.size ();

            std::optional< Character_Mover::Hit > floor;

            if (was_down) floor = mover.stick (feet, std::max (character.step_height, 0.05f));

            if (!floor)
            {
                character.velocity.y = std::max (character.velocity.y - character.gravity * delta_time, -100.f);

                floor = mover.fall (feet, character.velocity.y * delta_time);

                if (mover.has_hit_head) character.velocity.y = std::min (character.velocity.y, 0.f);
            }

            if (floor)
            {
                if (!character.is_grounded) character.landing_speed = std::max (-character.velocity.y, 0.f);
                character.velocity.y = 0.f;
            }

            character.is_grounded   = floor.has_value ();
            character.ground_normal = floor ? floor->normal : glm::vec3(0.f, 1.f, 0.f);
            character.ground        = floor ? entity_of (*floor->object) : null_entity;

            walk.ground = character.ground;
            if (floor && registry.has< Transform >(walk.ground)) walk.place = registry.get< Transform >(walk.ground).world;

            // Bodies in its way receive a push.

            for (std::size_t i = 0; i < mover.contacts.size (); ++i)
            {
                const Character_Mover::Contact & contact = mover.contacts[i];
                const Entity                     other   = entity_of (*contact.object);

                walked.push_back ({ entity < other ? Pair{ entity, other } : Pair{ other, entity }, entity < other ? contact.normal : -contact.normal, 0.f });

                if (i >= walls || role_of (*contact.object) != Role::simulated) continue;

                btRigidBody   & pushed = *sim.find (other);
                const glm::vec3 flat   = { -contact.normal.x, 0.f, -contact.normal.z };

                // Not faster than who pushes it.
                const float speed = glm::dot (glm::vec3(character.velocity.x, 0.f, character.velocity.z), flat);
                if (speed <= 0.f || float(pushed.getLinearVelocity ().dot (to_bullet (flat))) > speed) continue;

                pushed.activate     (true);
                pushed.applyImpulse (to_bullet (flat * character.push_force * delta_time), to_bullet (contact.point) - pushed.getWorldTransform ().getOrigin ());
            }

            const btTransform pose (btQuaternion::getIdentity (), to_bullet (feet + body.local_center));

            if (feet != transform.position)
            {
                const bool is_jump = glm::distance (feet, to_glm (body.body->getWorldTransform ().getOrigin ()) - body.local_center) > teleport_distance;

                transform.position = feet;
                moved              = true;

                if (is_jump) sim.teleport (body, pose);
            }

            body.body->setWorldTransform (pose);
        });

        if (moved) transforms.update ();
    }

    // ------------------------------------------------------------------------
    // Joints

    void Physics_System::update_joints ()
    {
        Simulation & sim = *simulation;

        registry.view< Transform, Joint >().each ([&] (Entity entity, const Transform & , const Joint & joint)
        {
            btRigidBody * body  = sim.find (entity);
            btRigidBody * other = registry.valid (joint.other) ? sim.find (joint.other) : nullptr;

            if (!body || role_of (*body) != Role::simulated || body == other) return;

            if (joint.other != null_entity && !other) return;           // it has no collider yet

            auto found = sim.links.find (entity);

            if (found != sim.links.end ())
            {
                const Simulation::Link & link = found->second;

                const bool is_the_same = link.body == body && link.other == other && link.joint.type == joint.type
                                      && link.joint.anchor == joint.anchor && link.joint.axis == joint.axis && link.joint.collide == joint.collide;

                if (!is_the_same) { sim.remove (found); found = sim.links.end (); }
            }

            const bool is_new = found == sim.links.end ();

            if (is_new)
            {
                // Bullet measures from the first one to the second, so this entity is the second.

                const btTransform & place = body->getWorldTransform ();
                const glm::quat     turn  = to_glm (place.getRotation ());
                const glm::vec3     local = joint.anchor - sim.bodies.at (entity).local_center * registry.get< Transform >(entity).scale;
                const btTransform   frame = frame_of (place * to_bullet (local), turn * joint.axis);

                Simulation::Link & link = sim.links[entity];

                link.body  = body;
                link.other = other;

                if (joint.type == Joint_Type::ball)
                {
                    if (other) link.constraint = std::make_unique< btPoint2PointConstraint >(*other, *body, other->getWorldTransform ().inverse () * frame.getOrigin (), to_bullet (local));
                    else       link.constraint = std::make_unique< btPoint2PointConstraint >(*body, to_bullet (local));
                }
                else if (other) link.constraint = std::make_unique< btGeneric6DofSpring2Constraint >(*other, *body, other->getWorldTransform ().inverse () * frame, place.inverse () * frame);
                else            link.constraint = std::make_unique< btGeneric6DofSpring2Constraint >(*body, place.inverse () * frame);

                // A small body far from its point needs more passes than a pile of crates.
                link.constraint->setOverrideNumSolverIterations (50);

                sim.world.addConstraint (link.constraint.get (), !joint.collide);
                body->activate (true);

                found = sim.links.find (entity);
            }

            Simulation::Link & link = found->second;
            link.frame = sim.frame;

            const auto same_values = [] (const Joint & a, const Joint & b)
            {
                return a.has_limits == b.has_limits && a.min == b.min && a.max == b.max && a.motor_speed == b.motor_speed && a.motor_force == b.motor_force
                    && a.stiffness == b.stiffness && a.damping == b.damping && a.break_force == b.break_force;
            };

            if (!is_new && same_values (link.joint, joint)) return;

            link.joint = joint;
            body->activate (true);

            link.constraint->setBreakingImpulseThreshold (joint.break_force > 0.f ? joint.break_force * fixed_step : SIMD_INFINITY);

            if (joint.type == Joint_Type::ball) return;                     // it has nothing else

            auto & constraint = static_cast< btGeneric6DofSpring2Constraint & >(*link.constraint);

            const auto lock = [&] (int index) { constraint.setLimit (index, 0.f, 0.f); };
            const auto free = [&] (int index) { constraint.setLimit (index, 1.f, -1.f); };

            // 0 to 2: moving along X, Y and Z. 3 to 5: turning around them.

            for (int i = 0; i < 6; ++i) lock (i);

            if (joint.type == Joint_Type::spring)
            {
                for (int i = 0; i < 6; ++i) free (i);

                for (int i = 0; i < 3; ++i)
                {
                    constraint.enableSpring        (i, true);
                    constraint.setStiffness        (i, joint.stiffness);
                    constraint.setDamping          (i, joint.damping);
                    constraint.setEquilibriumPoint (i, 0.f);
                }
            }

            if (joint.type == Joint_Type::hinge || joint.type == Joint_Type::slider)
            {
                const bool  turns = joint.type == Joint_Type::hinge;
                const int   index = turns ? 3 : 0;
                const float unit  = turns ? glm::radians (1.f) : 1.f;

                if (joint.has_limits) constraint.setLimit (index, std::min (joint.min, joint.max) * unit, std::max (joint.min, joint.max) * unit);
                else                  free (index);

                constraint.enableMotor       (index, joint.motor_force > 0.f);
                constraint.setTargetVelocity (index, -joint.motor_speed * unit);
                constraint.setMaxMotorForce  (index, joint.motor_force);
            }
        });

        for (auto iterator = sim.links.begin (); iterator != sim.links.end (); )
        {
            const auto current = iterator++;

            if (current->second.frame == sim.frame) continue;

            if (btRigidBody * body = sim.find (current->first)) body->activate (true);
            sim.remove (current);
        }
    }

    void Physics_System::remove_broken ()
    {
        for (auto iterator = simulation->links.begin (); iterator != simulation->links.end (); )
        {
            const auto current = iterator++;

            if (current->second.constraint->isEnabled ()) continue;

            const Entity entity = current->first;

            events.publish (Joint_Broken{ entity, current->second.joint.other });

            registry.remove< Joint >(entity);
            simulation->remove (current);
        }
    }

    std::size_t Physics_System::get_joint_count () const { return simulation ? simulation->links.size () : 0; }

    // ------------------------------------------------------------------------
    // What scripts ask for

    void Physics_System::push         (Entity body, const glm::vec3 & impulse, std::optional< glm::vec3 > point) { requests.push_back ({ Request::Kind::push,     body, impulse,  point }); }
    void Physics_System::set_velocity (Entity body, const glm::vec3 & velocity)                                  { requests.push_back ({ Request::Kind::velocity, body, velocity, {} }); }
    void Physics_System::set_turn     (Entity body, const glm::vec3 & turn)                                      { requests.push_back ({ Request::Kind::turn,     body, turn,     {} }); }

    void Physics_System::apply_requests ()
    {
        for (const Request & request : requests)
        {
            btRigidBody * body = simulation->find (request.entity);

            if (!body || role_of (*body) != Role::simulated) continue;

            const btVector3 value = to_bullet (request.value);

            body->activate (true);

            switch (request.kind)
            {
                case Request::Kind::push:     body->applyImpulse       (value, request.point ? to_bullet (*request.point) - body->getWorldTransform ().getOrigin () : btVector3(0, 0, 0)); break;
                case Request::Kind::velocity: body->setLinearVelocity  (value); break;
                case Request::Kind::turn:     body->setAngularVelocity (value); break;
            }
        }

        requests.clear ();
    }

    glm::vec3 Physics_System::get_velocity (Entity entity) const
    {
        const btRigidBody * body = simulation ? simulation->find (entity) : nullptr;
        return body ? to_glm (body->getLinearVelocity ()) : glm::vec3(0.f);
    }

    glm::vec3 Physics_System::get_turn (Entity entity) const
    {
        const btRigidBody * body = simulation ? simulation->find (entity) : nullptr;
        return body ? to_glm (body->getAngularVelocity ()) : glm::vec3(0.f);
    }

    // ------------------------------------------------------------------------
    // Queries

    namespace
    {

        bool passes (const btBroadphaseProxy * proxy, const Query_Filter & filter)
        {
            const auto & object = *static_cast< const btCollisionObject * >(proxy->m_clientObject);
            const Role   role   = role_of (object);

            if (entity_of (object) == filter.ignored)                                            return false;
            if (filter.only_static && role != Role::fixed && role != Role::moving)               return false;

            return (filter.layers >> std::clamp (layer_of (object), 0, Collision_Layers::count - 1)) & 1;
        }

        /// Adds a filter to one of the ways Bullet has to give back results.
        template< typename Base >
        struct Filtered : Base
        {
            const Query_Filter & filter;

            template< typename... Arguments >
            explicit Filtered (const Query_Filter & given_filter, Arguments && ... arguments) : Base(std::forward< Arguments >(arguments)...), filter(given_filter) {}

            bool needsCollision (btBroadphaseProxy * proxy) const override { return passes (proxy, filter); }
        };

        struct Overlaps : btCollisionWorld::ContactResultCallback
        {
            const btCollisionObject * self = nullptr;
            std::vector< Entity >     found;

            btScalar addSingleResult (btManifoldPoint & contact, const btCollisionObjectWrapper * first, int, int, const btCollisionObjectWrapper * second, int, int) override
            {
                const btCollisionObject * other = first->getCollisionObject () == self ? second->getCollisionObject () : first->getCollisionObject ();
                if (contact.getDistance () <= 0.f) found.push_back (entity_of (*other));
                return 0;
            }
        };

        std::unique_ptr< btConvexShape > make_query_shape (const Query_Shape & shape)
        {
            switch (shape.kind)
            {
                case Query_Shape::Kind::sphere:  return std::make_unique< btSphereShape  >(shape.radius);
                case Query_Shape::Kind::capsule: return std::make_unique< btCapsuleShape >(shape.radius, std::max (shape.height - shape.radius * 2.f, 0.f));
                default:                         return std::make_unique< btBoxShape     >(to_bullet (clamp_half (shape.half)));
            }
        }

    }

    void Physics_System::prepare_query ()
    {
        // The world stays for a while: who asks once usually asks again in the next frame.
        constexpr int patience = 120;

        frames_with_queries = patience;

        if (simulation) return;

        // A script can ask before anything has been placed.
        transforms.update ();

        simulation = std::make_unique< Simulation >();
        mirror_colliders ();
    }

    std::optional< Ray_Hit > Physics_System::raycast (const Ray & ray, float max_distance, const Query_Filter & filter)
    {
        prepare_query ();

        const btVector3 from = to_bullet (ray.origin), to = to_bullet (ray.at (max_distance));

        Filtered< btCollisionWorld::ClosestRayResultCallback > result (filter, from, to);
        simulation->world.rayTest (from, to, result);

        if (!result.hasHit ()) return std::nullopt;

        return Ray_Hit{ entity_of (*result.m_collisionObject), max_distance * float(result.m_closestHitFraction), to_glm (result.m_hitPointWorld), glm::normalize (to_glm (result.m_hitNormalWorld)) };
    }

    std::optional< Ray_Hit > Physics_System::sweep (const Query_Shape & shape, const Ray & ray, float max_distance, const Query_Filter & filter, const glm::quat & rotation)
    {
        prepare_query ();

        const auto        solid = make_query_shape (shape);
        const btTransform from (to_bullet (rotation), to_bullet (ray.origin)), to (to_bullet (rotation), to_bullet (ray.at (max_distance)));

        Filtered< btCollisionWorld::ClosestConvexResultCallback > result (filter, from.getOrigin (), to.getOrigin ());
        simulation->world.convexSweepTest (solid.get (), from, to, result);

        if (!result.hasHit ()) return std::nullopt;

        return Ray_Hit{ entity_of (*result.m_hitCollisionObject), max_distance * float(result.m_closestHitFraction), to_glm (result.m_hitPointWorld), glm::normalize (to_glm (result.m_hitNormalWorld)) };
    }

    std::vector< Entity > Physics_System::overlap (const Query_Shape & shape, const glm::vec3 & center, const Query_Filter & filter, const glm::quat & rotation)
    {
        prepare_query ();

        const auto        solid = make_query_shape (shape);
        btCollisionObject object;
        object.setCollisionShape (solid.get ());
        object.setWorldTransform (btTransform(to_bullet (rotation), to_bullet (center)));

        Filtered< Overlaps > result (filter);
        result.self = &object;
        simulation->world.contactTest (&object, result);

        std::ranges::sort (result.found);
        result.found.erase (std::unique (result.found.begin (), result.found.end ()), result.found.end ());

        return result.found;
    }

}
