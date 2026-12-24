// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <string>
#include <vector>

namespace engine
{

    enum class Asset_Type { texture, model, material, prefab, scene, sound, shader, font, script, animation, other };

    /// Something in the assets folder. A material is not a file: its path is its name in the library.
    struct Asset
    {
        std::string path;                       // from the assets folder, with '/'
        Asset_Type  type = Asset_Type::other;

        /// "models/Fox.glb" is "Fox".
        std::string get_name () const;

        bool operator == (const Asset & other) const = default;
    };

    const char * to_text (Asset_Type type);

    /// By its folder and its extension.
    Asset_Type asset_type_of (const std::string & path);

    /// Every file in the folder and the ones inside, sorted by path. Empty if it does not exist.
    std::vector< Asset > list_assets (const std::string & folder);

}
