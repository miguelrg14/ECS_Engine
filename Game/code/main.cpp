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
        const std::string_view option = argument_count > 1 ? arguments[1] : "";

        const bool measures = option == "--benchmark";          // always with the same size
        const bool plays    = option == "--play";               // the game in the whole window, without the editor

        engine::Application application ({ .title = "Genesis Engine", .width = measures ? 1280u : 1600u, .height = measures ? 720u : 900u, .maximized = !measures });

        Demo_Scene scene (application);

        application.get_kernel ().add (scene);

        std::optional< Benchmark > benchmark;

        if      (measures) application.get_kernel    ().add           (benchmark.emplace (application));
        else if (plays)    application.get_debug_ui  ().set_visible   (false);
        else               application.get_editor    ().start_stopped ();

        application.run ();
    }
    catch (const std::exception & exception)
    {
        engine::log_error ("%s", exception.what ());
        SDL_ShowSimpleMessageBox (SDL_MESSAGEBOX_ERROR, "Genesis Engine", exception.what (), nullptr);
        return 1;
    }

    return 0;
}
