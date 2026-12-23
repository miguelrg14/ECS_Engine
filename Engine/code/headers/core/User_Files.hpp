// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace engine
{

    /// The files that belong to the user and not to a project: preferences, keys, themes, layouts.
    /// Names are UTF-8 and relative to the folder, as "themes/Sea.json".
    class User_Files
    {
        std::filesystem::path folder;

    public:

        explicit User_Files (std::filesystem::path given_folder) : folder (std::move(given_folder)) {}

        const std::filesystem::path & get_folder () const { return folder; }

        std::optional< std::string > read   (const std::string & name) const;

        /// Creates the folders that are missing. False, and a warning, if it could not.
        bool write  (const std::string & name, std::string_view text) const;

        /// To the recycle bin.
        bool remove (const std::string & name) const;

        /// The names of the files of a folder with that extension (".json"), sorted. Empty if there is none.
        std::vector< std::string > list (const std::string & inner_folder, const std::string & extension) const;
    };

}
