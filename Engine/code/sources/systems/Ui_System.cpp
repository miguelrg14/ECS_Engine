// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "systems/Ui_System.hpp"

#include "audio/Audio.hpp"
#include "components/Transform.hpp"
#include "components/Ui_Components.hpp"
#include "core/Input.hpp"
#include "events/Event_Bus.hpp"
#include "events/Ui_Events.hpp"
#include "renderer/Gpu_Timer.hpp"
#include "renderer/Renderer.hpp"
#include "systems/Render_System.hpp"

#include <algorithm>
#include <cmath>
#include <ranges>

namespace engine
{

    namespace
    {

        constexpr float first_repeat = 0.40f;       // seconds with a direction held until the focus moves again
        constexpr float next_repeat  = 0.12f;
        constexpr float menu_wait    = 0.25f;       // the last press of the game is not for the menu that has just appeared
        constexpr float bar_step     = 0.05f;

    }

    Ui_System::Ui_System (Registry & given_registry, Input & given_input, Event_Bus & given_events, Audio * given_audio)
    :
        System ("Ui_System", Priority::ui, given_registry),
        input  (given_input ),
        events (given_events),
        audio  (given_audio )
    {
        set_simulation (true);
    }

    void Ui_System::attach (Render_System & render_system, Renderer & renderer)
    {
        render_system.add_screen_pass ([this, &renderer] (const Render_System::Output & output)
        {
            const Gpu_Scope scope (renderer.get_gpu_timer (), "Interface");

            const glm::mat4 view_projection = renderer.get_frame ().projection * renderer.get_frame ().view;

            if (visible) lay_out (glm::vec2(output.width, output.height), &view_projection);
            else         screen = {};

            drawing.set_jobs (get_jobs ());
            drawing.draw     (registry, screen, output.framebuffer, output.width, output.height);
        });
    }

    void Ui_System::execute (float delta_time)
    {
        // What the player sees is the last frame. Something may have been destroyed since then.
        std::erase_if (screen.items, [this] (const Ui_Item & item) { return !registry.valid (item.entity) || !registry.has< Ui_Element >(item.entity); });

        if (!registry.has< Ui_Canvas >(screen.menu)) screen.menu = null_entity;

        menu_time = screen.menu == menu ? menu_time + delta_time : 0.f;
        menu      = screen.menu;

        input.set_menu_open (menu != null_entity);

        // The mouse.

        const Ui_Rect   where = area ? area () : Ui_Rect{};
        const glm::vec2 mouse = glm::vec2(input.get_mouse_position ()) - where.position;
        const bool      moved = mouse != last_mouse;

        last_mouse = mouse;

        bool on_ui = false;

        hovered = input.is_mouse_hidden () ? null_entity : find_under (mouse, on_ui);

        input.set_mouse_on_ui (on_ui);

        if (input.was_mouse_pressed (Mouse_Button::left)) pressed = hovered;

        if (!registry.has< Ui_Button >(pressed)) pressed = null_entity;

        if (const Ui_Item * item = screen.find (pressed); item && registry.has< Ui_Bar >(pressed))
        {
            const Ui_Bar  & bar    = registry.get< Ui_Bar >(pressed);
            const Ui_Rect   inside = item->rect.grown (glm::vec2(-bar.padding * item->scale));
            const glm::vec2 place  = (mouse - inside.position) / glm::max (inside.size, glm::vec2(1.f));

            set_value (pressed, bar.vertical ? 1.f - place.y : place.x);
        }

        if (!input.is_mouse_down (Mouse_Button::left))
        {
            if (pressed != null_entity && pressed == hovered && input.was_mouse_released (Mouse_Button::left)) click (pressed);

            pressed = null_entity;
        }

        // The keyboard and the gamepad.

        if (menu == null_entity) focused = null_entity;
        else
        {
            if (hovered != null_entity && moved) focused = hovered;

            const Ui_Item * current = screen.find (focused);

            if (!current || !is_option (*current))
            {
                const auto first = std::ranges::find_if (screen.items, [this] (const Ui_Item & item) { return is_option (item); });

                focused = first != screen.items.end () ? first->entity : null_entity;
            }

            if (focused != null_entity && menu_time > menu_wait)
            {
                move_focus (delta_time);

                const bool chosen = input.was_key_pressed (SDL_SCANCODE_RETURN) || input.was_key_pressed (SDL_SCANCODE_KP_ENTER)
                                 || input.was_key_pressed (SDL_SCANCODE_SPACE)  || input.was_pad_pressed (SDL_CONTROLLER_BUTTON_A);

                if (chosen) { registry.get< Ui_Button >(focused).press = 1.f; click (focused); }
            }
        }

        animate (delta_time);
    }

