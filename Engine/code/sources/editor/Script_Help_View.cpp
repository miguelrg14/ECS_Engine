// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Script_Help_View.hpp"

#include "Widgets.hpp"

#include <imgui_internal.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <string_view>

namespace engine
{

    namespace
    {

        struct Group_Look { Icon icon; Tint tint; };

        /// In the order of Script_Help::Group.
        constexpr Group_Look looks[]
        {
            { Icon::play,      Tint::green  },      // callbacks
            { Icon::cube,      Tint::blue   },      // object
            { Icon::move,      Tint::teal   },      // transform
            { Icon::axes,      Tint::violet },      // vectors
            { Icon::rotate,    Tint::pink   },      // rotations
            { Icon::button,    Tint::orange },      // input
            { Icon::scene,     Tint::orange },      // world
            { Icon::prefab,    Tint::blue   },      // components
            { Icon::link,      Tint::violet },      // events
            { Icon::animation, Tint::yellow },      // time
            { Icon::body,      Tint::red    },      // physics
            { Icon::sound,     Tint::yellow },      // sound
            { Icon::inspector, Tint::pink   },      // fields
            { Icon::folder,    Tint::teal   },      // files
            { Icon::console,   Tint::green  },      // other
        };

        const Group_Look & look_of (Script_Help::Group group) { return looks[std::size_t(group)]; }

        bool contains (std::string_view text, std::string_view wanted)
        {
            const auto same = [] (char a, char b) { return std::tolower (static_cast< unsigned char >(a)) == std::tolower (static_cast< unsigned char >(b)); };

            return std::search (text.begin (), text.end (), wanted.begin (), wanted.end (), same) != text.end ();
        }

        bool matches (const Script_Help & each, const char * wanted)
        {
            return contains (each.name, wanted) || contains (each.sentence, wanted) || contains (each.example, wanted);
        }

        /// The example in its box, with the button that copies it.
        void draw_example (const Script_Help & each, Tint tint)
        {
            const float em = ui::em (), round = ImGui::GetStyle ().FrameRounding;

            ImGui::PushFont (ui::monospace (), 0.f);

            const float  button = em * 1.7f, pad = em * 0.5f;
            const float  width  = ImGui::GetContentRegionAvail ().x;
            const float  inside = std::max (width - button - pad * 3.f, em);
            const ImVec2 text   = ImGui::CalcTextSize (each.example, nullptr, false, inside);
            const float  height = std::max (text.y + pad * 2.f, button + pad);
            const ImVec2 corner = ImGui::GetCursorScreenPos ();
            ImDrawList & list   = *ImGui::GetWindowDrawList ();

            list.AddRectFilled (corner, { corner.x + width, corner.y + height }, ui::color (ui::theme ().deep), round);
            list.AddRectFilled (corner, { corner.x + ui::px (3.f), corner.y + height }, ui::color (tint, 0.8f), round, ImDrawFlags_RoundCornersLeft);
            list.AddText (ImGui::GetFont (), ImGui::GetFontSize (), { corner.x + pad * 1.5f, corner.y + pad },
                          ui::color (ui::theme ().text), each.example, nullptr, inside);

            ImGui::PopFont ();

            ImGui::SetCursorScreenPos ({ corner.x + width - button - pad * 0.5f, corner.y + pad * 0.5f });

            if (ui::icon_button ("copy", Icon::copy, tint, "Copy the example", false, button))
            {
                ImGui::SetClipboardText (each.example);
                ui::pulse (ui::pulse_id (each.name));
            }

            ui::draw_pulse (list, corner, { corner.x + width, corner.y + height }, ui::pulse_id (each.name), round);

            ImGui::SetCursorScreenPos (corner);
            ImGui::Dummy              ({ width, height });
        }

    }

    void Script_Help_View::draw ()
    {
        if (!shows) return;

        const float  em     = ui::em ();
        const ImVec2 screen = ImGui::GetMainViewport ()->Size;
        const ImVec2 size    (std::min (em * 52.f, screen.x * 0.95f), std::min (em * 40.f, screen.y * 0.92f));

        ImGui::SetNextWindowPos      (ImGui::GetMainViewport ()->GetCenter (), ImGuiCond_Appearing, { 0.5f, 0.5f });
        ImGui::SetNextWindowSize     (size, ImGuiCond_Appearing);
        ImGui::SetNextWindowViewport (ImGui::GetMainViewport ()->ID);

        if (std::exchange (focused, false)) ImGui::SetNextWindowFocus ();

        if (ImGui::Begin ("Script help###script help", &shows, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings))
        {
            draw_header ();

            ImGui::BeginChild ("groups", { em * 12.f, 0.f });
            draw_groups       ();
            ImGui::EndChild   ();
            ImGui::SameLine   (0.f, em * 0.8f);

            // One place to scroll for each group, and for the search.
            ImGui::PushID     (search[0] ? -1 : int(group));
            ImGui::BeginChild ("entries");
            draw_entries      ();
            ImGui::EndChild   ();
            ImGui::PopID      ();

            if (ImGui::IsWindowFocused (ImGuiFocusedFlags_RootAndChildWindows) && !ImGui::IsAnyItemActive () && ImGui::IsKeyPressed (ImGuiKey_Escape, false))
            {
                shows = false;
            }
        }

        ImGui::End ();
    }

