// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Player_Controller.hpp"
#include "Camera_Math.hpp"
#include "../Game_Events.hpp"

#include <cmath>

using namespace engine;

void Player_Controller::on_update (float delta_time)
{
    Transform & transform = get< Transform >();
    Character & character = get< Character >();

    const bool has_control = registry ().valid (camera)
                          && registry ().has< Camera_Component >(camera)
                          && registry ().get< Camera_Component >(camera).active
                          && !input ().is_menu_open ();                      // the same keys choose a button

    if (character.is_grounded && !was_grounded) publish (Landed{ entity (), character.landing_speed });

    was_grounded = character.is_grounded;

    // Walking and turning.

    character.velocity.x = character.velocity.z = 0.f;

    const glm::vec3 direction = has_control ? read_direction () : glm::vec3(0.f);

    if (glm::length (direction) > 0.f)
    {
        // With a stick, how far it is pushed is how fast it goes; the keys always push all the way.
        const float push_amount = glm::length (input ().get_direction ("move"));
        const float speed       = (input ().is_down ("run") ? run_speed : walk_speed) * push_amount;

        character.velocity.x = direction.x * speed;
        character.velocity.z = direction.z * speed;

        float target_yaw, unused_pitch;
        camera_math::yaw_pitch_from_direction (direction, target_yaw, unused_pitch);

        const glm::quat target_rotation = camera_math::rotation_from_yaw_pitch (target_yaw, 0.f);

        transform.rotation = glm::slerp (transform.rotation, target_rotation, 1.f - std::exp (-turn_speed * delta_time));
    }

    if (has_control && character.is_grounded && input ().was_pressed ("jump"))
    {
        character.velocity.y = jump_speed;
        was_grounded         = false;

        publish (Jumped{ entity () });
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
