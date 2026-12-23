// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "ecs/Entity.hpp"

#include <string>

namespace engine
{

    /// Created while playing (a bullet, a coin): not saved with the scene, nor its children.
    struct Transient { };

    // Given by the editor to what is in a hidden or locked folder, while it is stopped. Never saved.
    struct Editor_Hidden { };
    struct Editor_Locked { };

    /// The entity is the root of a copy of a prefab. The scene file stores the path and only
    /// what differs from it, in the root or in any of its parts, so editing the prefab updates every copy.
    struct Prefab_Instance
    {
        std::string path;           // relative to the assets folder: "prefabs/drone.json"
    };

    /// The entity came with a copy of a prefab. It is always under the root of the copy.
    struct Prefab_Part
    {
        Entity      root = null_entity;
        std::string id;             // the one in the file, "3"; "3/2" is the part 2 of a prefab that is the part 3
    };

}