    void Script_Help_View::draw_header ()
    {
        const float  em     = ui::em ();
        const float  height = ui::paint_header (em * 6.5f, 0.75f, true);
        const ImVec2 corner (ImGui::GetCursorScreenPos ().x, ImGui::GetCurrentWindow ()->InnerRect.Min.y);
        ImDrawList & list   = *ImGui::GetWindowDrawList ();

        const char * const line = "What a script can use. Examples are Lua: copy them.";

        const float right = corner.x + std::max (ImGui::CalcTextSize (line).x + em * 1.6f, em * 16.f);

        ui::draw_glass (list, { corner.x, corner.y + em * 0.7f }, { right, corner.y + em * 4.3f }, em * 0.8f * ui::roundness ());

        ImGui::PushFont (ui::bold (), ImGui::GetStyle ().FontSizeBase * 1.5f);
        list.AddText    ({ corner.x + em * 0.8f, corner.y + em * 0.9f }, ui::color (ui::theme ().text), "Script help");
        ImGui::PopFont  ();
        list.AddText    ({ corner.x + em * 0.8f, corner.y + em * 2.9f }, ui::color (ui::theme ().text), line);

        ImGui::SetCursorScreenPos ({ corner.x, corner.y + height - em * 1.7f });
        ImGui::SetNextItemWidth   (ImGui::GetContentRegionAvail ().x);

        if (ImGui::IsWindowAppearing ()) ImGui::SetKeyboardFocusHere ();

        ui::search ("##search", search, sizeof(search), "Search a name or a word");
        ImGui::Spacing ();
    }

    void Script_Help_View::draw_groups ()
    {
        for (const Script_Help_Group & each : get_script_groups ())
        {
            const bool has_some = !search[0] || std::ranges::any_of (get_script_help (), [&] (const Script_Help & entry) { return entry.group == each.group && matches (entry, search); });
            const bool is_shown = !search[0] && each.group == group;

            if (ui::menu_item (look_of (each.group).icon, look_of (each.group).tint, each.name, nullptr, is_shown, has_some))
            {
                group     = each.group;
                search[0] = '\0';
            }

            ImGui::SetItemTooltip ("%s", each.about);
        }
    }

    void Script_Help_View::draw_entries ()
    {
        bool found = false;

        for (const Script_Help_Group & each : get_script_groups ())
        {
            if (!search[0] && each.group != group) continue;

            const Group_Look & look  = look_of (each.group);
            bool               begun = false, open = false;

            for (const Script_Help & entry : get_script_help ())
            {
                if (entry.group != each.group || (search[0] && !matches (entry, search))) continue;

                if (!begun)
                {
                    begun = found = true;
                    open  = ui::begin_card (each.name, look.icon, look.tint);

                    if (open) ui::hint (each.about);
                }

                if (!open) break;

                ImGui::PushID  (entry.name);
                ImGui::Spacing ();
                ImGui::PushFont (ui::bold (), 0.f);
                ImGui::PushTextWrapPos (0.f);
                ImGui::TextUnformatted (entry.signature ().c_str ());
                ImGui::PopTextWrapPos  ();
                ImGui::PopFont ();

                if (*entry.gives)
                {
                    const std::string gives = std::string(entry.takes ? "gives " : "") + entry.gives;

                    // At its side if there is room for it.
                    ImGui::SameLine ();
                    if (ImGui::GetContentRegionAvail ().x < ImGui::CalcTextSize (gives.c_str ()).x) ImGui::NewLine ();
                    ImGui::TextDisabled ("%s", gives.c_str ());
                }

                ui::hint     (entry.sentence);
                draw_example (entry, look.tint);
                ImGui::PopID ();
            }

            if (begun)
            {
                ImGui::Spacing ();
                ui::end_card   ();
            }
        }

        if (!found) ui::empty_state (Icon::search, "Nothing with that", "Try a shorter word, or choose a group at the left.");
    }

}
