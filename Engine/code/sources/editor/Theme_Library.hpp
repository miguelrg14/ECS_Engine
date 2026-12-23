// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "editor/Theme.hpp"

#include <string>
#include <vector>

namespace engine
{

    class User_Files;

    /// The themes that can be chosen: the ones of the editor, and then the ones of the user,
    /// one file each in the folder "themes".
    class Theme_Library
    {
        const User_Files         & files;
        std::vector< Theme >       themes;
        std::vector< std::string > names;               // of the files of the own ones, in their order

    public:

        /// Only the ones of the editor until load.
        explicit Theme_Library (const User_Files & given_files);

        /// Reads the own ones again. A file that is not a theme is a warning.
        void load ();

        const std::vector< Theme > & get_all () const { return themes; }

        /// Genesis if it does not exist.
        const Theme & find (const std::string & name) const;

        bool is_own (const std::string & name) const;

        /// The same name, or with a number if it is taken. Case does not count.
        std::string find_free_name (const std::string & name) const;

        /// Replaces the own one with that name. False for the name of one of the editor, or if it cannot be written.
        bool save (const Theme & theme);

        /// To the recycle bin.
        bool remove (const std::string & name);

    private:

        std::size_t find_place (const std::string & name) const;        // themes.size () if it is not there
    };

}
