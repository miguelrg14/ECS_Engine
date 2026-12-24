// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "Console.hpp"
#include "Input.hpp"
#include "Job_System.hpp"
#include "Kernel.hpp"
#include "Log_History.hpp"
#include "Project.hpp"
#include "Window.hpp"
#include "audio/Audio.hpp"
#include "ecs/Registry.hpp"
#include "editor/Actions.hpp"
#include "editor/Editor.hpp"
#include "events/Event_Bus.hpp"
#include "renderer/Renderer.hpp"
#include "editor/Workspace.hpp"
#include "resources/Resource_Manager.hpp"
#include "scene/Scene.hpp"
#include "scene/Type_Registry.hpp"
#include "scripting/Lua_Runtime.hpp"
#include "systems/Animation_System.hpp"
#include "systems/Audio_System.hpp"
#include "systems/Collision_System.hpp"
#include "systems/Debug_UI_System.hpp"
#include "systems/Event_System.hpp"
#include "systems/Input_System.hpp"
#include "systems/Loading_System.hpp"
#include "systems/Movement_System.hpp"
#include "systems/Particle_System.hpp"
#include "systems/Physics_System.hpp"
#include "systems/Present_System.hpp"
#include "systems/Render_System.hpp"
#include "systems/Script_System.hpp"
#include "systems/Transform_System.hpp"
#include "systems/Ui_System.hpp"

namespace engine
{

    /// Owns the pieces every game needs (SDL, window, resources, renderer, registry, input, kernel) and adds the
    /// engine's own systems. The game creates entities in get_registry(), adds its
    /// own tasks to get_kernel() and calls run().
    class Application
    {
        /// Initializes SDL before any other member and shuts it down after all of them:
        /// members are built in declaration order and destroyed in reverse.
        struct SDL_Library
        {
             SDL_Library ();
            ~SDL_Library ();
        };

        SDL_Library      sdl;
        Project          project;        // first: others keep pointers to it
        Log_History      log;            // from here on, to keep every message
        Job_System       jobs;           // before what uses it: its threads end after everything else
        Window           window;
        Resource_Manager resources;      // after the window: GPU objects die before the GL context
        Renderer         renderer;
        Audio            audio;
        Lua_Runtime      lua_runtime;    // before the registry: the scripts give their tables back to it
        Event_Bus        events;         // before the registry: scripts unsubscribe when they are deleted
        Registry         registry;       // after renderer and resources: components hold meshes and materials
        Type_Registry    types;
        Scene            scene;
        Input            input;
        Kernel           kernel;

        Loading_System   loading_system;
        Input_System     input_system;
        Script_System    script_system;
        Movement_System  movement_system;
        Animation_System animation_system;
        Transform_System transform_system;
        Physics_System   physics_system;
        Collision_System collision_system;
        Audio_System     audio_system;
        Event_System     event_system;
        Render_System    render_system;
        Particle_System  particle_system;
        Ui_System        ui_system;
        Debug_UI_System  debug_ui_system;
        Editor           editor;
        Console          console;
        Actions          actions;        // before the workspace, which fills it
        Workspace        workspace;
        Present_System   present_system;

    public:

        /// The working folder is the one of the project.
        explicit Application (const Window::Settings & settings, Project project = {});

        Application (const Application & ) = delete;
        Application & operator = (const Application & ) = delete;

        void run  () { kernel.run  (); }
        void quit () { kernel.stop (); }

        Project          & get_project   ()       { return project;   }
        Lua_Runtime      & get_lua       ()       { return lua_runtime; }
        Window           & get_window    ()       { return window;    }
        Resource_Manager & get_resources ()       { return resources; }
        Renderer         & get_renderer  ()       { return renderer;  }
        Job_System       & get_jobs      ()       { return jobs;      }
        Audio            & get_audio     ()       { return audio;     }
        Registry         & get_registry  ()       { return registry;  }
        Event_Bus        & get_events    ()       { return events;    }
        Type_Registry    & get_types     ()       { return types;     }
        Scene            & get_scene     ()       { return scene;     }
        Render_System    & get_render_system ()   { return render_system; }
        Input_System     & get_input_system  ()   { return input_system;  }
        Debug_UI_System  & get_debug_ui      ()   { return debug_ui_system; }
        Editor           & get_editor    ()       { return editor; }
        Console          & get_console   ()       { return console; }
        Log_History      & get_log       ()       { return log; }
        Workspace        & get_workspace ()       { return workspace; }
        Ui_System        & get_ui        ()       { return ui_system; }
        Physics_System   & get_physics_system   () { return physics_system;   }
        Collision_System & get_collision_system () { return collision_system; }
        const Input  & get_input  () const { return input;  }
        Kernel       & get_kernel ()       { return kernel; }
    };

}
