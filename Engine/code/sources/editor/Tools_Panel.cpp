// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "editor/Tools_Panel.hpp"

#include "Asset_Browser.hpp"
#include "Console_View.hpp"
#include "Profiler_View.hpp"
#include "core/Console.hpp"

#include <imgui.h>

#include <algorithm>
#include <utility>

namespace engine
{

    Tools_Panel::Tools_Panel (Console & given_console, Log_History & log, Resource_Manager & resources, Audio & audio, Editor & editor)
    :
        console      (given_console),
        console_view (std::make_unique< Console_View  >(given_console, log)),
        profiler_view(std::make_unique< Profiler_View >()),
        asset_browser(std::make_unique< Asset_Browser >(resources, audio, editor))
    {
    }

    Tools_Panel::~Tools_Panel () = default;

    void Tools_Panel::set_open (bool value)
    {
        just_opened = value && !open;
        just_closed = !value && open;
        open        = value;
    }

    void Tools_Panel::run_commands ()
    {
        console.run_pending ();
    }

    void Tools_Panel::draw ()
    {
        // The keyboard goes back to the game, not to another window.
        if (std::exchange (just_closed, false)) ImGui::SetWindowFocus (nullptr);

        if (!open) return;

        // Between the windows at the sides, over the toolbar.

        const ImVec2 display = ImGui::GetIO ().DisplaySize;

        ImGui::SetNextWindowPos  ({ display.x * 0.5f, display.y - 76.f }, ImGuiCond_FirstUseEver, { 0.5f, 1.f });
        ImGui::SetNextWindowSize ({ std::max (display.x - 700.f, 500.f), 290.f }, ImGuiCond_FirstUseEver);

        if (just_opened) ImGui::SetNextWindowFocus ();

        bool stays_open = true;

        if (ImGui::Begin ("Panel", &stays_open) && ImGui::BeginTabBar ("tabs"))
        {
            if (ImGui::BeginTabItem ("Console"))  { console_view ->draw (just_opened); ImGui::EndTabItem (); }
            if (ImGui::BeginTabItem ("Profiler")) { profiler_view->draw (); ImGui::EndTabItem (); }
            if (ImGui::BeginTabItem ("Assets"))   { asset_browser->draw (); ImGui::EndTabItem (); }

            ImGui::EndTabBar ();
        }

        ImGui::End ();

        just_opened = false;

        if (!stays_open) set_open (false);
    }

}
