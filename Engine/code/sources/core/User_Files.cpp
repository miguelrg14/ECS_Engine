// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "core/User_Files.hpp"

#include "core/Log.hpp"
#include "core/Platform.hpp"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <system_error>

namespace engine
{

    std::optional< std::string > User_Files::read (const std::string & name) const
    {
        std::ifstream file (folder / platform::from_utf8 (name), std::ios::binary);

        if (!file) return std::nullopt;

        return std::string{ std::istreambuf_iterator< char >(file), std::istreambuf_iterator< char >() };
    }

    bool User_Files::write (const std::string & name, std::string_view text) const
    {
        const std::filesystem::path path = folder / platform::from_utf8 (name);

        // To another file first: if it fails in the middle, the old one is still whole.
        std::filesystem::path written = path;
        written += ".tmp";

        std::error_code error;

        std::filesystem::create_directories (path.parent_path (), error);

        {
            std::ofstream file (written, std::ios::binary | std::ios::trunc);

            file.write (text.data (), std::streamsize(text.size ()));
            file.close ();

            if (!file) error = std::make_error_code (std::errc::io_error);
        }

        if (!error) std::filesystem::rename (written, path, error);

        if (!error) return true;

        log_warning ("User files: %s could not be written", platform::to_utf8 (path).c_str ());
        std::filesystem::remove (written, error);
        return false;
    }

    bool User_Files::remove (const std::string & name) const
    {
        return platform::recycle (folder / platform::from_utf8 (name));
    }

    std::vector< std::string > User_Files::list (const std::string & inner_folder, const std::string & extension) const
    {
        std::vector< std::string > names;
        std::error_code            error;

        for (std::filesystem::directory_iterator each (folder / platform::from_utf8 (inner_folder), error), end; !error && each != end; each.increment (error))
        {
            if (each->is_regular_file () && platform::to_utf8 (each->path ().extension ()) == extension) names.push_back (platform::to_utf8 (each->path ().filename ()));
        }

        std::ranges::sort (names);
        return names;
    }

}
