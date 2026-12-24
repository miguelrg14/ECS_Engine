// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Companion.hpp"
#include "Camera_Math.hpp"

#include <algorithm>
#include <cmath>

using namespace engine;

void Companion::on_create ()
{
    for (const Entity child : children_of (registry (), entity ())) if (registry ().has< Animator >(child)) body = child;
}

void Companion::on_update (float delta_time)
{
    const Transform * goal = registry ().try_get< Transform >(target);

    if (!goal) return;

    Transform & transform = get< Transform >();

    glm::vec3 to_goal = goal->position - transform.position;
    to_goal.y = 0.f;

    const float distance = glm::length (to_goal);

    const bool was_moving = moving;

    // Starts a bit further than it stops, so it does not hesitate at the limit.
    if      (distance < near_distance)        moving = false;
    else if (distance > near_distance * 1.4f) moving = true;

    const float wanted = !moving ? 0.f : distance > run_distance ? run_speed : walk_speed;

    speed += (wanted - speed) * (1.f - std::exp (-6.f * delta_time));

    if (moving)
    {
        const glm::vec3 direction = to_goal / distance;

        float yaw, unused_pitch;
        camera_math::yaw_pitch_from_direction (direction, yaw, unused_pitch);

        transform.rotation  = glm::slerp (transform.rotation, camera_math::rotation_from_yaw_pitch (yaw, 0.f), 1.f - std::exp (-8.f * delta_time));
        transform.position += transform.rotation * glm::vec3(0.f, 0.f, -1.f) * speed * delta_time;
    }

    transform.position.y = std::max (transform.position.y - 4.f * delta_time, 0.f);

    Animator * const animator = registry ().try_get< Animator >(body);

    if (!animator) return;

    if (animator->graph && !animator->graph->layers.empty ())
    {
        // The graph chooses between resting, walking and running; here, only how fast the steps go.
        animator->player.set (*animator->graph, "speed", speed);
        animator->speed = speed < walk_speed && speed >= 0.3f ? std::max (speed / walk_speed, 0.4f) : 1.f;

        // It has just arrived: it looks around.
        if (was_moving && !moving) animator->player.set (*animator->graph, "look", 1.f);
        return;
    }

    const bool running = speed > (walk_speed + run_speed) * 0.5f;

    animator->clip  = speed < 0.3f ? "Survey" : running ? "Run" : "Walk";
    animator->speed = speed < 0.3f ? 1.f : running ? speed / run_speed * 1.2f : std::max (speed / walk_speed, 0.4f) * 1.3f;
}
