// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Player_Controller.hpp"
#include "Camera_Math.hpp"
#include "../Game_Events.hpp"

#include <algorithm>
#include <cmath>

using namespace engine;

void Player_Controller::on_update (float delta_time)
{
    Transform & transform = get< Transform >();

    const bool has_control = registry ().valid (camera)
                          && registry ().has< Camera_Component >(camera)
                          && registry ().get< Camera_Component >(camera).active
                          && !input ().is_menu_open ();                      // the same keys choose a button

    // What the collisions of the last frame say about where the player stands.

    const Box_Collider * collider = try_get< Box_Collider >();
    const glm::vec3      push     = collider ? collider->last_push : glm::vec3(0.f);

    const bool supported = transform.position.y <= 0.f || push.y > 0.f;

    if (supported)
    {
        if (!grounded) publish (Landed{ entity (), std::max (-vertical_velocity, 0.f) });

        grounded = true;
        vertical_velocity = std::max (vertical_velocity, 0.f);
    }
    else
    {
        grounded = false;
    }

    if (push.y < 0.f && vertical_velocity > 0.f) vertical_velocity = 0.f;       // hit its head

    // Walking and turning.

    const glm::vec3 direction = has_control ? read_direction () : glm::vec3(0.f);

    if (glm::length (direction) > 0.f)
    {
        // With a stick, how far it is pushed is how fast it goes; the keys always push all the way.
        const float push_amount = glm::length (input ().get_direction ("move"));
        const float speed       = (input ().is_down ("run") ? run_speed : walk_speed) * push_amount;

        transform.position += direction * speed * delta_time;

        float target_yaw, unused_pitch;
        camera_math::yaw_pitch_from_direction (direction, target_yaw, unused_pitch);

        const glm::quat target_rotation = camera_math::rotation_from_yaw_pitch (target_yaw, 0.f);

        transform.rotation = glm::slerp (transform.rotation, target_rotation, 1.f - std::exp (-turn_speed * delta_time));
    }

    // Jumping and falling. Gravity always pulls: on a platform the collision
    // pushes back up every frame, and that push is what tells us we stand on it.

    if (has_control && grounded && input ().was_pressed ("jump"))
    {
        vertical_velocity = jump_speed;
        grounded          = false;

        publish (Jumped{ entity () });
    }

    vertical_velocity    -= gravity * delta_time;
    transform.position.y += vertical_velocity * delta_time;

    if (transform.position.y < 0.f)
    {
        transform.position.y = 0.f;                                         // the floor
    }
}

glm::vec3 Player_Controller::read_direction () const
{
    // The camera's forward, flattened onto the ground.
    glm::vec3 forward = registry ().get< Transform >(camera).get_forward ();
    forward.y = 0.f;

    forward = glm::length (forward) > 0.001f ? glm::normalize (forward) : glm::vec3(0.f, 0.f, -1.f);

    const glm::vec3 right = glm::cross (forward, glm::vec3(0.f, 1.f, 0.f));

    const glm::vec2 move      = input ().get_direction ("move");
    const glm::vec3 direction = right * move.x + forward * move.y;

    return glm::length (direction) > 0.f ? glm::normalize (direction) : direction;
}
