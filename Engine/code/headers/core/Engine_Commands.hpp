// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

namespace engine
{

    class Application;

    /// Adds the commands of the engine to the console of the application: scenes, entities, assets,
    /// the profiler and the window.
    void add_engine_commands (Application & application);

}
