// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Physics_Shapes.hpp"

#include "components/Box_Collider.hpp"
#include "components/Character.hpp"
#include "components/Mesh_Renderer.hpp"
#include "components/Transform.hpp"

#include <BulletCollision/NarrowPhaseCollision/btGjkEpaPenetrationDepthSolver.h>
#include <BulletCollision/NarrowPhaseCollision/btGjkPairDetector.h>
#include <BulletCollision/NarrowPhaseCollision/btPointCollector.h>

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <algorithm>

namespace engine
{

    namespace
    {

        constexpr float smallest = 0.001f;

        Solid::Kind kind_of (Shape shape)
        {
            switch (shape)
            {
                case Shape::sphere:   return Solid::Kind::sphere;
                case Shape::capsule:  return Solid::Kind::capsule;
                case Shape::cylinder: return Solid::Kind::cylinder;
                case Shape::hull:     return Solid::Kind::hull;
                default:              return Solid::Kind::mesh;
            }
        }

        /// The convex ones, and the box around a mesh.
        std::unique_ptr< btConvexShape > make_simple (const Solid & solid)
        {
            const float radius = std::max (solid.radius, smallest);

            switch (solid.kind)
            {
                case Solid::Kind::box:      return std::make_unique< btBoxShape      >(to_bullet (solid.half));
                case Solid::Kind::sphere:   return std::make_unique< btSphereShape   >(radius);
                case Solid::Kind::capsule:  return std::make_unique< btCapsuleShape  >(radius, std::max (solid.height - radius * 2.f, 0.f));
                case Solid::Kind::cylinder: return std::make_unique< btCylinderShape >(btVector3(radius, std::max (solid.height * 0.5f, smallest), radius));
                default: break;
            }

            const glm::vec3 half = glm::max (solid.geometry->bounds.get_size () * 0.5f * glm::abs (solid.scale), glm::vec3(smallest));

            return std::make_unique< btBoxShape >(to_bullet (half));
        }

        /// Loose triangles have their origin in the one of the mesh, and everything else in its centre.
        btTransform centre_of (const Collider_View & collider)
        {
            if (collider.solid.kind != Solid::Kind::mesh) return collider.pose;

            return collider.pose * btTransform (btQuaternion::getIdentity (), to_bullet (collider.solid.geometry->bounds.get_center () * collider.solid.scale));
        }

    }

    btTransform pose_of (const Oriented_Box & box)
    {
        return btTransform (to_bullet (glm::normalize (glm::quat_cast (box.axes))), to_bullet (box.center));
    }

    bool Solid::is_another_than (const Solid & other) const
    {
        if (kind != other.kind) return true;
        if (kind == Kind::box)  return false;

        // Turning a matrix changes its scale by a rounding error.
        const auto differs = [] (float a, float b) { return std::abs (a - b) > 0.0001f * std::max (std::abs (b), 1.f); };

        return differs (radius, other.radius) || differs (height, other.height) || geometry != other.geometry
            || differs (scale.x, other.scale.x) || differs (scale.y, other.scale.y) || differs (scale.z, other.scale.z);
    }

    std::optional< Collider_View > view_collider (const Registry & registry, Entity entity)
    {
        const Transform * transform = registry.try_get< Transform >(entity);

        if (!transform) return std::nullopt;

        Collider_View view;

        if (const Box_Collider * collider = registry.try_get< Box_Collider >(entity))
        {
            const Oriented_Box box = Collision_System::compute_oriented_box (*transform, *collider);

            view.solid.half   = box.half;
            view.pose         = pose_of (box);
            view.local_center = collider->offset;
            view.is_trigger   = collider->is_trigger;
            view.is_static    = collider->is_static;
            view.layer        = collider->layer;
            return view;
        }

        const Shape_Collider * collider = registry.try_get< Shape_Collider >(entity);

        if (!collider) return std::nullopt;

        Solid & solid = view.solid;

        solid.kind        = kind_of (collider->shape);
        view.local_center = collider->offset;
        view.is_trigger   = collider->is_trigger;
        view.layer        = collider->layer;

        if (solid.kind == Solid::Kind::hull || solid.kind == Solid::Kind::mesh)
        {
            const Mesh          * mesh     = collider->mesh.get ();
            const Mesh_Renderer * renderer = registry.try_get< Mesh_Renderer >(entity);

            if (!mesh && renderer) mesh = renderer->mesh.get ();
            if (!mesh || !mesh->get_geometry () || mesh->get_geometry ()->indices.empty ()) return std::nullopt;

            solid.geometry = mesh->get_geometry ();

            if (solid.kind == Solid::Kind::hull) view.local_center += solid.geometry->bounds.get_center ();
        }

        Box_Collider frame;
        frame.half_extents = glm::vec3(1.f);
        frame.offset       = view.local_center;

        const Oriented_Box box = Collision_System::compute_oriented_box (*transform, frame);        // its half size is the scale

        view.pose    = pose_of (box);
        solid.scale  = box.half;
        solid.radius = collider->radius * (solid.kind == Solid::Kind::sphere ? std::max ({ box.half.x, box.half.y, box.half.z }) : std::max (box.half.x, box.half.z));
        solid.height = collider->height * box.half.y;

        return view;
    }

