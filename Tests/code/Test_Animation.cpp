// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Test_Framework.hpp"

#include <animation/Skeleton.hpp>
#include <components/Animator.hpp>
#include <systems/Animation_System.hpp>

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>

using namespace engine;

namespace
{

    bool near (const glm::vec3 & a, const glm::vec3 & b) { return glm::distance (a, b) < 1e-4f; }

    /// An arm along X: shoulder at the origin and elbow one unit away.
    Skeleton make_arm ()
    {
        Skeleton arm;
        arm.parents      = { -1, 0 };
        arm.rest         = { Joint_Pose{}, Joint_Pose{ glm::vec3(1.f, 0.f, 0.f) } };
        arm.joints       = { 0, 1 };
        arm.inverse_bind = { glm::mat4(1.f), glm::translate (glm::mat4(1.f), glm::vec3(-1.f, 0.f, 0.f)) };
        return arm;
    }

    /// The elbow bends 90 degrees around Z in one second.
    Animation_Clip make_bend (const char * name, float degrees)
    {
        const glm::quat end = glm::angleAxis (glm::radians (degrees), glm::vec3(0.f, 0.f, 1.f));

        return { name, 1.f, { { 1, Animation_Clip::Target::rotation, false, { 0.f, 1.f }, { { 0.f, 0.f, 0.f, 1.f }, { end.x, end.y, end.z, end.w } } } } };
    }

    glm::vec3 hand (const std::vector< glm::mat4 > & bones) { return glm::vec3(bones[1] * glm::vec4(2.f, 0.f, 0.f, 1.f)); }

}

TEST (bones_do_nothing_in_the_rest_pose)
{
    const Skeleton arm = make_arm ();
    std::vector< glm::mat4 > bones;

    compute_bones (arm, arm.rest, bones);

    CHECK (near (hand (bones), { 2.f, 0.f, 0.f }));
}

TEST (bones_follow_the_animation_and_the_parent)
{
    const Skeleton arm = make_arm ();
    Pose pose = arm.rest;
    std::vector< glm::mat4 > bones;

    sample (make_bend ("bend", 90.f), 1.f, pose);
    compute_bones (arm, pose, bones);
    CHECK (near (hand (bones), { 1.f, 1.f, 0.f }));

    // The shoulder turns too: it takes the forearm with it.
    pose[0].rotation = glm::angleAxis (glm::radians (90.f), glm::vec3(0.f, 0.f, 1.f));
    compute_bones (arm, pose, bones);
    CHECK (near (hand (bones), { -1.f, 1.f, 0.f }));
}

TEST (sample_interpolates_and_holds_the_ends)
{
    const Animation_Clip slide { "slide", 2.f, { { 0, Animation_Clip::Target::position, false, { 1.f, 2.f }, { glm::vec4(0.f), glm::vec4(4.f, 0.f, 0.f, 0.f) } } } };
    Pose pose (1);

    sample (slide, 0.0f, pose); CHECK (std::abs (pose[0].position.x)       < 1e-5f);
    sample (slide, 1.5f, pose); CHECK (std::abs (pose[0].position.x - 2.f) < 1e-5f);
    sample (slide, 9.0f, pose); CHECK (std::abs (pose[0].position.x - 4.f) < 1e-5f);

    Animation_Clip jump = slide;
    jump.tracks[0].step = true;
    sample (jump, 1.9f, pose); CHECK (std::abs (pose[0].position.x) < 1e-5f);
}

TEST (animator_fades_between_clips_and_repeats)
{
    Animator animator;
    animator.model           = std::make_shared< Model >();
    animator.model->skeleton = make_arm ();
    animator.model->clips    = { make_bend ("up", 90.f), make_bend ("down", -90.f) };
    animator.clip            = "up";
    animator.fade_seconds    = 0.5f;

    Animation_System::update (animator, 0.75f);
    CHECK (animator.fade == 1.f);                       // nothing to fade from
    CHECK (hand (animator.bones).y > 0.5f);

    Animation_System::update (animator, 0.5f);
    CHECK (std::abs (animator.time - 0.25f) < 1e-4f);   // 1.25 seconds of a clip of one

    animator.clip = "down";
    Animation_System::update (animator, 0.25f);
    CHECK (std::abs (animator.fade - 0.5f) < 1e-4f);

    Animation_System::update (animator, 0.5f);
    CHECK (animator.fade == 1.f);
    CHECK (hand (animator.bones).y < -0.5f);
}
