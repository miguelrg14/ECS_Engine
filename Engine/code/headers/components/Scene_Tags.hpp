// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <string>

namespace engine
{

    /// Created while playing (a bullet, a coin): not saved with the scene, nor its children.
    struct Transient { };

    /// The entity is the root of a copy of a prefab. The scene file stores the path and only
    /// the fields that differ from it, so editing the prefab updates every copy.
    struct Prefab_Instance
    {
        std::string path;           // relative to the assets folder: "prefabs/drone.json"
    };

}
