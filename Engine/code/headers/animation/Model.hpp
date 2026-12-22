// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "Skeleton.hpp"
#include "renderer/Mesh.hpp"
#include "renderer/Texture.hpp"

#include <memory>
#include <string>
#include <vector>

namespace engine
{

    /// What a glTF file brings: one mesh, its texture and, if it moves, its skeleton and clips.
    struct Model
    {
        std::shared_ptr< Mesh    > mesh;
        std::shared_ptr< Texture > texture;         // null when the file has none
        Skeleton                   skeleton;        // empty when the mesh does not deform
        std::vector< Animation_Clip > clips;

        const Animation_Clip * find_clip (const std::string & name) const
        {
            for (const Animation_Clip & clip : clips) if (clip.name == name) return &clip;
            return nullptr;
        }
    };

    /// Loads a .glb or .gltf file. All its meshes become one, with the first texture found.
    /// Throws std::runtime_error if it cannot be read.
    std::shared_ptr< Model > load_gltf (const std::string & path);

}
