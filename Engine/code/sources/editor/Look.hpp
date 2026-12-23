// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "ecs/Registry.hpp"
#include "editor/Asset_List.hpp"
#include "editor/Icons.hpp"
#include "editor/Theme.hpp"

#include <string>
#include <string_view>

namespace engine
{

    struct Scene_Folder;

    /// The icon and the colour of something, the same in every window.
    struct Look
    {
        Icon icon;
        Tint tint;
    };

    Look look_of (const Scene_Folder & folder);

    /// By the most telling of its components: a light, a camera, something that falls...
    Look look_of (const Registry & registry, Entity entity);

    /// A type of Type_Registry: "Box_Collider".
    Look look_of_component (std::string_view type);

    Look look_of (Asset_Type type);

    /// Scripts have the same icon, and a colour by their name.
    Look look_of_script (std::string_view type);

    /// "walk_speed" and "Walk_Speed" are "Walk speed".
    std::string to_label (std::string_view name);

    /// The name of the entity, or "Entity 12".
    std::string name_of (const Registry & registry, Entity entity);

}
