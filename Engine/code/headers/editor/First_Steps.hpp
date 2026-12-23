// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "editor/Icons.hpp"
#include "editor/Theme.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace engine
{

    /// What a new user is invited to try.
    enum class First_Step { look_around, move_object, play, palette, folder, theme, save, count };

    struct First_Step_Info
    {
        const char * id;            // in the preferences
        const char * name;
        const char * help;
        Icon         icon;
        Tint         tint;
        const char * action;        // that does it, or empty
    };

    const First_Step_Info & get_info (First_Step step);

    /// What has been done. The names of the steps go to the preferences.
    class First_Steps
    {
        std::vector< std::string > & done;

    public:

        explicit First_Steps (std::vector< std::string > & given_done) : done(given_done) {}

        /// True only the first time.
        bool        complete   (First_Step step);
        bool        is_done    (First_Step step) const;

        /// Unknown names, of another version, do not count.
        std::size_t count_done () const;
        void        reset      () { done.clear (); }
    };

}
