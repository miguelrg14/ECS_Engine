// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "System.hpp"
#include "ui/Ui_Layout.hpp"
#include "ui/Ui_Renderer.hpp"

#include <functional>

#include <glm/vec2.hpp>

namespace engine
{

    class Audio;
    class Event_Bus;
    class Input;
    class Renderer;
    class Render_System;

    /// The interface of the game. At the start of the frame it finds what the player does with it
    /// (mouse, or keyboard and gamepad in a menu), and once the scene is drawn it is drawn on top.
    class Ui_System final : public System
    {
        Input     & input;
        Event_Bus & events;
        Audio     * audio;                          // null in the unit tests

        Ui_Renderer                 drawing;
        Ui_Screen                   screen;         // the last one that was drawn: the one the player sees
        std::function< Ui_Rect () > area;

        bool      visible     = true;
        Entity    revealed    = null_entity;
        Entity    hovered     = null_entity;
        Entity    pressed     = null_entity;
        Entity    focused     = null_entity;
        Entity    menu        = null_entity;
        float     menu_time   = 0.f;                // since the menu appeared
        glm::vec2 direction   { 0.f };              // of the keys that are down
        float     repeat_time = 0.f;
        glm::vec2 last_mouse  { 0.f };

    public:

        Ui_System (Registry & registry, Input & input, Event_Bus & events, Audio * audio = nullptr);

        void execute (float delta_time) override;

    public:

        /// Draws over what Render_System leaves on the screen.
        void attach (Render_System & render_system, Renderer & renderer);

        /// Where the scene is inside the window, to know what is under the mouse.
        void set_area (std::function< Ui_Rect () > new_area) { area = std::move(new_area); }

        /// Places every element, without drawing.
        void lay_out  (const glm::vec2 & size, const glm::mat4 * view_projection = nullptr) { screen = lay_out_ui (registry, size, view_projection, revealed); }

        /// Of the last frame.
        const Ui_Screen   & get_screen  () const { return screen;  }
        const Ui_Renderer & get_drawing () const { return drawing; }

        /// Hidden to see the scene that is under it, in the editor.
        bool & get_visible () { return visible; }

        /// An element that is seen even if it is hidden, or null_entity.
        void   reveal      (Entity entity) { revealed = entity; }

    private:

        glm::vec2 read_direction  () const;
        Entity    find_under      (const glm::vec2 & point, bool & on_ui) const;
        bool      is_option       (const Ui_Item & item) const;

        void move_focus (float delta_time);
        void click      (Entity button);
        void set_value  (Entity bar, float value);
        void animate    (float delta_time);
    };

}
