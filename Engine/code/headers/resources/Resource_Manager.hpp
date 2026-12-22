// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "renderer/Material.hpp"
#include "renderer/Mesh.hpp"
#include "renderer/Shader.hpp"
#include "renderer/Texture.hpp"

#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace engine
{

    /// Loads assets from disk the first time they are asked for and returns the
    /// same object afterwards, so ten entities with one model share one mesh.
    /// Paths are relative to the assets folder next to the executable.
    ///
    /// Scenes refer to assets by the name they have here, which name_of gives back.
    class Resource_Manager
    {
        std::string root;

        std::unordered_map< std::string, std::shared_ptr< Shader  > > shaders;
        std::unordered_map< std::string, std::shared_ptr< Texture > > textures;
        std::unordered_map< std::string, std::shared_ptr< Mesh    > > meshes;
        std::unordered_map< std::string, std::shared_ptr< Material > > materials;

        std::unordered_map< std::string, std::filesystem::file_time_type > file_times;       // of what reload_changed watches

    public:

        explicit Resource_Manager (std::string assets_folder = "assets/");

        /// "lit" loads shaders/lit.vert and shaders/lit.frag.
        std::shared_ptr< Shader  > shader  (const std::string & name);

        /// "textures/wood.png"
        std::shared_ptr< Texture > texture (const std::string & path);

        /// "models/Umbrella.obj", or the built-in "cube" and "plane", one unit in size.
        std::shared_ptr< Mesh    > mesh    (const std::string & path);

        /// Keeps a mesh built in code (a cube, a plane) under a name of its own.
        std::shared_ptr< Mesh    > add_mesh (const std::string & name, std::shared_ptr< Mesh > mesh);

        /// A material of the library, or added with add_material. Throws if there is none.
        std::shared_ptr< Material > material (const std::string & name);

        void add_material   (const std::string & name, std::shared_ptr< Material > material);

        /// The material library is a JSON file: { "wood": { "shader": "lit", "albedo": ... }, ... }.
        void load_materials (const std::string & path);
        void save_materials (const std::string & path) const;

        std::string materials_to_text   () const;
        void        materials_from_text (const std::string & text);

        /// Loads again the shaders and textures whose file changed since the last call. If a
        /// file is not valid (a shader that does not compile) the error is logged and the old one stays.
        void reload_changed ();

        /// The name an asset was loaded with, or an empty string if it is not cached here.
        std::string name_of (const Shader   & shader  ) const;
        std::string name_of (const Texture  & texture ) const;
        std::string name_of (const Mesh     & mesh    ) const;
        std::string name_of (const Material & material) const;

        std::vector< std::string > material_names () const;       // sorted
        std::vector< std::string > mesh_names     () const;
        std::vector< std::string > texture_names  () const;

        /// Releases every cached asset. Objects still held elsewhere stay alive.
        void clear ();

        const std::string & get_root () const { return root; }

    private:

        bool has_changed (const std::string & path);
    };

}
