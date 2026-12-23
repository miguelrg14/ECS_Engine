// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "ecs/Entity.hpp"

#include <memory>
#include <string>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

namespace engine
{

    class Font;
    class Texture;

    struct Sound;

    // The interface of the game: entities like any other, whose parent is the one of their
    // Transform (its position is not used). Lengths are in units of the canvas, with y downwards.

    /// The root of a group of elements. Its lengths are the ones of a screen of `reference`
    /// units: on a larger or a smaller screen everything grows or shrinks by the same factor.
    struct Ui_Canvas
    {
        glm::vec2 reference { 1920.f, 1080.f };
        int       order     = 0;                    // the ones with a higher number are drawn on top
        bool      visible   = true;
        bool      menu      = false;                // keyboard and gamepad move through its buttons, and nothing under it is clicked
    };

    /// A rectangle placed in the one of its parent.
    ///
    /// The anchors are points of the parent, from (0, 0), the top left corner, to (1, 1). With both
    /// in the same place, the element keeps its size and its distance to that point. Apart, the
    /// element grows with the parent, and `size` is what is added: (-20, 0) leaves 10 at each side.
    struct Ui_Element
    {
        glm::vec2 anchor_min { 0.5f };
        glm::vec2 anchor_max { 0.5f };
        glm::vec2 pivot      { 0.5f };              // the point of the element that `position` places
        glm::vec2 position   { 0.f  };              // from the anchor
        glm::vec2 size       { 200.f, 60.f };
        float     opacity    = 1.f;                 // of the element and what is inside
        int       order      = 0;                   // among its siblings
        bool      visible    = true;
    };

    /// A texture, or a rectangle of one colour or two. The background of panels and buttons.
    struct Ui_Image
    {
        std::shared_ptr< Texture > texture;

        glm::vec3 color        { 1.f };
        glm::vec3 color_end    { 1.f };             // at the bottom, with `gradient`
        bool      gradient     = false;
        float     opacity      = 1.f;
        float     rounding     = 0.f;               // radius of the corners
        float     border       = 0.f;               // its thickness
        glm::vec3 border_color { 1.f };
        bool      keep_aspect  = false;             // the texture is not stretched
        float     slice        = 0.f;               // pixels of the texture at each side that are not stretched
    };

    struct Ui_Text
    {
        std::string             text  = "Text";     // UTF-8, with line breaks
        std::shared_ptr< Font > font;               // without one, the font of the system

        float     size          = 32.f;
        glm::vec3 color         { 1.f };
        glm::vec2 alignment     { 0.5f };           // (0, 0): top left, (1, 1): bottom right
        bool      wrap          = false;            // lines do not get out of the element
        float     outline       = 0.f;
        glm::vec3 outline_color { 0.f };
    };

    /// Filled from the left, or from the bottom if it is vertical. With a Ui_Button too, the
    /// player moves it: volume, sensitivity...
    struct Ui_Bar
    {
        float     value     = 1.f;                  // 0 to 1
        glm::vec3 color     { 0.35f, 0.85f, 0.45f };
        glm::vec3 color_end { 0.35f, 0.85f, 0.45f };
        float     padding   = 4.f;
        float     rounding  = 8.f;
        bool      vertical  = false;
    };

    /// Something to click. It publishes Ui_Clicked, and it can also do the same as pressing the keys
    /// of an action of the project: `restart` in a button is the same as the key of `restart`.
    struct Ui_Button
    {
        std::string              action;
        std::shared_ptr< Sound > sound;
        bool                     enabled = true;

        // Written by Ui_System.
        float hover   = 0.f;                        // 0 to 1, to draw it lighter and larger
        float press   = 0.f;
        bool  focused = false;
    };

    /// Places its children one after another; their anchors are not used.
    struct Ui_List
    {
        bool  vertical = true;
        bool  stretch  = true;                      // as wide as the list (as high, if it is horizontal)
        bool  fit      = true;                      // the list is as long as what it has
        float spacing  = 12.f;
        float padding  = 16.f;
    };

    /// Keeps an element over something of the world: a name, the health of an enemy.
    struct Ui_Follow
    {
        Entity    target = null_entity;
        glm::vec3 offset { 0.f, 1.f, 0.f };
    };

}
