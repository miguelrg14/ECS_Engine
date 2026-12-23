// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <cstddef>
#include <optional>
#include <string_view>
#include <vector>

namespace engine
{

    struct Match
    {
        int score = 0;
        std::vector< std::size_t > places;              // bytes of the text to highlight, in order
    };

    /// Empty if some word of the query is not there. An empty query matches everything with 0.
    std::optional< Match > fuzzy_match (std::string_view query, std::string_view text);

}
