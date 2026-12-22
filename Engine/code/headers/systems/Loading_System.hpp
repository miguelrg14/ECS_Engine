// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "core/Task.hpp"
#include "resources/Resource_Manager.hpp"

namespace engine
{

    /// Every frame, gives the GPU what the workers have finished reading from disk.
    class Loading_System final : public Task
    {
        Resource_Manager & resources;

    public:

        explicit Loading_System (Resource_Manager & given_resources)
        :
            Task     ("Loading_System", Priority::loading),
            resources(given_resources)
        {
        }

        void execute (float ) override { resources.finish_one_load (); }
    };

}
