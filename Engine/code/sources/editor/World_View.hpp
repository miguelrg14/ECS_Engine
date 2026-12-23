// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "editor/Workspace.hpp"

#include <glm/gtc/quaternion.hpp>

namespace engine
{

    /// Sky, sun, fog, shadows and how the image is developed: what gives a scene its mood.
    class World_View
    {
        Editor_Services & services;

    public:

        explicit World_View (Editor_Services & given_services) : services (given_services) {}

        void draw (bool & open);
    };

    /// Degrees over the horizon, and around.
    struct Sun_Angles { float height; float direction; };

    Sun_Angles to_angles   (const glm::quat & rotation);
    glm::quat  to_rotation (const Sun_Angles & angles);

}
