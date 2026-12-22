// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <atomic>
#include <cstddef>

namespace engine::detail
{

    /// Gives every component type a small consecutive number, assigned the first time the
    /// type is used. It indexes the registry's pool array.
    inline std::size_t next_component_id ()
    {
        static std::atomic< std::size_t > counter = 0;      // systems may run at the same time
        return counter++;
    }

    template< typename T >
    std::size_t component_id ()
    {
        static const std::size_t id = next_component_id ();
        return id;
    }

}