    bool Ui_System::is_option (const Ui_Item & item) const
    {
        const Ui_Button * button = registry.try_get< Ui_Button >(item.entity);

        return button && button->enabled && (menu == null_entity || item.canvas == menu);
    }

    Entity Ui_System::find_under (const glm::vec2 & point, bool & on_ui) const
    {
        // The last ones are on top. The first thing that can be seen there stops the mouse.

        for (const Ui_Item & item : std::views::reverse (screen.items))
        {
            if (menu != null_entity && item.canvas != menu) continue;

            const bool solid = registry.has< Ui_Button >(item.entity) || registry.has< Ui_Image >(item.entity) || registry.has< Ui_Bar >(item.entity);

            if (!solid || !item.rect.contains (point)) continue;

            on_ui = true;

            // The icon of a button is part of the button.

            Entity entity = item.entity;

            for (int depth = 0; depth < 32 && registry.has< Ui_Element >(entity); ++depth)
            {
                if (const Ui_Item * owner = screen.find (entity); owner && registry.has< Ui_Button >(entity)) return is_option (*owner) ? entity : null_entity;

                entity = registry.get< Transform >(entity).parent;
            }

            return null_entity;
        }

        on_ui = menu != null_entity;
        return null_entity;
    }

    glm::vec2 Ui_System::read_direction () const
    {
        const auto held = [this] (Key key, Pad_Button button) { return input.is_key_down (key) || input.is_pad_down (button) ? 1.f : 0.f; };

        glm::vec2 way (held (SDL_SCANCODE_RIGHT, SDL_CONTROLLER_BUTTON_DPAD_RIGHT) - held (SDL_SCANCODE_LEFT, SDL_CONTROLLER_BUTTON_DPAD_LEFT),
                       held (SDL_SCANCODE_DOWN,  SDL_CONTROLLER_BUTTON_DPAD_DOWN ) - held (SDL_SCANCODE_UP,   SDL_CONTROLLER_BUTTON_DPAD_UP  ));

        const glm::vec2 stick = input.get_stick (Stick::left);

        if (std::abs (stick.x) > 0.5f) way.x = std::copysign (1.f,  stick.x);
        if (std::abs (stick.y) > 0.5f) way.y = std::copysign (1.f, -stick.y);

        if (way.y != 0.f) way.x = 0.f;                                  // one step at a time

        return way;
    }

    void Ui_System::move_focus (float delta_time)
    {
        const glm::vec2 now = read_direction ();

        if (now != direction) { direction = now; repeat_time = 0.f; }
        else if (now == glm::vec2(0.f) || (repeat_time -= delta_time) > 0.f) return;

        if (now == glm::vec2(0.f)) return;

        repeat_time += repeat_time == 0.f ? first_repeat : next_repeat;

        const Ui_Item * current = screen.find (focused);

        if (!current) return;

        if (const Ui_Bar * bar = registry.try_get< Ui_Bar >(focused); bar && (bar->vertical ? now.y : now.x) != 0.f)
        {
            set_value (focused, bar->value + bar_step * (bar->vertical ? -now.y : now.x));
            return;
        }

        std::vector< Ui_Item > options;
        std::ranges::copy_if (screen.items, std::back_inserter (options), [this] (const Ui_Item & item) { return is_option (item); });

        if (const Entity next = find_neighbour (options, *current, now); next != null_entity) focused = next;
    }

    void Ui_System::click (Entity entity)
    {
        const Ui_Button & button = registry.get< Ui_Button >(entity);

        if (button.sound && audio)   audio->play (button.sound);
        if (!button.action.empty ()) input.press (button.action);

        events.publish (Ui_Clicked{ entity, button.action });
    }

    void Ui_System::set_value (Entity entity, float value)
    {
        Ui_Bar & bar = registry.get< Ui_Bar >(entity);

        value = std::clamp (value, 0.f, 1.f);

        if (value == bar.value) return;

        bar.value = value;
        events.publish (Ui_Changed{ entity, value });
    }

    void Ui_System::animate (float delta_time)
    {
        const float part = 1.f - std::exp (-delta_time * 18.f);

        registry.view< Ui_Button >().each ([&] (Entity entity, Ui_Button & button)
        {
            button.hover  += ((entity == hovered || entity == focused ? 1.f : 0.f) - button.hover) * part;
            button.press  += ((entity == pressed ? 1.f : 0.f) - button.press) * part;
            button.focused = entity == focused;
        });
    }

}
