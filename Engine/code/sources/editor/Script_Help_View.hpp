// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "scripting/Script_Help.hpp"

#include <string>

namespace engine
{

    /// The window with what scripts can use: by groups or searched, with examples to copy.
    class Script_Help_View
    {
        Script_Help::Group group = Script_Help::Group::callbacks;

        char search[64] {};
        bool shows   = false;
        bool focused = false;                       // asked to come to the front

    public:

        void open () { shows = focused = true; }
        void draw ();

    private:

        void draw_header  ();
        void draw_groups  ();
        void draw_entries ();
    };

}
