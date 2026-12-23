// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "Collision_Layers.hpp"
#include "Input_Map.hpp"

#include <filesystem>
#include <string>

namespace engine
{

    /// A game: a folder with its assets and this description of it, `project.json`.
    struct Project
    {
        static constexpr const char * file_name = "project.json";

        std::string name        = "New game";
        std::string first_scene;                        // "scenes/arena.json": the one that is open at the start
        unsigned    width       = 1280;                 // of the window of the finished game
        unsigned    height      = 720;
        bool        maximized   = false;
        bool        vsync       = true;
        bool        is_exported = false;                // a finished game: it starts without the editor
        Input_Map   input;
        Collision_Layers layers;

        std::string to_text   () const;

        /// Throws if the text is not a project. What is missing keeps its default value.
        static Project from_text (const std::string & text);

        /// From the project.json of a folder. A folder without it gives a project with its name.
        static Project load (const std::filesystem::path & folder);

        void save (const std::filesystem::path & folder) const;
    };

    /// Creates the folder of a new game with an empty scene, the basic materials and the
    /// shaders of `engine_assets`. Throws if the folder already has something inside.
    void create_project (const std::filesystem::path & folder, const std::string & name, const std::filesystem::path & engine_assets);

    /// Writes a finished game in `destination`: the executable with the name of the game, the
    /// libraries next to it, and the assets. Throws if the folder has something that is not a
    /// game exported before, so nothing else is lost.
    void export_project (const Project & project, const std::filesystem::path & folder, const std::filesystem::path & executable, const std::filesystem::path & destination);

    /// A floor, a sun, a sky and a camera, as the text of a scene. Its floor has the material "plain".
    const char * get_default_scene ();

    /// The name without the characters that a file cannot have. Never empty.
    std::string to_file_name (const std::string & name);

}
