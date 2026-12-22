// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Console_View.hpp"

#include "core/Console.hpp"

#include <imgui.h>

#include <algorithm>
#include <cstdio>
#include <string>

namespace engine
{

    void Console_View::draw (bool take_keyboard)
    {
        ImGui::SetNextItemWidth  (160.f);
        ImGui::InputTextWithHint ("##filter", "Filter", filter, sizeof(filter));
        ImGui::SameLine ();
        ImGui::Checkbox ("Only warnings and errors", &only_problems);
        ImGui::SameLine ();

        if (ImGui::SmallButton ("Clear")) log.clear ();

        ImGui::SameLine ();

        if (ImGui::SmallButton ("Copy"))
        {
            std::string text;
            for (const Log_History::Entry & entry : entries) text += entry.text + '\n';
            ImGui::SetClipboardText (text.c_str ());
        }

        draw_log ();

        // What the line can become, while it is being written.

        const std::vector< std::string > options = line[0] ? console.complete (line) : std::vector< std::string >{};

        std::string shown;
        for (std::size_t i = 0; i < options.size () && i < 8; ++i) shown += (i ? "   " : "") + options[i];
        if (options.size () > 8) shown += "   ...";

        ImGui::TextDisabled ("%s", line[0] ? shown.c_str () : "Write help to see the commands");

        const ImGuiInputTextFlags flags = ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackCompletion | ImGuiInputTextFlags_CallbackHistory;

        if (take_keyboard) ImGui::SetKeyboardFocusHere ();

        ImGui::SetNextItemWidth (-1.f);

        const bool entered = ImGui::InputText ("##line", line, sizeof(line), flags,
                                               [] (ImGuiInputTextCallbackData * data) { return static_cast< Console_View * >(data->UserData)->on_key (*data); }, this);

        if (!entered) return;

        if (line[0])
        {
            log    .add    (Log_History::Level::command, std::string("> ") + line);
            console.submit (line);
        }

        line[0]       = 0;
        history_place = -1;
        to_the_end    = true;

        ImGui::SetKeyboardFocusHere (-1);
    }

    void Console_View::draw_log ()
    {
        if (const std::uint64_t now = log.get_version (); now != version)
        {
            version = now;
            entries = log.get_entries ();
        }

        const float below = ImGui::GetTextLineHeightWithSpacing () + ImGui::GetFrameHeightWithSpacing ();

        if (ImGui::BeginChild ("log", { 0.f, -below }, ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar))
        {
            for (const Log_History::Entry & entry : entries)
            {
                const bool problem = entry.level == Log_History::Level::warning || entry.level == Log_History::Level::error;

                if (only_problems && !problem) continue;
                if (filter[0] && entry.text.find (filter) == std::string::npos) continue;

                const ImVec4 color = entry.level == Log_History::Level::error   ? ImVec4(1.f,  0.45f, 0.4f,  1.f)
                                   : entry.level == Log_History::Level::warning ? ImVec4(1.f,  0.8f,  0.35f, 1.f)
                                   : entry.level == Log_History::Level::command ? ImVec4(0.5f, 0.8f,  1.f,   1.f)
                                   :                                              ImVec4(0.8f, 0.8f,  0.8f,  1.f);

                ImGui::PushStyleColor (ImGuiCol_Text, color);
                ImGui::TextUnformatted (entry.text.c_str ());
                ImGui::PopStyleColor ();

                if (entry.count > 1) { ImGui::SameLine (); ImGui::TextDisabled ("x%u", entry.count); }
            }

            // Follows the new messages, unless the user has gone up to read.
            if (to_the_end || ImGui::GetScrollY () >= ImGui::GetScrollMaxY ()) ImGui::SetScrollHereY (1.f);

            to_the_end = false;
        }

        ImGui::EndChild ();
    }

    int Console_View::on_key (ImGuiInputTextCallbackData & data)
    {
        const auto replace = [&data] (const std::string & text)
        {
            data.DeleteChars (0, data.BufTextLen);
            data.InsertChars (0, text.c_str ());
        };

        if (data.EventFlag == ImGuiInputTextFlags_CallbackCompletion)
        {
            const std::vector< std::string > options = console.complete (data.Buf);

            if (options.empty ()) return 0;

            // As much as all of them have in common.
            std::string common = options.front ();

            for (const std::string & option : options)
            {
                common.erase (std::ranges::mismatch (common, option).in1, common.end ());
            }

            if (options.size () == 1) common += ' ';
            if (common.size () > std::size_t(data.BufTextLen)) replace (common);
        }

        if (data.EventFlag == ImGuiInputTextFlags_CallbackHistory)
        {
            const std::vector< std::string > & history = console.get_history ();

            if (data.EventKey == ImGuiKey_UpArrow) history_place = std::min (history_place + 1, int(history.size ()) - 1);
            else                                   history_place = std::max (history_place - 1, -1);

            replace (history_place < 0 ? std::string() : history[history.size () - 1 - std::size_t(history_place)]);
        }

        return 0;
    }

}
