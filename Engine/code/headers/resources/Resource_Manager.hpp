// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "Asset_Paths.hpp"
#include "animation/Animation_Graph.hpp"
#include "animation/Model.hpp"
#include "audio/Mixer.hpp"
#include "core/Job_System.hpp"
#include "renderer/Material.hpp"
#include "renderer/Mesh.hpp"
#include "renderer/Shader.hpp"
#include "renderer/Texture.hpp"

#include <array>
#include <filesystem>
#include <future>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace engine
{

    class Font;

    /// Loads assets from disk the first time they are asked for and returns the
    /// same object afterwards, so ten entities with one model share one mesh.
    /// Paths are relative to the assets folder next to the executable.
    ///
    /// Scenes refer to assets by the name they have here, which name_of gives back.
    class Resource_Manager
    {
        std::string root;
        Asset_Paths paths;

        std::unordered_map< std::string, std::shared_ptr< Shader  > > shaders;
        std::array< std::unordered_map< std::string, std::shared_ptr< Texture > >, 4 > textures;        // one per Texture_Use
        std::unordered_map< std::string, std::shared_ptr< Mesh    > > meshes;
        std::unordered_map< std::string, std::shared_ptr< Material > > materials;
        std::unordered_map< std::string, std::shared_ptr< Model    > > models;
        std::unordered_map< std::string, std::shared_ptr< Sound    > > sounds;
        std::unordered_map< std::string, std::shared_ptr< Font     > > fonts;
        std::unordered_map< std::string, std::shared_ptr< Animation_Graph > > animations;

        /// A texture that is still blank, and its image on the way.
        struct Load
        {
            std::string                path;
            std::shared_ptr< Texture > texture;
            Texture_Use                use;
            std::future< Image >       image;
        };

        std::vector< Load > loads;
        Job_System        * jobs = nullptr;

        std::unordered_map< std::string, std::filesystem::file_time_type > file_times;       // of what reload_changed watches

    public:

        explicit Resource_Manager (std::string assets_folder = "assets/");

        /// "lit" loads shaders/lit.vert and shaders/lit.frag.
        std::shared_ptr< Shader  > shader  (const std::string & name);

        /// From now on textures are read by the workers: texture () returns a neutral one at once,
        /// which becomes the real one some frames later.
        void set_jobs (Job_System & given_jobs) { jobs = &given_jobs; }

        /// Sends to the GPU one of the textures that are ready, if any. One per frame, so that
        /// loading many does not stop the game.
        void finish_one_load ();

        /// Waits for all of them.
        void finish_loads    ();

        std::size_t get_pending_loads () const { return loads.size (); }

        /// "textures/wood.png", or "models/Fox.glb" for the texture of that use inside a glTF file.
        std::shared_ptr< Texture > texture (const std::string & path, Texture_Use use = Texture_Use::color);

        /// The one that is loaded, whatever its use is; as a colour if none is. To look at it.
        std::shared_ptr< Texture > any_texture (const std::string & path);

        /// "models/Umbrella.obj", "models/Fox.glb", or the built-in "cube", "sphere" and "plane", one unit in size.
        std::shared_ptr< Mesh    > mesh    (const std::string & path);

        /// Keeps a mesh built in code (a cube, a plane) under a name of its own.
        std::shared_ptr< Mesh    > add_mesh (const std::string & name, std::shared_ptr< Mesh > mesh);

        /// A glTF file with its skeleton and animations: "models/Fox.glb".
        std::shared_ptr< Model   > model   (const std::string & path);

        /// "sounds/jump.wav"
        std::shared_ptr< Sound   > sound   (const std::string & path);

        /// A TrueType font: "fonts/Title.ttf"
        std::shared_ptr< Font    > font    (const std::string & path);

        /// "animations/fox.json". It never throws: a file that is missing or wrong gives a graph without
        /// layers that says why in `problem`, so that the scene still opens and keeps the path.
        std::shared_ptr< Animation_Graph > animation (const std::string & path);

        /// A material of the library, or added with add_material. Throws if there is none.
        std::shared_ptr< Material > material (const std::string & name);

        void add_material   (const std::string & name, std::shared_ptr< Material > material);

        /// The material library is a JSON file: { "wood": { "shader": "lit", "albedo": ... }, ... }.
        void load_materials (const std::string & path);
        void save_materials (const std::string & path) const;

        std::string materials_to_text   () const;

        /// Fills the materials that are in the text. With `only_these`, forgets the rest.
        void        materials_from_text (const std::string & text, bool only_these = false);

        /// Loads again the shaders and textures whose file changed since the last call. If a
        /// file is not valid (a shader that does not compile) the error is logged and the old one stays.
        void reload_changed ();

        /// The name an asset was loaded with, or an empty string if it is not cached here.
        std::string name_of (const Shader   & shader  ) const;
        std::string name_of (const Texture  & texture ) const;
        std::string name_of (const Mesh     & mesh    ) const;
        std::string name_of (const Material & material) const;
        std::string name_of (const Model    & model   ) const;
        std::string name_of (const Sound    & sound   ) const;
        std::string name_of (const Font     & font    ) const;
        std::string name_of (const Animation_Graph & graph) const;

        std::vector< std::string > material_names () const;       // sorted
        std::vector< std::string > mesh_names     () const;
        std::vector< std::string > model_names    () const;
        std::vector< std::string > sound_names    () const;
        std::vector< std::string > font_names     () const;
        std::vector< std::string > texture_names  (Texture_Use use) const;
        std::vector< std::string > animation_names () const;

        /// Releases every cached asset. Objects still held elsewhere stay alive.
        void clear ();

        const std::string & get_root () const { return root; }

        /// Where a file is now: the same path, or another one if it was moved.
        std::string find_file (const std::string & path) { return paths.find (path); }

        const Asset_Paths & get_paths () const { return paths; }

        /// Moves a file or a folder of the assets, with everything that names it. What is loaded stays
        /// loaded, with its new name. Throws std::runtime_error if it cannot be done.
        void move_file       (const std::string & from, const std::string & to);

        /// Sends a file or a folder of the assets to the recycle bin. False if it could not.
        bool remove_file     (const std::string & path);

        /// Gives another name to a material of the library, also in the files. The library is saved.
        void rename_material (const std::string & from, const std::string & to);

        /// Takes it out of the library. What used it, also in the files, has `replacement` now. The
        /// library is saved.
        void remove_material (const std::string & name, const std::string & replacement);

    private:

        void finish (Load & load);

        /// `reader` tells apart two assets made from the same file.
        bool has_changed (const std::string & path, std::size_t reader = 0);
    };

}
