// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "Input_Map.hpp"

#include <SDL.h>
#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include <glm/vec2.hpp>

namespace engine
{

    /// Keys are identified by their physical position (scancode), so WASD stays
    /// in the same place on any keyboard layout. Example: Key::SDL_SCANCODE_W.
    using Key = SDL_Scancode;

    enum class Mouse_Button : Uint8
    {
        left   = SDL_BUTTON_LEFT,
        middle = SDL_BUTTON_MIDDLE,
        right  = SDL_BUTTON_RIGHT,
    };

    /// Buttons by position, as on an Xbox pad: `a` is the one at the bottom on any pad.
    using Pad_Button = SDL_GameControllerButton;

    enum class Stick { left, right };

    /// Sticks never rest exactly at the centre: what is inside `dead_zone` counts as nothing,
    /// and the rest is stretched so it still goes from 0 to 1 without a jump.
    glm::vec2 apply_dead_zone (glm::vec2 stick, float dead_zone);

    /// Keyboard, mouse and gamepad state for the current frame. Read-only for the game:
    /// Input_System fills it at the start of every frame.
    ///
    /// - is_*_down:      held this frame.
    /// - was_*_pressed:  went down this frame (true for one frame only).
    /// - was_*_released: went up this frame (true for one frame only).
    class Input
    {
        friend class  Input_System;
    friend struct Input_Tester;             // the unit tests have no keyboard

        std::array< bool, SDL_NUM_SCANCODES > keys_current  {};
        std::array< bool, SDL_NUM_SCANCODES > keys_previous {};

        Uint32     mouse_current  = 0;
        Uint32     mouse_previous = 0;
        glm::ivec2 mouse_position { 0, 0 };
        glm::ivec2 mouse_delta    { 0, 0 };
        float      mouse_wheel    = 0.f;

        std::array< bool,  SDL_CONTROLLER_BUTTON_MAX > pad_current  {};
        std::array< bool,  SDL_CONTROLLER_BUTTON_MAX > pad_previous {};
        std::array< float, SDL_CONTROLLER_AXIS_MAX   > pad_axes     {};
        std::array< float, SDL_CONTROLLER_AXIS_MAX   > pad_axes_previous {};
        bool                                           pad_connected = false;

        bool quit_requested = false;

        // What the interface of the game does, for this frame.
        std::vector< std::string > actions_current;
        std::vector< std::string > actions_previous;
        bool                       menu_open    = false;
        bool                       mouse_on_ui  = false;
        bool                       mouse_hidden = false;

        const Input_Map                   * map = nullptr;
        mutable std::vector< std::string >  unknown;            // actions that were asked for and do not exist

    public:

        // What the player wants to do, with the keys, buttons and sticks that the project gives to
        // each action. This is what a game should use.

        bool      is_down       (std::string_view action) const;
        bool      was_pressed   (std::string_view action) const;
        bool      was_released  (std::string_view action) const;

        /// Of a direction: x to the right and y upwards, with a length of 1 at most.
        glm::vec2 get_direction (std::string_view action) const;

        void              set_map (const Input_Map * new_map) { map = new_map; }
        const Input_Map * get_map () const                    { return map; }

        /// The first thing that has been pressed in this frame, to assign it to an action.
        std::optional< Binding > find_pressed () const;

        // The interface of the game (Ui_System).

        /// As if the player had pressed one of the keys of that action, in this frame.
        void press           (std::string action) { actions_current.push_back (std::move(action)); }

        /// A menu has the keyboard and the gamepad: the player of the game should stay still.
        bool is_menu_open    () const { return menu_open;   }
        void set_menu_open   (bool value) { menu_open = value; }

        /// Over a button or a panel: a click there is not for the world.
        bool is_mouse_on_ui  () const { return mouse_on_ui; }
        void set_mouse_on_ui (bool value) { mouse_on_ui = value; }

        /// Captured by the window: its position means nothing.
        bool is_mouse_hidden () const { return mouse_hidden; }

        // The devices.

        bool is_key_down      (Key key) const { return  keys_current[key]; }
        bool was_key_pressed  (Key key) const { return  keys_current[key] && !keys_previous[key]; }
        bool was_key_released (Key key) const { return !keys_current[key] &&  keys_previous[key]; }

        bool is_mouse_down      (Mouse_Button button) const { return  down (mouse_current, button); }
        bool was_mouse_pressed  (Mouse_Button button) const { return  down (mouse_current, button) && !down (mouse_previous, button); }
        bool was_mouse_released (Mouse_Button button) const { return !down (mouse_current, button) &&  down (mouse_previous, button); }

        /// Position in window pixels, origin at the top-left corner.
        glm::ivec2 get_mouse_position () const { return mouse_position; }

        /// Movement since the previous frame, in pixels.
        glm::ivec2 get_mouse_delta    () const { return mouse_delta;    }

        /// Wheel steps this frame: positive away from the user.
        float      get_mouse_wheel    () const { return mouse_wheel;    }

        // The first gamepad connected. Without one, everything reads as released.

        bool       has_gamepad        () const { return pad_connected; }

        bool       is_pad_down        (Pad_Button button) const { return  pad_current[button]; }
        bool       was_pad_pressed    (Pad_Button button) const { return  pad_current[button] && !pad_previous[button]; }
        bool       was_pad_released   (Pad_Button button) const { return !pad_current[button] &&  pad_previous[button]; }

        /// -1 to 1 on each axis: x to the right, y upwards.
        glm::vec2  get_stick          (Stick stick) const;

        /// 0 to 1.
        float      get_left_trigger   () const { return pad_axes[SDL_CONTROLLER_AXIS_TRIGGERLEFT ]; }
        float      get_right_trigger  () const { return pad_axes[SDL_CONTROLLER_AXIS_TRIGGERRIGHT]; }

        bool       is_quit_requested  () const { return quit_requested; }

    private:

        const Input_Action * find_action (std::string_view name) const;

        bool      is_active     (const Binding & binding, bool before) const;
        bool      is_active     (const Input_Action & action, bool before) const;
        glm::vec2 read_stick    (Stick stick, bool before) const;
        glm::vec2 get_direction (const Input_Action & action, bool before) const;

        static bool down (Uint32 mask, Mouse_Button button)
        {
            return (mask & Uint32(SDL_BUTTON(static_cast< Uint32 >(button)))) != 0;
        }

        /// Turns this frame's state into the previous one before new events arrive.
        void begin_frame ()
        {
            keys_previous  = keys_current;
            mouse_previous = mouse_current;
            pad_previous   = pad_current;
            pad_axes_previous = pad_axes;
            mouse_delta    = { 0, 0 };
            mouse_wheel    = 0.f;

            actions_previous.swap (actions_current);
            actions_current .clear ();
            menu_open = mouse_on_ui = false;
        }
    };

}
