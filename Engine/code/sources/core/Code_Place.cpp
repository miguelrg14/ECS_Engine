// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "core/Code_Place.hpp"

#include <algorithm>
#include <charconv>

namespace engine
{

    std::optional< Code_Place > find_code_place (std::string_view message)
    {
        for (std::size_t colon = message.find (':'); colon != std::string_view::npos; colon = message.find (':', colon + 1))
        {
            const std::string_view before = message.substr (0, colon);

            if (!before.ends_with (".lua") && !before.ends_with (".vert") && !before.ends_with (".frag")) continue;

            int line = 0;

            const auto read = std::from_chars (message.data () + colon + 1, message.data () + message.size (), line);

            if (read.ec != std::errc{} || line <= 0) continue;

            // The path starts after what separates it from the rest of the message. Not at a space: it can have them.
            std::size_t start = 0;

            for (const std::string_view separator : { ": ", "'", "\"", "\n", "\t" })
            {
                if (const std::size_t at = before.rfind (separator); at != std::string_view::npos) start = std::max (start, at + separator.size ());
            }

            return Code_Place{ std::string(before.substr (start)), line };
        }

        return std::nullopt;
    }

}
