// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <string>
#include <vector>

#include <glm/gtc/quaternion.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

namespace engine
{

    /// Position of a joint relative to its parent.
    struct Joint_Pose
    {
        glm::vec3 position { 0.f };
        glm::quat rotation { 1.f, 0.f, 0.f, 0.f };
        glm::vec3 scale    { 1.f };
    };

    /// One entry per node of the skeleton.
    using Pose = std::vector< Joint_Pose >;

    struct Skeleton
    {
        std::vector< int >       parents;           // -1 for a root; a parent always comes before its children
        Pose                     rest;              // the pose without any animation
        std::vector< int >       joints;            // node that moves each bone the vertices refer to
        std::vector< glm::mat4 > inverse_bind;      // per bone: from the mesh to the bone, when it was attached
        std::vector< std::string > names;           // of the nodes; can be empty
    };

    /// Movement of the nodes over time. A track holds the keys of one property of one node.
    struct Animation_Clip
    {
        enum class Target { position, rotation, scale };

        struct Track
        {
            int                      node;
            Target                   target;
            bool                     step;          // jumps from key to key instead of interpolating
            std::vector< float >     times;         // seconds, ascending
            std::vector< glm::vec4 > values;        // rotations as x y z w
        };

        std::string          name;
        float                duration = 0.f;
        std::vector< Track > tracks;
    };

    /// The node with that name, or -1.
    int find_node (const Skeleton & skeleton, const std::string & name);

    /// Writes the pose of the clip at that second over `pose`. Nodes without a track stay as they are.
    void sample (const Animation_Clip & clip, float time, Pose & pose);

    /// Takes `pose` towards `other`: 0 leaves it, 1 replaces it.
    void blend (Pose & pose, const Pose & other, float amount);

    /// The same only where the mask is above 0, by that much. An empty mask is everything.
    void blend (Pose & pose, const Pose & other, float amount, const std::vector< float > & mask);

    /// From each node to the model.
    void compute_nodes (const Skeleton & skeleton, const Pose & pose, std::vector< glm::mat4 > & nodes);

    /// The same as compute_bones, from nodes that are already computed.
    void compute_bones_from (const Skeleton & skeleton, const std::vector< glm::mat4 > & nodes, std::vector< glm::mat4 > & bones);

    /// Matrices that take the vertices from the pose they were modelled in to this one, one per bone.
    void compute_bones (const Skeleton & skeleton, const Pose & pose, std::vector< glm::mat4 > & bones);

}
