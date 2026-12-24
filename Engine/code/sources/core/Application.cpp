// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "core/Application.hpp"

#include "core/Engine_Commands.hpp"
#include "scripting/Lua_Script.hpp"

#include <stdexcept>
#include <string>

namespace engine
{

    Application::SDL_Library::SDL_Library ()
    {
        if (SDL_Init (SDL_INIT_EVENTS | SDL_INIT_TIMER | SDL_INIT_GAMECONTROLLER) != 0)
        {
            throw std::runtime_error (std::string("SDL_Init failed: ") + SDL_GetError ());
        }
    }

    Application::SDL_Library::~SDL_Library ()
    {
        SDL_Quit ();
    }

    Application::Application (const Window::Settings & settings, Project given_project)
    :
        project         (std::move(given_project)),
        window          (settings),
        lua_runtime     (resources.get_root ()),
        scene           (registry, events, types, &resources),
        loading_system  (resources),
        input_system    (input, window, kernel),
        script_system   (registry, events, input, &window, &resources),
        movement_system (registry),
        animation_system(registry, events),
        transform_system(registry),
        physics_system  (registry, events, transform_system),
        collision_system(registry, events, transform_system),
        audio_system    (registry, audio, kernel),
        event_system    (events),
        render_system   (registry, renderer, window),
        particle_system (registry, renderer, render_system),
        ui_system       (registry, input, events, &audio),
        debug_ui_system (registry, window, input_system, renderer, render_system),
        editor          (registry, kernel, window, scene, resources, renderer, render_system, ui_system, debug_ui_system),
        workspace       ({ registry, kernel, window, scene, types, resources, audio, renderer, render_system,
                           physics_system, collision_system, ui_system, debug_ui_system, editor, console, log, project, input, actions }),
        present_system  (window)
    {
        resources.set_jobs (jobs);
        kernel   .set_jobs (jobs);

        input.set_map (&project.input);

        if (project.is_exported) debug_ui_system.lock ();

        register_engine_types (types);

        types.set_script_files
        (
            ".lua",
            [this] (const std::string & file) -> std::unique_ptr< Script > { return std::make_unique< Lua_Script >(lua_runtime, file); },
            [] (Script & script, Archive & archive) { static_cast< Lua_Script & >(script).reflect (archive); },
            [this] (const std::string & file) { return resources.find_file (file); }
        );

        lua_runtime.connect ({ registry, events, types, scene, input, script_system, &resources, &physics_system, &audio });
        lua_runtime.set_watched (!project.is_exported);

        script_system.set_lua (lua_runtime);
        editor       .set_scripts (lua_runtime);
        script_system.set_scene (scene);
        script_system.set_audio (audio);
        script_system.set_physics (physics_system);

        physics_system  .set_layers (&project.layers);
        collision_system.set_layers (&project.layers);
        debug_ui_system.set_editor (editor, workspace);

        ui_system.attach   (render_system, renderer);
        ui_system.set_area ([this] { return debug_ui_system.get_area_in_window (); });

        add_engine_commands (*this);

        kernel.add (loading_system  );
        kernel.add (input_system    );
        kernel.add (ui_system       );
        kernel.add (script_system   );
        kernel.add (movement_system );
        kernel.add (animation_system);
        kernel.add (transform_system);
        kernel.add (physics_system  );
        kernel.add (collision_system);
        kernel.add (particle_system );
        kernel.add (audio_system    );
        kernel.add (event_system    );
        kernel.add (render_system   );
        kernel.add (debug_ui_system );
        kernel.add (present_system  );
    }

}
