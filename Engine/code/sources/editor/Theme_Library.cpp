// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Theme_Library.hpp"

#include "core/Log.hpp"
#include "core/Project.hpp"
#include "core/User_Files.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>

namespace engine
{

    namespace
    {

        bool is_same_name (const std::string & a, const std::string & b)
        {
            return std::ranges::equal (a, b, [] (char x, char y) { return std::tolower (std::uint8_t(x)) == std::tolower (std::uint8_t(y)); });
        }

    }

    Theme_Library::Theme_Library (const User_Files & given_files) : files (given_files), themes (get_themes ()) {}

    void Theme_Library::load ()
    {
        themes = get_themes ();
        names.clear ();

        for (const std::string & file : files.list ("themes", ".json"))
        {
            const auto text = files.read ("themes/" + file);

            if (!text) continue;

            try
            {
                Theme theme = theme_from_text (*text);

                theme.name = find_free_name (theme.name);                       // two files with the same name
                themes.push_back (std::move(theme));
                names .push_back (file);
            }
            catch (const std::exception & exception) { log_warning ("Themes: %s: %s", file.c_str (), exception.what ()); }
        }
    }

    std::size_t Theme_Library::find_place (const std::string & name) const
    {
        const auto found = std::ranges::find_if (themes, [&name] (const Theme & theme) { return is_same_name (theme.name, name); });

        return std::size_t(found - themes.begin ());
    }

    const Theme & Theme_Library::find (const std::string & name) const
    {
        const std::size_t place = find_place (name);

        return themes[place < themes.size () ? place : 0];
    }

    bool Theme_Library::is_own (const std::string & name) const
    {
        const std::size_t place = find_place (name);

        return place >= get_themes ().size () && place < themes.size ();
    }

    std::string Theme_Library::find_free_name (const std::string & name) const
    {
        const std::string base = name.empty () ? "Theme" : name;

        std::string free = base;

        for (int number = 2; find_place (free) < themes.size (); ++number) free = base + ' ' + std::to_string (number);

        return free;
    }

    bool Theme_Library::save (const Theme & theme)
    {
        const std::size_t place  = find_place (theme.name);
        const std::size_t own    = place - get_themes ().size ();
        const bool        exists = place < themes.size ();

        if (exists && place < get_themes ().size ()) return false;

        std::string file = exists ? names[own] : to_file_name (theme.name) + ".json";

        // Two names can give the same name of file.
        for (int number = 2; !exists && files.read ("themes/" + file); ++number) file = to_file_name (theme.name) + ' ' + std::to_string (number) + ".json";

        if (!files.write ("themes/" + file, to_text (theme))) return false;

        if (exists) themes[place] = theme;
        else
        {
            themes.push_back (theme);
            names .push_back (file);
        }

        return true;
    }

    bool Theme_Library::remove (const std::string & name)
    {
        if (!is_own (name)) return false;

        const std::size_t place = find_place (name);
        const std::size_t own   = place - get_themes ().size ();

        if (!files.remove ("themes/" + names[own])) return false;

        themes.erase (themes.begin () + std::ptrdiff_t(place));
        names .erase (names .begin () + std::ptrdiff_t(own));
        return true;
    }

}
