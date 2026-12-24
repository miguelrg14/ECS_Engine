// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "core/Window.hpp"
#include "core/Log.hpp"

#include <glad/glad.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace engine
{

    namespace
    {

        /// Of one monitor, where 96 dots per inch is 1. Without the manifest Windows always says 96.
        float scale_of_display (int display)
        {
            float dots = 0.f;

            if (display < 0 || SDL_GetDisplayDPI (display, nullptr, &dots, nullptr) != 0) return 1.f;

            return std::clamp (dots / 96.f, 1.f, 4.f);
        }

    }

    glm::ivec2 choose_window_size (const glm::ivec2 & wanted, float scale, const glm::ivec2 & room)
    {
        const float factor = std::min ({ scale, float(room.x) / float(wanted.x), float(room.y) / float(wanted.y) });

        return { int(std::lround (float(wanted.x) * factor)), int(std::lround (float(wanted.y) * factor)) };
    }

    Window::Window (const Settings & settings)
    :
        width (settings.width),
        height(settings.height)
    {
        if (SDL_InitSubSystem (SDL_INIT_VIDEO) != 0)
        {
            throw std::runtime_error (std::string("SDL_InitSubSystem failed: ") + SDL_GetError ());
        }

        // The context attributes must be set before the window is created.

        SDL_GL_SetAttribute (SDL_GL_CONTEXT_PROFILE_MASK,  SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute (SDL_GL_CONTEXT_MAJOR_VERSION, int(settings.gl_major));
        SDL_GL_SetAttribute (SDL_GL_CONTEXT_MINOR_VERSION, int(settings.gl_minor));
        SDL_GL_SetAttribute (SDL_GL_DOUBLEBUFFER,          1);
        SDL_GL_SetAttribute (SDL_GL_DEPTH_SIZE,            int(settings.depth_bits));
        SDL_GL_SetAttribute (SDL_GL_STENCIL_SIZE,          int(settings.stencil_bits));

        #ifdef _DEBUG
        SDL_GL_SetAttribute (SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_DEBUG_FLAG);
        #endif

        Uint32 flags = SDL_WINDOW_OPENGL | SDL_WINDOW_SHOWN | SDL_WINDOW_ALLOW_HIGHDPI;

        if (settings.resizable) flags |= SDL_WINDOW_RESIZABLE;
        if (settings.maximized) flags |= SDL_WINDOW_MAXIMIZED;

        glm::ivec2 size (int(settings.width), int(settings.height));

        if (!settings.exact_size)
        {
            // The window opens in the first monitor. Its title bar needs some room too.
            const float scale = scale_of_display (0);
            SDL_Rect    bounds;

            if (SDL_GetDisplayUsableBounds (0, &bounds) == 0)
            {
                size = choose_window_size (size, scale, { bounds.w, bounds.h - int(40.f * scale) });
            }
        }

        window_handle = SDL_CreateWindow
        (
            settings.title.c_str (),
            SDL_WINDOWPOS_CENTERED,
            SDL_WINDOWPOS_CENTERED,
            size.x,
            size.y,
            flags
        );

        if (!window_handle)
        {
            throw std::runtime_error (std::string("SDL_CreateWindow failed: ") + SDL_GetError ());
        }

        opengl_context = SDL_GL_CreateContext (window_handle);

        if (!opengl_context)
        {
            SDL_DestroyWindow (window_handle);
            throw std::runtime_error (std::string("SDL_GL_CreateContext failed: ") + SDL_GetError ());
        }

        // GLAD resolves the OpenGL entry points of the context that is now current.

        if (!gladLoadGLLoader (reinterpret_cast< GLADloadproc >(SDL_GL_GetProcAddress)))
        {
            SDL_GL_DeleteContext (opengl_context);
            SDL_DestroyWindow    (window_handle);
            throw std::runtime_error ("gladLoadGLLoader failed: OpenGL 3.3 is not available");
        }

        set_vsync (settings.vsync);

        // With high DPI the drawable size can differ from the window size.

        int drawable_width, drawable_height;
        SDL_GL_GetDrawableSize (window_handle, &drawable_width, &drawable_height);
        on_resize (unsigned(drawable_width), unsigned(drawable_height));

        log_info ("Window: %ux%u pixels, screen at %.0f %%", width, height, double(get_screen_scale () * 100.f));

        log_info ("OpenGL %s | %s | %s",
            reinterpret_cast< const char * >(glGetString (GL_VERSION )),
            reinterpret_cast< const char * >(glGetString (GL_VENDOR  )),
            reinterpret_cast< const char * >(glGetString (GL_RENDERER)));
    }

    Window::~Window ()
    {
        if (opengl_context) SDL_GL_DeleteContext (opengl_context);
        if (window_handle ) SDL_DestroyWindow    (window_handle );

        SDL_QuitSubSystem (SDL_INIT_VIDEO);
    }

    float Window::get_screen_scale () const
    {
        return scale_of_display (SDL_GetWindowDisplayIndex (window_handle));
    }

    void Window::swap_buffers ()
    {
        SDL_GL_SwapWindow (window_handle);
    }

    void Window::on_resize (unsigned new_width, unsigned new_height)
    {
        width  = new_width;
        height = new_height;

        glViewport (0, 0, GLsizei(width), GLsizei(height));
    }

    void Window::set_icon (const std::uint8_t * pixels, int side)
    {
        // SDL copies the pixels, and only reads them.
        SDL_Surface * const surface = SDL_CreateRGBSurfaceWithFormatFrom (const_cast< std::uint8_t * >(pixels), side, side, 32, side * 4, SDL_PIXELFORMAT_RGBA32);

        if (!surface) return;

        SDL_SetWindowIcon (window_handle, surface);
        SDL_FreeSurface   (surface);
    }

    void Window::set_title (const std::string & title)
    {
        SDL_SetWindowTitle (window_handle, title.c_str ());
    }

    void Window::set_vsync (bool enabled)
    {
        // Adaptive vsync (-1) first; plain vsync if the driver does not support it.

        if (enabled)
        {
            vsync = SDL_GL_SetSwapInterval (-1) == 0 || SDL_GL_SetSwapInterval (1) == 0;
        }
        else
        {
            SDL_GL_SetSwapInterval (0);
            vsync = false;
        }
    }

    void Window::set_mouse_captured (bool captured)
    {
        SDL_SetRelativeMouseMode (captured ? SDL_TRUE : SDL_FALSE);
    }

    bool Window::is_mouse_captured () const
    {
        return SDL_GetRelativeMouseMode () == SDL_TRUE;
    }

}
