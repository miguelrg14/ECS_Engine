// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <SDL.h>
#include <glm/vec2.hpp>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace engine
{

    class Input;

    /// Something that can be pressed or moved, as text: "key:Space", "mouse:left", "pad:a", "stick:left", "trigger:right".
    struct Binding
    {
        enum class Device { key, mouse, pad, stick, trigger };

        Device device = Device::key;
        int    code   = 0;                              // meaning depends on the device

        bool operator == (const Binding & ) const = default;

        /// Empty if the text is not a binding.
        static std::optional< Binding > from_text (std::string_view text);

        std::string to_text  () const;                  // for the file
        std::string to_label () const;                  // for people
    };

    /// What the player can do, whatever they do it with. A button has only `press`; a direction
    /// has four sides, and sticks that give both axes at once.
    struct Input_Action
    {
        std::string            name;
        bool                   is_direction = false;
        std::vector< Binding > press;
        std::vector< Binding > up, down, left, right, sticks;
    };

    /// The actions of a game. Scripts ask for `jump` instead of the space bar, so the keys can
    /// change without touching the code.
    class Input_Map
    {
        std::vector< Input_Action > actions;

    public:

        std::vector< Input_Action >       & get_actions ()       { return actions; }
        const std::vector< Input_Action > & get_actions () const { return actions; }

        void clear () { actions.clear (); }

        /// The action with that name, new if there was none.
        Input_Action & add (std::string_view name, bool is_direction = false);

        /// nullptr if there is none.
        const Input_Action * find (std::string_view name) const;

        /// Other actions that use the same thing, to warn about it.
        std::vector< std::string > find_conflicts (const Binding & binding, std::string_view except) const;
    };

}
