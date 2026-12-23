// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Benchmark.hpp"
#include "Demo_Scene.hpp"

#include <Engine.hpp>
#include <exception>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace
{

    /// The folder of the project: the one that is asked for, the working folder, or the one of the program.
    std::filesystem::path find_project (const std::string & asked)
    {
        if (!asked.empty ()) return engine::platform::from_utf8 (asked);

        const std::filesystem::path here = std::filesystem::current_path ();

        return std::filesystem::exists (here / engine::Project::file_name) ? here : engine::platform::get_executable ().parent_path ();
    }

}

int main (int argument_count, char * arguments[])
{
    try
    {
        bool        measures = false;           // --benchmark: always with the same size
        bool        plays    = false;           // --play: the game in the whole window, without the editor
        std::string folder;                     // --project <folder>

        for (int i = 1; i < argument_count; ++i)
        {
            const std::string_view option = arguments[i];

            if      (option == "--benchmark") measures = true;
            else if (option == "--play")      plays    = true;
            else if (option == "--project" && i + 1 < argument_count) folder = arguments[++i];
        }

        std::filesystem::current_path (find_project (folder));

        const engine::Project project = engine::Project::load (".");

        engine::Window::Settings settings { .title = project.name, .width = 1600, .height = 900, .maximized = true };

        if (project.is_exported || plays)
        {
            settings.width     = project.width;
            settings.height    = project.height;
            settings.maximized = project.maximized;
            settings.vsync     = project.vsync;
        }

        if (measures) { settings.width = 1280; settings.height = 720; settings.maximized = false; settings.exact_size = true; }

        engine::Application application (settings, project);

        Demo_Scene scene (application);

        if (measures) application.get_workspace ().set_records_recent (false);

        application.get_kernel ().add (scene);

        std::optional< Benchmark > benchmark;

        if      (measures) application.get_kernel ().add (benchmark.emplace (application));
        else if (plays || project.is_exported) application.get_debug_ui ().set_visible (false);
        else             application.get_editor ().start_stopped ();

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
