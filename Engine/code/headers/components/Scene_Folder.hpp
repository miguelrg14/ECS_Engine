// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "ecs/Entity.hpp"

namespace engine
{

    /// The order is the one of Tint: the tone comes from the theme.
    enum class Folder_Color { red, orange, yellow, green, teal, blue, violet, pink };
    enum class Folder_Icon  { folder, tag, cube, light, camera, body, person, layout, sound, particles, script, globe };

    /// A folder of the hierarchy. It has no Transform: it only puts things in order.
    struct Scene_Folder
    {
        Folder_Color color  = Folder_Color::yellow;
        Folder_Icon  icon   = Folder_Icon::folder;
        bool         hidden = false;            // what is inside is not drawn while editing
        bool         locked = false;            // nor chosen with the mouse in the scene
    };

    /// In which folder an object, or another folder, is. Only without a parent: the rest goes with its parent.
    struct In_Folder
    {
        Entity folder = null_entity;
    };

}
