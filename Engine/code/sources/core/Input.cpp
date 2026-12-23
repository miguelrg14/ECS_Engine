// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "core/Input.hpp"
#include "core/Log.hpp"

#include <glm/geometric.hpp>

#include <algorithm>

namespace engine
{

    glm::vec2 apply_dead_zone (glm::vec2 stick, float dead_zone)
    {
        const float length = glm::length (stick);

        if (length <= dead_zone) return glm::vec2(0.f);

        return stick / length * std::min ((length - dead_zone) / (1.f - dead_zone), 1.f);
    }

    glm::vec2 Input::get_stick (Stick stick) const
    {
        return read_stick (stick, false);
    }

    glm::vec2 Input::read_stick (Stick stick, bool before) const
    {
        const auto        & axes = before ? pad_axes_previous : pad_axes;
        const std::size_t   x    = stick == Stick::left ? SDL_CONTROLLER_AXIS_LEFTX : SDL_CONTROLLER_AXIS_RIGHTX;

        // SDL measures y downwards.
        return apply_dead_zone ({ axes[x], -axes[x + 1] }, 0.2f);
    }

    // ------------------------------------------------------------------------
    // Actions

    const Input_Action * Input::find_action (std::string_view name) const
    {
        const Input_Action * action = map ? map->find (name) : nullptr;

        if (!action && std::ranges::find (unknown, name) == unknown.end ())
        {
            // Once for each name: a wrong one would be asked for in every frame.
            unknown.emplace_back (name);
            log_warning ("Input: the project has no action called %s", unknown.back ().c_str ());
        }

        return action;
    }

    bool Input::is_active (const Binding & binding, bool before) const
    {
        const std::size_t code = std::size_t(binding.code);

        switch (binding.device)
        {
            case Binding::Device::key:     return (before ? keys_previous : keys_current)[code];
            case Binding::Device::mouse:   return down (before ? mouse_previous : mouse_current, Mouse_Button(code));
            case Binding::Device::pad:     return (before ? pad_previous : pad_current)[code];
            case Binding::Device::stick:   return glm::length (read_stick (Stick(code), before)) > 0.f;
            case Binding::Device::trigger: return (before ? pad_axes_previous : pad_axes)[SDL_CONTROLLER_AXIS_TRIGGERLEFT + code] > 0.5f;
        }

        return false;
    }

    bool Input::is_active (const Input_Action & action, bool before) const
    {
        if (action.is_direction) return glm::length (get_direction (action, before)) > 0.f;

        return std::ranges::any_of (action.press, [&] (const Binding & binding) { return is_active (binding, before); });
    }

    glm::vec2 Input::get_direction (const Input_Action & action, bool before) const
    {
        const auto side = [&] (const std::vector< Binding > & bindings)
        {
            return std::ranges::any_of (bindings, [&] (const Binding & binding) { return is_active (binding, before); }) ? 1.f : 0.f;
        };

        glm::vec2 direction (side (action.right) - side (action.left), side (action.up) - side (action.down));

        for (const Binding & binding : action.sticks)
        {
            if (binding.device == Binding::Device::stick) direction += read_stick (Stick(binding.code), before);
        }

        // Two keys at once are not faster than one.
        const float length = glm::length (direction);

        return length > 1.f ? direction / length : direction;
    }

    static bool contains (const std::vector< std::string > & actions, std::string_view name)
    {
        return std::ranges::find (actions, name) != actions.end ();
    }

    bool Input::is_down (std::string_view name) const
    {
        const Input_Action * action = find_action (name);

        return action && (is_active (*action, false) || contains (actions_current, name));
    }

    bool Input::was_pressed (std::string_view name) const
    {
        const Input_Action * action = find_action (name);

        return action && ((is_active (*action, false) && !is_active (*action, true)) || contains (actions_current, name));
    }

    bool Input::was_released (std::string_view name) const
    {
        const Input_Action * action = find_action (name);

        return action && ((!is_active (*action, false) && is_active (*action, true)) || contains (actions_previous, name));
    }

    glm::vec2 Input::get_direction (std::string_view name) const
    {
        const Input_Action * action = find_action (name);

        return action ? get_direction (*action, false) : glm::vec2(0.f);
    }

    std::optional< Binding > Input::find_pressed () const
    {
        using Device = Binding::Device;

        const auto pressed = [this] (Device device, int first, int last) -> std::optional< Binding >
        {
            for (int code = first; code < last; ++code)
            {
                const Binding binding { device, code };
                if (is_active (binding, false) && !is_active (binding, true)) return binding;
            }

            return {};
        };

        if (const auto found = pressed (Device::key,     1, SDL_NUM_SCANCODES))         return found;
        if (const auto found = pressed (Device::mouse,   1, 4))                         return found;
        if (const auto found = pressed (Device::pad,     0, SDL_CONTROLLER_BUTTON_MAX)) return found;
        if (const auto found = pressed (Device::trigger, 0, 2))                         return found;
        if (const auto found = pressed (Device::stick,   0, 2))                         return found;

        return {};
    }

}
