// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "scene/Archive.hpp"
#include "scripting/Script.hpp"

#include <string>
#include <utility>

namespace engine
{

    /// In the place of a script that nobody knows: it does nothing, and it is saved as it was.
    class Kept_Script final : public Script
    {
    public:

        std::string name;                                   // the "type" of the file
        Kept_Fields fields;

        explicit Kept_Script (std::string given_name) : name(std::move(given_name)) {}
    };

}
