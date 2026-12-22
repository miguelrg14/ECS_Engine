// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <memory>

namespace engine
{

    class Asset_Browser;
    class Audio;
    class Console;
    class Console_View;
    class Editor;
    class Log_History;
    class Profiler_View;
    class Resource_Manager;

    /// Window at the bottom of the screen with the console, the profiler and the assets, one in each tab.
    ///
    /// It opens with the key to the left of the 1, also while the rest of the tools are hidden.
    class Tools_Panel
    {
        Console & console;

        std::unique_ptr< Console_View  > console_view;
        std::unique_ptr< Profiler_View > profiler_view;
        std::unique_ptr< Asset_Browser > asset_browser;

        bool open        = false;
        bool just_opened = false;
        bool just_closed = false;

    public:

        Tools_Panel (Console & console, Log_History & log, Resource_Manager & resources, Audio & audio, Editor & editor);
       ~Tools_Panel ();

        bool is_open  () const { return open; }
        void set_open (bool value);

        /// Runs the commands that were written in the last frame. Called when nothing is being drawn.
        void run_commands ();

        /// Called by Debug_UI_System every frame, inside an ImGui frame.
        void draw ();
    };

}
