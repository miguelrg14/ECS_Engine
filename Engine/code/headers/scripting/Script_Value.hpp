// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "ecs/Entity.hpp"
#include "scene/Archive.hpp"

#include <cstdint>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/gtc/quaternion.hpp>

namespace engine
{

    /// An object of the scene, as the value of a field.
    struct Script_Link
    {
        Entity entity = null_entity;

        bool operator == (const Script_Link & ) const = default;
    };

    /// What a field of a script file, or a value of an event, can hold. A field keeps its numbers as
    /// double; in an event a whole number of Lua stays whole, as std::int64_t.
    using Script_Value = std::variant< std::monostate, bool, double, std::string, glm::vec2, glm::vec3, glm::quat,
                                       Script_Link, std::vector< glm::vec3 >, std::int64_t >;

    /// An event of the scripts that has no type of C++: C++ can publish it and hear it too.
    struct Script_Event
    {
        std::string                                         name;
        std::vector< std::pair< std::string, Script_Value > > values;
    };

    /// A field as the file of the script declares it.
    struct Script_Field
    {
        enum class Kind { toggle, number, whole, text, choice, vec2, vec3, color, rotation, points, object, asset };

        std::string                name;
        Kind                       kind = Kind::number;
        Script_Value               first;                       // the one in the file
        float                      min = 0.f, max = 0.f;        // the same: without limits
        std::vector< std::string > options;                     // of a choice
        Asset_Type                 asset {};                    // of an asset
    };

}
