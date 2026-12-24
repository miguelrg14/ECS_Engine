// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "editor/Asset_List.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

/// What the file explorer of the editor does with the files, without anything on the screen.
/// Paths are UTF-8, from the assets folder, with '/'. The assets folder itself is "" and `root` ends with '/'.
namespace engine
{

    /// "textures/old/stone.png" is in "textures/old" and its file is "stone.png".
    std::string parent_of (const std::string & path);
    std::string file_of   (const std::string & path);
    std::string join_path (const std::string & folder, const std::string & name);

    /// What a new script file of that name has: short, and it does something that is seen.
    std::string make_script_text (const std::string & name);

    /// A row or a cell: a folder or a file, with what is needed to sort it.
    struct Asset_Entry
    {
        std::string                     path;
        bool                            is_folder = false;
        Asset_Type                      type      = Asset_Type::other;
        std::filesystem::file_time_type time {};
        std::uintmax_t                  size = 0;
    };

    enum class Asset_Sort { name, type, date, size };

    /// Every folder and file inside, sorted by path.
    std::vector< Asset_Entry > list_entries (const std::string & root);

    /// Folders are always first. By date and by size, the newest and the largest first.
    void sort_entries (std::vector< Asset_Entry > & entries, Asset_Sort sort, bool backwards);

    /// Why it cannot be the name of a file in Windows, or empty.
    std::string find_name_problem (std::string_view name);

    /// The path, or "textures/wood 2.png" if it is taken. `taken` are the ones that are going to exist, in small letters.
    std::string find_free_path (const std::string & root, const std::string & path, const std::set< std::string > & taken = {});

    /// The files next to a .gltf that it names, relative to it. Empty for everything else.
    /// Throws std::runtime_error if one is outside its folder.
    std::vector< std::string > find_companions (const std::filesystem::path & file);

    enum class On_Conflict { ask, replace, keep_both, skip };

    struct Copy_Plan
    {
        struct Item
        {
            std::filesystem::path from;
            std::string           to;
            bool                  exists = false;
            std::string           group;                        // folder of a .gltf and its files: they stay together
        };

        std::vector< Item >        items;
        std::vector< std::string > folders;                     // to be made, also the empty ones
        std::vector< std::string > problems;                    // what is left out, and why

        bool has_conflicts () const;
    };

    /// What would be copied from those files and folders to a folder of the assets.
    Copy_Plan plan_copy (const std::string & root, const std::vector< std::filesystem::path > & from, const std::string & folder);

    /// Never writes over a file: with `replace`, `recycle` receives the old one first. With `ask` the ones
    /// that exist are left as they are. Returns the new paths.
    std::vector< std::string > run_copy (const std::string & root, const Copy_Plan & plan, On_Conflict answer,
                                         const std::function< bool (const std::filesystem::path &) > & recycle);

    /// The folders that have been open, to go back and forward.
    class Folder_History
    {
        std::vector< std::string > visited { "" };
        std::size_t                place = 0;

    public:

        const std::string & current () const { return visited[place]; }

        void visit (const std::string & folder);                // forgets what was forward

        bool can_go_back    () const { return place > 0; }
        bool can_go_forward () const { return place + 1 < visited.size (); }

        const std::string & go_back    ();
        const std::string & go_forward ();

        void follow (const std::string & from, const std::string & to);          // moved
        void keep   (const std::function< bool (const std::string &) > & exists);
    };

}