    std::optional< Collider_View > view_character (const Registry & registry, Entity entity)
    {
        const Transform * transform = registry.try_get< Transform >(entity);
        const Character * character = registry.try_get< Character >(entity);

        if (!transform || !character) return std::nullopt;

        Collider_View view;

        view.solid.kind   = Solid::Kind::capsule;
        view.solid.radius = character->radius;
        view.solid.height = std::max (character->height, character->radius * 2.f);
        view.local_center = { 0.f, view.solid.height * 0.5f, 0.f };
        view.pose         = btTransform (btQuaternion::getIdentity (), to_bullet (transform->position + view.local_center));
        view.is_static    = false;
        view.layer        = character->layer;

        return view;
    }

    std::unique_ptr< btCollisionShape > Shape_Factory::make (const Solid & solid, bool is_simulated)
    {
        if (solid.kind == Solid::Kind::mesh && !is_simulated)
        {
            Triangles & triangles = meshes[solid.geometry.get ()];

            if (!triangles.shape)
            {
                triangles.geometry = solid.geometry;

                const Mesh_Geometry & geometry = *solid.geometry;

                btIndexedMesh part;
                part.m_numTriangles        = int(geometry.indices.size () / 3);
                part.m_triangleIndexBase   = reinterpret_cast< const unsigned char * >(geometry.indices.data ());
                part.m_triangleIndexStride = 3 * sizeof(std::uint32_t);
                part.m_numVertices         = int(geometry.points.size ());
                part.m_vertexBase          = reinterpret_cast< const unsigned char * >(geometry.points.data ());
                part.m_vertexStride        = sizeof(glm::vec3);
                part.m_vertexType          = PHY_FLOAT;

                triangles.array = std::make_unique< btTriangleIndexVertexArray >();
                triangles.array->addIndexedMesh (part, PHY_INTEGER);
                triangles.shape = std::make_unique< btBvhTriangleMeshShape >(triangles.array.get (), true);
            }

            return std::make_unique< btScaledBvhTriangleMeshShape >(triangles.shape.get (), to_bullet (solid.scale));
        }

        if (solid.kind == Solid::Kind::mesh || solid.kind == Solid::Kind::hull)
        {
            const glm::vec3 center = solid.geometry->bounds.get_center ();

            auto hull = std::make_unique< btConvexHullShape >();

            for (const glm::vec3 & point : solid.geometry->points) hull->addPoint (to_bullet ((point - center) * solid.scale), false);

            hull->recalcLocalAabb    ();
            hull->optimizeConvexHull ();                        // only the points of the outside
            return hull;
        }

        return make_simple (solid);
    }

    Aabb box_around (const Collider_View & collider)
    {
        btVector3 low, high;
        make_simple (collider.solid)->getAabb (centre_of (collider), low, high);
        return { to_glm (low), to_glm (high) };
    }

    bool are_overlapping (const Collider_View & a, const Collider_View & b)
    {
        const auto first = make_simple (a.solid), second = make_simple (b.solid);

        btVoronoiSimplexSolver         simplex;
        btGjkEpaPenetrationDepthSolver depth;
        btGjkPairDetector              detector (first.get (), second.get (), &simplex, &depth);

        btGjkPairDetector::ClosestPointInput input;
        input.m_transformA = centre_of (a);
        input.m_transformB = centre_of (b);

        btPointCollector result;
        detector.getClosestPoints (input, result, nullptr);

        return result.m_hasResult && result.m_distance <= 0.f;
    }

}
