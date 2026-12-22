// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "Shader.hpp"
#include "Texture.hpp"

#include <memory>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

namespace engine
{

    /// How a surface looks: the shader that draws it, its textures and the
    /// physical parameters of its surface. Many meshes can share one material.
    struct Material
    {
        std::shared_ptr< Shader  > shader;
        std::shared_ptr< Texture > albedo;                 // white when null
        std::shared_ptr< Texture > normal_map;             // small relief; flat when null
        std::shared_ptr< Texture > surface_map;            // multiplies roughness and metallic
        std::shared_ptr< Texture > emission_map;           // instead of the colour, for the light of its own

        glm::vec3 color             { 1.f };              // multiplies the texture
        glm::vec2 uv_tiling         { 1.f };              // repeats the texture

        float     normal_strength   = 1.f;                // 0: flat
        float     metallic          = 0.f;                // 0: plastic, wood, stone.  1: bare metal
        float     roughness         = 0.6f;               // 0: mirror.  1: chalk
        float     emission          = 0.f;                // light of its own, times the colour
    };

}
