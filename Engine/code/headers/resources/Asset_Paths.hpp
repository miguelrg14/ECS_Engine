// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <map>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace engine
{

    /// Where each asset is, also after it has been moved or renamed.
    ///
    /// Scenes, prefabs and materials name an asset by its path, which can be read and compared in Git.
    /// When one is moved from the editor, those files are changed. What cannot be changed (a path in the
    /// C++ code, a scene of another branch) goes on working because `moved.json` remembers the old paths.
    class Asset_Paths
    {
        std::string root;

        std::map< std::string, std::string > files;                 // old path to the present one
        std::map< std::string, std::string > materials;             // the same with the names of the materials

        std::unordered_map< std::string, std::string > found;       // files that were moved outside the editor

    public:

        static constexpr const char * file_name = "moved.json";

        /// `assets_folder` ends with '/'.
        explicit Asset_Paths (std::string assets_folder);

        /// The path itself if there is a file there. If not, where it was moved to, or the only file
        /// with the same name in another folder. The same path if there is nothing.
        std::string find (const std::string & path);

        /// Empty if that name was not changed.
        std::string find_material (const std::string & name) const;

        /// Why move would refuse it, or empty. Nothing is touched.
        std::string find_problem (const std::string & from, const std::string & to) const;

        /// Moves or renames a file or a folder and changes every JSON file of the project that names it.
        /// Throws std::runtime_error, without having touched anything, if it cannot be done.
        void move (const std::string & from, const std::string & to);

        /// Changes the name in the files that have materials.
        void rename_material (const std::string & from, const std::string & to);

        /// The JSON files that name an asset, or something inside a folder.
        std::vector< std::string > find_users (const std::string & path) const;

        /// The JSON files with something that has that material.
        std::vector< std::string > find_material_users (const std::string & name) const;

    private:

        std::vector< std::string > list_json_files () const;

        /// What a move takes, as pairs of old and new path. Returns why it cannot be done, or empty.
        std::string plan_move (const std::string & from, const std::string & to, std::vector< std::pair< std::string, std::string > > & moves) const;

        void save () const;
    };

    /// A path after moving `from`, which can be it or a folder where it is. If it is neither, the same one.
    std::string follow_move (const std::string & path, const std::string & from, const std::string & to);

    /// Every text of a JSON that is `from`, or starts with `from/` if it is a folder, with the new path.
    /// The rest does not change, not even the spaces.
    std::string change_paths (std::string text, const std::string & from, const std::string & to, bool is_folder);

    /// The same with the fields that have a material: the ones whose name contains "material".
    std::string change_material_name (const std::string & text, const std::string & from, const std::string & to);

    /// The text of a material library without `name`. If it does not have `replacement`, it is taken from
    /// `current`, another library: an old step of undo may be from before the replacement existed.
    std::string remove_from_library (const std::string & library, const std::string & name, const std::string & replacement, const std::string & current);

    /// Every folder inside, sorted, with '/'.
    std::vector< std::string > list_folders (const std::string & assets_folder);

}
