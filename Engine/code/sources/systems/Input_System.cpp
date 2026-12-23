// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "systems/Input_System.hpp"

#include "core/Input.hpp"
#include "core/Kernel.hpp"
#include "core/Log.hpp"
#include "core/Window.hpp"

namespace engine
{

    Input_System::Input_System (Input & given_input, Window & given_window, Kernel & given_kernel)
    :
        Task  ("Input_System", Priority::input),
        input (given_input ),
        window(given_window),
        kernel(given_kernel)
    {
    }

    Input_System::~Input_System ()
    {
        if (gamepad) SDL_GameControllerClose (gamepad);
    }

    void Input_System::connect_gamepad (int device)
    {
        if (gamepad) return;                                    // one player: the first one stays

        gamepad = SDL_GameControllerOpen (device);

        if (!gamepad) { log_warning ("Input: cannot open the gamepad (%s)", SDL_GetError ()); return; }

        input.pad_connected = true;

        const char * model = SDL_GameControllerName (gamepad);
        log_info ("Input: gamepad %s", model ? model : "without a name");
    }

    void Input_System::disconnect_gamepad (SDL_JoystickID id)
    {
        if (!gamepad || SDL_JoystickInstanceID (SDL_GameControllerGetJoystick (gamepad)) != id) return;

        SDL_GameControllerClose (gamepad);

        gamepad             = nullptr;
        input.pad_connected = false;
        input.pad_current.fill (false);
        input.pad_axes   .fill (0.f);

        log_info ("Input: gamepad disconnected");

        // Another one may have been waiting.
        for (int device = 0; device < SDL_NumJoysticks () && !gamepad; ++device) if (SDL_IsGameController (device)) connect_gamepad (device);
    }

    void Input_System::execute (float )
    {
        input.begin_frame ();
        input.mouse_hidden = window.is_mouse_captured ();

        SDL_Event event;

        while (SDL_PollEvent (&event))
        {
            const Capture captured = filter ? filter (event) : Capture{};

            if (captured.everything) continue;

            const bool is_key   = event.type == SDL_KEYDOWN || event.type == SDL_KEYUP;
            const bool is_mouse = event.type == SDL_MOUSEBUTTONDOWN || event.type == SDL_MOUSEBUTTONUP
                               || event.type == SDL_MOUSEWHEEL;

            // Releases always reach the game, so nothing stays held after the UI takes over.
            const bool is_release = event.type == SDL_KEYUP || event.type == SDL_MOUSEBUTTONUP;

            if (!is_release && ((is_key && captured.keyboard) || (is_mouse && captured.mouse))) continue;

            switch (event.type)
            {
                case SDL_QUIT:
                {
                    input.quit_requested = true;
                    kernel.stop ();
                    break;
                }

                case SDL_KEYDOWN:
                case SDL_KEYUP:
                {
                    // Held keys repeat KEYDOWN events; the state is already "down".
                    if (event.key.repeat == 0)
                    {
                        input.keys_current[event.key.keysym.scancode] = event.type == SDL_KEYDOWN;
                    }
                    break;
                }

                case SDL_MOUSEBUTTONDOWN:
                {
                    input.mouse_current |=  Uint32(SDL_BUTTON(event.button.button));
                    break;
                }

                case SDL_MOUSEBUTTONUP:
                {
                    input.mouse_current &= ~Uint32(SDL_BUTTON(event.button.button));
                    break;
                }

                case SDL_MOUSEMOTION:
                {
                    input.mouse_position  = { event.motion.x,    event.motion.y    };
                    input.mouse_delta    += glm::ivec2{ event.motion.xrel, event.motion.yrel };
                    break;
                }

                case SDL_MOUSEWHEEL:
                {
                    input.mouse_wheel += event.wheel.preciseY;
                    break;
                }

                case SDL_CONTROLLERDEVICEADDED:   connect_gamepad    (event.cdevice.which); break;
                case SDL_CONTROLLERDEVICEREMOVED: disconnect_gamepad (event.cdevice.which); break;

                case SDL_CONTROLLERBUTTONDOWN:
                case SDL_CONTROLLERBUTTONUP:
                case SDL_CONTROLLERAXISMOTION:
                {
                    // Both events start with the id of the pad.
                    if (!gamepad || SDL_JoystickInstanceID (SDL_GameControllerGetJoystick (gamepad)) != event.cdevice.which) break;

                    if (event.type == SDL_CONTROLLERAXISMOTION) input.pad_axes[event.caxis.axis] = float(event.caxis.value) / 32767.f;
                    else input.pad_current[event.cbutton.button] = event.type == SDL_CONTROLLERBUTTONDOWN;
                    break;
                }

                case SDL_WINDOWEVENT:
                {
                    // The tools can have windows of their own.
                    if (event.window.windowID != SDL_GetWindowID (window.get_handle ())) break;

                    if (event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED)
                    {
                        int width, height;
                        SDL_GL_GetDrawableSize (window.get_handle (), &width, &height);
                        window.on_resize (unsigned(width), unsigned(height));
                    }
                    else if (event.window.event == SDL_WINDOWEVENT_CLOSE)
                    {
                        // SDL_QUIT only comes when it was the last one.
                        input.quit_requested = true;
                        kernel.stop ();
                    }
                    else if (event.window.event == SDL_WINDOWEVENT_FOCUS_LOST)
                    {
                        // Keys released while the window has no focus never send KEYUP.
                        input.keys_current.fill (false);
                        input.mouse_current = 0;
                    }
                    break;
                }
            }
        }
    }

}
