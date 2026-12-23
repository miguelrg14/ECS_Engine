// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <glm/vec3.hpp>

namespace engine
{

    /// From the values of a colour picker to amounts of light.
    glm::vec3 to_linear (const glm::vec3 & color);

    /// The other way round: the values that a picker shows for an amount of light.
    glm::vec3 to_picker (const glm::vec3 & light);

}
