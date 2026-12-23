// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "renderer/Shader.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>

#include <glm/vec3.hpp>

namespace engine
{

    class Mesh;
    class Resource_Manager;
    class Texture;

    struct Material;

    /// Small images of models and materials for the asset browser, drawn with a light of their own.
    class Thumbnails
    {
        struct Picture
        {
            std::uint32_t texture     = 0;
            unsigned      drawn       = 0;          // frame
            bool          provisional = false;      // drawn before its texture was ready
        };

        Resource_Manager & resources;

        Shader                     shader;
        Shader                     copy_shader;
        std::shared_ptr< Mesh    > sphere;
        std::shared_ptr< Texture > white;
        std::uint32_t              framebuffer = 0;
        std::uint32_t              depth       = 0;
        std::uint32_t              empty_vao   = 0;
        unsigned                   frame       = 1;
        bool                       has_loaded  = false;        // a file in this frame

        std::unordered_map< std::string, Picture > models;
        std::unordered_map< std::string, Picture > materials;
        std::unordered_map< std::string, Picture > textures;

    public:

        explicit Thumbnails (Resource_Manager & resources);
       ~Thumbnails ();

        Thumbnails (const Thumbnails & ) = delete;
        Thumbnails & operator = (const Thumbnails & ) = delete;

        void begin_frame ();

        /// OpenGL textures, with the first row at the bottom. The first time, a model is read from
        /// disk: one in each frame, and 0 until it is its turn or if it is not valid.
        std::uint32_t model    (const std::string & path);

        /// Drawn again from time to time: a material can change.
        std::uint32_t material (const std::string & name);

        /// A square copy with the colours of the file: the ones on the card are in linear space, too dark for the screen.
        std::uint32_t texture  (const std::string & path);

    private:

        void draw (Picture & picture, const Mesh & mesh, const Material & material, const glm::vec3 & from);
    };

}
