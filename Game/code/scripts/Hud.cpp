// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Hud.hpp"

#include "../Game_Components.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace engine;

void Hud::on_update (float )
{
    const Game_State * state = registry ().try_get< Game_State >(game);

    if (!state) return;

    constexpr glm::vec3 white { 1.f }, red { 1.f, 0.42f, 0.36f }, green { 0.55f, 1.f, 0.62f };

    const float left = std::max (state->time_limit - state->elapsed, 0.f);

    write (orbs, std::to_string (state->collected) + " / " + std::to_string (state->total), white);
    write (time, std::to_string (int(std::ceil (left))), left < 15.f ? red : white);

    if (Ui_Bar * bar = registry ().try_get< Ui_Bar >(time_bar)) bar->value = left / std::max (state->time_limit, 1.f);

    if (Ui_Element * element = registry ().try_get< Ui_Element >(message)) element->visible = state->round == Round::playing && state->invulnerable > 0.f;

    write (hint, input ().has_gamepad () ? "Left stick  move     A  jump     X  run     Right stick  look around     Start  restart"
                                         : "WASD  move     Space  jump     Shift  run     Right mouse  look around     R  restart", white);

    Ui_Canvas * end = registry ().try_get< Ui_Canvas >(result);

    if (!end) return;

    end->visible = state->round != Round::playing;

    if (!end->visible) return;

    char text[64];

    if (state->round == Round::won) std::snprintf (text, sizeof(text), "%d orbs in %.1f seconds", state->total, double(state->elapsed));
    else                            std::snprintf (text, sizeof(text), "%d of %d orbs", state->collected, state->total);

    write (title,  state->round == Round::won ? "You did it!" : "Time is up", state->round == Round::won ? green : red);
    write (detail, text, white);
}

void Hud::write (Entity text, const std::string & value, const glm::vec3 & color) const
{
    Ui_Text * component = registry ().try_get< Ui_Text >(text);

    if (!component) return;

    component->text  = value;
    component->color = color;
}
