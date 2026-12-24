// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <cstddef>
#include <map>
#include <string>
#include <vector>

namespace engine
{

    /// How the user likes the editor, the same in every project: `preferences.json`.
    struct Preferences
    {
        static constexpr std::size_t most_projects = 10;
        static constexpr std::size_t most_choices  = 20;

        static constexpr int look = 2;                      // of the file: which look of the editor it was written by

        std::string theme   = "Reef";
        float       scale   = 1.f;                          // from 0.7 to 2
        float       corners = 1.f;                          // from 0 to 1.6
        float       spacing = 1.f;                          // from 0.7 to 1.4
        bool        less_motion = false;

        std::string code_editor;                            // the program that opens scripts and shaders; empty: found

        bool                       saw_first_steps = false; // the window opened by itself once
        std::vector< std::string > first_steps;             // the ones done

        std::vector< std::string > recent_projects;         // absolute, UTF-8, the last one first
        std::vector< std::string > recent_choices;          // of the palette: "action:edit.undo", "asset:models/Fox.glb"

        /// Of the file explorer. By project (its absolute path): a layout of the user must not change them.
        std::map< std::string, std::vector< std::string > > favourite_folders;
        std::string asset_sort           = "name";           // "name", "type", "date" or "size"
        bool        asset_sort_backwards = false;
        std::string asset_column         = "folders";        // what the column at its left shows, or "types"

        std::string to_text () const;

        /// Throws only if it is not a JSON object. A wrong value keeps its default.
        static Preferences from_text (const std::string & text);
    };

    /// To the start of the list, without repeating it, and no more than `most`.
    void put_first (std::vector< std::string > & list, const std::string & text, std::size_t most);

}
