// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "animation/Skeleton.hpp"

#include <glm/common.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cstddef>

namespace engine
{

    int find_node (const Skeleton & skeleton, const std::string & name)
    {
        const auto found = std::ranges::find (skeleton.names, name);

        return found == skeleton.names.end () ? -1 : int(found - skeleton.names.begin ());
    }

    void sample (const Animation_Clip & clip, float time, Pose & pose)
    {
        for (const Animation_Clip::Track & track : clip.tracks)
        {
            if (track.times.empty () || track.node < 0 || std::size_t(track.node) >= pose.size ()) continue;

            // The keys before and after that moment.
            const std::size_t after  = std::size_t(std::ranges::upper_bound (track.times, time) - track.times.begin ());
            const std::size_t first  = after > 0 ? after - 1 : 0;
            const std::size_t second = std::min (after, track.times.size () - 1);

            const float span   = track.times[second] - track.times[first];
            const float amount = track.step || span <= 0.f ? 0.f : glm::clamp ((time - track.times[first]) / span, 0.f, 1.f);

            const glm::vec4 & a = track.values[first];
            const glm::vec4 & b = track.values[second];

            Joint_Pose & joint = pose[std::size_t(track.node)];

            switch (track.target)
            {
                case Animation_Clip::Target::position: joint.position = glm::mix (glm::vec3(a), glm::vec3(b), amount); break;
                case Animation_Clip::Target::scale:    joint.scale    = glm::mix (glm::vec3(a), glm::vec3(b), amount); break;
                case Animation_Clip::Target::rotation:
                {
                    joint.rotation = glm::normalize (glm::slerp (glm::quat (a.w, a.x, a.y, a.z), glm::quat (b.w, b.x, b.y, b.z), amount));
                    break;
                }
            }
        }
    }

    void blend (Pose & pose, const Pose & other, float amount)
    {
        for (std::size_t i = 0; i < std::min (pose.size (), other.size ()); ++i)
        {
            pose[i].position = glm::mix   (pose[i].position, other[i].position, amount);
            pose[i].scale    = glm::mix   (pose[i].scale,    other[i].scale,    amount);
            pose[i].rotation = glm::slerp (pose[i].rotation, other[i].rotation, amount);
        }
    }

    void blend (Pose & pose, const Pose & other, float amount, const std::vector< float > & mask)
    {
        if (mask.empty ()) { blend (pose, other, amount); return; }

        for (std::size_t i = 0; i < std::min ({ pose.size (), other.size (), mask.size () }); ++i)
        {
            if (mask[i] <= 0.f) continue;

            const float part = amount * mask[i];

            pose[i].position = glm::mix   (pose[i].position, other[i].position, part);
            pose[i].scale    = glm::mix   (pose[i].scale,    other[i].scale,    part);
            pose[i].rotation = glm::slerp (pose[i].rotation, other[i].rotation, part);
        }
    }

    void compute_nodes (const Skeleton & skeleton, const Pose & pose, std::vector< glm::mat4 > & nodes)
    {
        nodes.resize (pose.size ());

        for (std::size_t i = 0; i < pose.size (); ++i)
        {
            const glm::mat4 local = glm::scale (glm::translate (glm::mat4(1.f), pose[i].position) * glm::mat4_cast (pose[i].rotation), pose[i].scale);

            nodes[i] = skeleton.parents[i] >= 0 ? nodes[std::size_t(skeleton.parents[i])] * local : local;
        }
    }

    void compute_bones_from (const Skeleton & skeleton, const std::vector< glm::mat4 > & nodes, std::vector< glm::mat4 > & bones)
    {
        bones.resize (skeleton.joints.size ());

        for (std::size_t i = 0; i < bones.size (); ++i) bones[i] = nodes[std::size_t(skeleton.joints[i])] * skeleton.inverse_bind[i];
    }

    void compute_bones (const Skeleton & skeleton, const Pose & pose, std::vector< glm::mat4 > & bones)
    {
        thread_local std::vector< glm::mat4 > nodes;            // kept to reuse its memory

        compute_nodes      (skeleton, pose, nodes);
        compute_bones_from (skeleton, nodes, bones);
    }

}
