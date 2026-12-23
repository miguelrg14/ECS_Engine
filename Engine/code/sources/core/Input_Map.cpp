// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "core/Input_Map.hpp"

#include <algorithm>
#include <array>

namespace engine
{

    namespace
    {

        constexpr std::array< std::string_view, 5 > device_names  { "key", "mouse", "pad", "stick", "trigger" };
        constexpr std::array< std::string_view, 3 > mouse_buttons { "left", "middle", "right" };         // SDL counts them from 1
        constexpr std::array< std::string_view, 2 > sides         { "left", "right" };

        template< std::size_t N >
        int find_name (const std::array< std::string_view, N > & names, std::string_view name)
        {
            const auto found = std::find (names.begin (), names.end (), name);

            return found == names.end () ? -1 : int(found - names.begin ());
        }

    }

    std::optional< Binding > Binding::from_text (std::string_view text)
    {
        const std::size_t colon = text.find (':');

        if (colon == std::string_view::npos) return {};

        const int         device = find_name (device_names, text.substr (0, colon));
        const std::string name (text.substr (colon + 1));

        int code = -1;

        switch (device)
        {
            case int(Device::key):
            {
                const SDL_Scancode key = SDL_GetScancodeFromName (name.c_str ());
                if (key != SDL_SCANCODE_UNKNOWN) code = key;
                break;
            }
            case int(Device::mouse):
            {
                const int button = find_name (mouse_buttons, name);
                if (button >= 0) code = button + 1;
                break;
            }
            case int(Device::pad):     code = SDL_GameControllerGetButtonFromString (name.c_str ()); break;
            case int(Device::stick):
            case int(Device::trigger): code = find_name (sides, name); break;
        }

        if (code < 0) return {};

        return Binding{ Device(device), code };
    }

    std::string Binding::to_text () const
    {
        std::string text (device_names[std::size_t(device)]);
        text += ':';

        switch (device)
        {
            case Device::key:     text += SDL_GetScancodeName (SDL_Scancode(code)); break;
            case Device::mouse:   text += mouse_buttons[std::size_t(code - 1)];     break;
            case Device::pad:     text += SDL_GameControllerGetStringForButton (SDL_GameControllerButton(code)); break;
            case Device::stick:
            case Device::trigger: text += sides[std::size_t(code)]; break;
        }

        return text;
    }

    std::string Binding::to_label () const
    {
        const std::string text = to_text (), name = text.substr (text.find (':') + 1);

        switch (device)
        {
            case Device::key:     return name;
            case Device::mouse:   return "Mouse " + name;
            case Device::pad:     return "Pad " + name;
            case Device::stick:   return name == "left" ? "Left stick"   : "Right stick";
            case Device::trigger: return name == "left" ? "Left trigger" : "Right trigger";
        }

        return name;
    }

    Input_Action & Input_Map::add (std::string_view name, bool is_direction)
    {
        const auto found = std::find_if (actions.begin (), actions.end (), [name] (const Input_Action & action) { return action.name == name; });

        if (found != actions.end ()) return *found;

        Input_Action & action = actions.emplace_back ();
        action.name         = name;
        action.is_direction = is_direction;
        return action;
    }

    const Input_Action * Input_Map::find (std::string_view name) const
    {
        const auto found = std::find_if (actions.begin (), actions.end (), [name] (const Input_Action & action) { return action.name == name; });

        return found == actions.end () ? nullptr : &*found;
    }

    std::vector< std::string > Input_Map::find_conflicts (const Binding & binding, std::string_view except) const
    {
        std::vector< std::string > names;

        for (const Input_Action & action : actions)
        {
            if (action.name == except) continue;

            for (const auto * list : { &action.press, &action.up, &action.down, &action.left, &action.right, &action.sticks })
            {
                if (std::find (list->begin (), list->end (), binding) != list->end ()) { names.push_back (action.name); break; }
            }
        }

        return names;
    }

}
