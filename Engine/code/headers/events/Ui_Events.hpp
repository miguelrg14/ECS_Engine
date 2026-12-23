// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "ecs/Entity.hpp"

#include <string>

namespace engine
{

    // Published by Ui_System and delivered by Event_System in the same frame.

    /// A Ui_Button was clicked, or chosen with the keyboard or the gamepad.
    struct Ui_Clicked
    {
        Entity      button;
        std::string action;                         // the one of the button
    };

    /// The player moved a Ui_Bar.
    struct Ui_Changed
    {
        Entity bar;
        float  value;
    };

}
