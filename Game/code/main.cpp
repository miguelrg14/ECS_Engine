// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Benchmark.hpp"
#include "Demo_Scene.hpp"

#include <Engine.hpp>
#include <exception>
#include <optional>
#include <string_view>

int main (int argument_count, char * arguments[])
{
    try
    {
        engine::Application application ({ .title = "ECS Engine", .width = 1280, .height = 720 });

        Demo_Scene scene (application);

        application.get_kernel ().add (scene);

        std::optional< Benchmark > benchmark;

        if (argument_count > 1 && std::string_view(arguments[1]) == "--benchmark")
        {
            application.get_kernel ().add (benchmark.emplace (application));
        }

        application.run ();
    }
    catch (const std::exception & exception)
    {
        engine::log_error ("%s", exception.what ());
        SDL_ShowSimpleMessageBox (SDL_MESSAGEBOX_ERROR, "ECS Engine", exception.what (), nullptr);
        return 1;
    }

    return 0;
}
