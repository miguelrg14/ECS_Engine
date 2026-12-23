// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <string>
#include <string_view>

/// The text of a layout of the user is the one of editor.ini.
namespace engine
{

    /// Why Dear ImGui could not load it safely, or empty. It trusts the tree of the docked windows,
    /// and a file written by hand or cut in the middle can end the program.
    std::string find_layout_problem (std::string_view text);

}
