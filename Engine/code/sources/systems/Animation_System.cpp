// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "systems/Animation_System.hpp"

#include "components/Animator.hpp"

#include <algorithm>
#include <cmath>

namespace engine
{

    namespace
    {

        /// Clips repeat: takes the time back to the start when it passes the end.
        float wrap (float time, const Animation_Clip & clip)
        {
            return clip.duration > 0.f ? time - std::floor (time / clip.duration) * clip.duration : 0.f;
        }

    }

    Animation_System::Animation_System (Registry & given_registry)
    :
        System ("Animation_System", Priority::animation, given_registry)
    {
        set_simulation (true);
        writes< Animator >();
    }

    void Animation_System::execute (float delta_time)
    {
        parallel_each< Animator >(4, [delta_time] (Animator & animator) { update (animator, delta_time); });
    }

    void Animation_System::update (Animator & animator, float delta_time)
    {
        if (!animator.model || animator.model->skeleton.joints.empty ()) return;

        const Animation_Clip * wanted = animator.model->find_clip (animator.clip);

        if (wanted != animator.playing)
        {
            animator.previous      = animator.playing;
            animator.previous_time = animator.time;
            animator.playing       = wanted;
            animator.time          = 0.f;
            animator.fade          = animator.previous && animator.fade_seconds > 0.f ? 0.f : 1.f;
        }

        const float step = delta_time * animator.speed;

        Pose pose = animator.model->skeleton.rest;

        if (animator.playing)
        {
            animator.time = wrap (animator.time + step, *animator.playing);
            sample (*animator.playing, animator.time, pose);
        }

        if (animator.fade < 1.f && animator.previous)
        {
            animator.fade          = std::min (animator.fade + delta_time / animator.fade_seconds, 1.f);
            animator.previous_time = wrap (animator.previous_time + step, *animator.previous);

            Pose old = animator.model->skeleton.rest;
            sample (*animator.previous, animator.previous_time, old);
            blend  (pose, old, 1.f - animator.fade);
        }

        compute_bones (animator.model->skeleton, pose, animator.bones);
    }

}
