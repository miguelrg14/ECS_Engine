// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace engine
{

    /// A line of a file of code of the assets.
    struct Code_Place
    {
        std::string file;                                   // "scripts/door.lua"
        int         line = 0;
    };

    /// The first one that a message names, as "scripts/door.lua:12: ...". The path can have spaces.
    std::optional< Code_Place > find_code_place (std::string_view message);

    /// The usual errors of Lua in plain words, after the place where they are. The others stay as they are.
    std::string explain_error (const std::string & message);

}
