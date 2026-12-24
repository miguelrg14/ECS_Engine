// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Console_View.hpp"

#include "core/Console.hpp"

#include "Widgets.hpp"

#include <algorithm>
#include <cstdio>
#include <string>

namespace engine
{

    void Console_View::draw (bool take_keyboard)
    {
        if (const std::uint64_t now = log.get_version (); now != version)
        {
            version = now;
            entries = log.get_entries ();
            counts.fill (0);

            for (const Log_History::Entry & entry : entries) counts[std::size_t(entry.level)] += entry.count;
        }

        // Each kind of message has a button with how many there are, which hides them.

        const auto kind = [this] (Log_History::Level level, Icon icon, Tint tint, const char * help)
        {
            const auto place = std::size_t(level);

            ImGui::PushID (int(place));

            if (ui::icon_button ("kind", icon, tint, help, !hidden[place])) hidden[place] = !hidden[place];

            ImGui::SameLine    (0.f, ui::em () * 0.2f);
            ImGui::AlignTextToFramePadding ();
            ImGui::TextColored (ui::color4 (tint, hidden[place] ? 0.4f : 1.f), "%u", counts[place]);
            ImGui::SameLine    ();
            ImGui::PopID       ();
        };

        kind (Log_History::Level::info,    Icon::info,    Tint::teal,   "Messages");
        kind (Log_History::Level::warning, Icon::warning, Tint::yellow, "Warnings");
        kind (Log_History::Level::error,   Icon::error,   Tint::red,    "Errors");

        const float buttons = ImGui::GetFrameHeight () * 2.f + ImGui::GetStyle ().ItemSpacing.x * 2.f;

        ImGui::SetNextItemWidth (std::max (ImGui::GetContentRegionAvail ().x - buttons, ui::em () * 4.f));
        ui::search ("filter", filter, sizeof(filter), "Search");
        ImGui::SameLine ();

        const bool copies = ui::icon_button ("copy", Icon::copy, Tint::blue, "Copy everything");

        ImGui::SameLine ();

        if (ui::icon_button ("clear", Icon::trash, Tint::red, "Clear")) log.clear ();

        if (copies)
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

        ImGui::PushFont     (ui::monospace (), 0.f);
        ImGui::TextDisabled ("%s", line[0] ? shown.c_str () : "Write help to see the commands. Tab completes, the arrows bring back the previous ones");

        const ImGuiInputTextFlags flags = ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackCompletion | ImGuiInputTextFlags_CallbackHistory;

        if (take_keyboard) ImGui::SetKeyboardFocusHere ();

        ImGui::AlignTextToFramePadding ();
        ImGui::TextColored             (ui::color4 (Tint::green), ">");
        ImGui::SameLine                (0.f, ui::em () * 0.4f);
        ImGui::SetNextItemWidth        (-1.f);

        const bool entered = ImGui::InputText ("##line", line, sizeof(line), flags,
                                               [] (ImGuiInputTextCallbackData * data) { return static_cast< Console_View * >(data->UserData)->on_key (*data); }, this);

        ImGui::PopFont ();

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
        const float below = ImGui::GetTextLineHeightWithSpacing () + ImGui::GetFrameHeightWithSpacing ();

        if (ImGui::BeginChild ("log", { 0.f, -below }, ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar))
        {
            ImGui::PushFont (ui::monospace (), ImGui::GetStyle ().FontSizeBase * 0.92f);

            for (const Log_History::Entry & entry : entries)
            {
                if (hidden[std::size_t(entry.level)]) continue;
                if (filter[0] && entry.text.find (filter) == std::string::npos) continue;

                const ImVec4 color = entry.level == Log_History::Level::error   ? ui::color4 (Tint::red)
                                   : entry.level == Log_History::Level::warning ? ui::color4 (Tint::yellow)
                                   : entry.level == Log_History::Level::command ? ui::color4 (Tint::green)
                                   :                                              ui::color4 (ui::theme ().text, 0.85f);

                ImGui::PushStyleColor (ImGuiCol_Text, color);
                ImGui::TextUnformatted (entry.text.c_str ());
                ImGui::PopStyleColor ();

                // A message with a file and a line takes to them.
                if (const auto place = ImGui::IsItemHovered () ? find_code_place (entry.text) : std::nullopt)
                {
                    const ImVec2 from = ImGui::GetItemRectMin (), to = ImGui::GetItemRectMax ();

                    ImGui::GetWindowDrawList ()->AddLine ({ from.x, to.y }, to, ImGui::GetColorU32 (color), ui::px (1.f));
                    ImGui::SetMouseCursor (ImGuiMouseCursor_Hand);
                    ImGui::SetTooltip     ("Click to open %s at line %d", place->file.c_str (), place->line);

                    if (ImGui::IsItemClicked () && open_place) open_place (*place);
                }

                if (entry.count > 1) { ImGui::SameLine (); ImGui::TextDisabled ("x%u", entry.count); }
            }

            // Follows the new messages, unless the user has gone up to read.
            if (to_the_end || ImGui::GetScrollY () >= ImGui::GetScrollMaxY ()) ImGui::SetScrollHereY (1.f);

            to_the_end = false;

            ImGui::PopFont ();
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
