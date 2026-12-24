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

    std::string explain_error (const std::string & message)
    {
        // Where it is stays at the start, so that it can still be clicked.
        std::size_t start = 0;

        if (const std::size_t file = message.find (".lua:"); file != std::string::npos)
        {
            const std::size_t end = message.find (": ", file + 5);
            if (end != std::string::npos) start = end + 2;
        }

        const std::string_view what = std::string_view(message).substr (start);

        // The text between quotes: the last of the message is the name that Lua gives.
        const auto quoted = [what] ()
        {
            const std::size_t end   = what.rfind ('\'');
            const std::size_t begin = end == std::string_view::npos || end == 0 ? std::string_view::npos : what.rfind ('\'', end - 1);

            return begin == std::string_view::npos ? std::string{} : std::string(what.substr (begin + 1, end - begin - 1));
        };

        const auto has  = [what] (std::string_view text) { return what.find (text) != std::string_view::npos; };
        const auto name = quoted ();

        std::string plain;

        if      (has ("attempt to index a nil value"))                        plain = name.empty () ? "something here is empty (nil), so it has nothing inside" : "'" + name + "' is empty (nil), so it has nothing inside";
        else if (has ("attempt to call a nil value"))                         plain = name.empty () ? "what is called here is not a function" : "there is no function called '" + name + "'";
        else if (has ("attempt to perform arithmetic on a nil value"))        plain = name.empty () ? "a value that is empty (nil) cannot be used in a calculation" : "'" + name + "' is empty (nil): it cannot be used in a calculation";
        else if (has ("attempt to concatenate a nil value"))                  plain = name.empty () ? "a value that is empty (nil) cannot be joined to a text" : "'" + name + "' is empty (nil): it cannot be joined to a text";
        else if (has ("attempt to compare"))                                  plain = "two things that cannot be compared: " + std::string(what);
        else if (has ("'end' expected"))                                      plain = "a block is not closed: an 'end' is missing";
        else if (has ("')' expected"))                                        plain = "a ')' is missing";
        else if (has ("unfinished string"))                                   plain = "a text is not closed: a quote is missing";
        else if (has ("syntax error") || has ("unexpected symbol") || has (" expected near")) plain = "this line is not written well: " + std::string(what);
        else if (has ("stack overflow"))                                      plain = "a function calls itself without end";
        else if (has ("not enough memory"))                                   plain = "the scripts asked for more than 256 MB of memory";

        return plain.empty () ? message : message.substr (0, start) + plain;
    }

}
