// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "core/Color.hpp"

#include <glm/common.hpp>
#include <glm/exponential.hpp>

namespace engine
{

    glm::vec3 to_linear (const glm::vec3 & color)
    {
        return glm::pow (glm::max (color, glm::vec3(0.f)), glm::vec3(2.2f));
    }

    glm::vec3 to_picker (const glm::vec3 & light)
    {
        return glm::pow (glm::max (light, glm::vec3(0.f)), glm::vec3(1.f / 2.2f));
    }

}
