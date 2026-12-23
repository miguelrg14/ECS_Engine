// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Notices.hpp"

#include "Widgets.hpp"

#include <imgui_internal.h>

#include <algorithm>
#include <utility>

namespace engine
{

    void Notices::add (Icon icon, Tint tint, std::string text, std::function< void () > on_click)
    {
        const auto same = std::ranges::find (notices, text, &Notice::text);

        if (same != notices.end ())
        {
            ++same->count;
            same->age      = std::min (same->age, arrival);         // without coming in again
            same->on_click = std::move(on_click);
            return;
        }

        notices.push_back ({ icon, tint, std::move(text), std::move(on_click) });

        if (notices.size () > most) notices.erase (notices.begin ());
    }

    void Notices::update (float delta_time)
    {
        for (Notice & notice : notices) notice.age += delta_time;

        std::erase_if (notices, [] (const Notice & notice) { return notice.age >= life; });
    }

    float Notices::opacity_at (float age)
    {
        return std::clamp (std::min (age / arrival, (life - age) / leaving), 0.f, 1.f);
    }

    float Notices::slide_at (float age)
    {
        const float left = std::clamp (1.f - age / arrival, 0.f, 1.f);

        return left * left;                                         // slower as it arrives
    }

    bool Notices::draw (bool less_motion)
    {
        if (notices.empty ()) return false;

        const float em = ui::em (), width = em * 22.f, pad = em * 0.7f;

        const ImGuiViewport & screen = *ImGui::GetMainViewport ();

        ImGui::SetNextWindowViewport (screen.ID);
        ImGui::SetNextWindowPos      ({ screen.WorkPos.x + screen.WorkSize.x - pad, screen.WorkPos.y + screen.WorkSize.y - pad }, ImGuiCond_Always, { 1.f, 1.f });

        constexpr ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoDocking
                                         | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground;

        ImGui::PushStyleVar (ImGuiStyleVar_WindowPadding, { 0.f, 0.f });

        const bool visible = ImGui::Begin ("##notices", nullptr, flags);

        ImGui::PopStyleVar ();

        std::function< void () > pressed_one;
        bool        wants_console = false;
        std::size_t gone          = notices.size ();

        if (visible)
        {
            // Over the windows, but not over a list or a question.
            if (!ImGui::IsPopupOpen (nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) ImGui::BringWindowToDisplayFront (ImGui::GetCurrentWindow ());

            ImDrawList & list = *ImGui::GetWindowDrawList ();

            const float text_left = em * 2.6f, room = width - text_left - em * 2.4f, round = ImGui::GetStyle ().PopupRounding;

            for (std::size_t i = 0; i < notices.size (); ++i)
            {
                Notice & notice = notices[i];

                // Three lines at most; the whole text is in the console.
                const ImVec2 text   = ImGui::CalcTextSize (notice.text.c_str (), nullptr, false, room);
                const float  lines  = std::min (text.y, ImGui::GetTextLineHeight () * 3.f);
                const float  height = std::max (lines + em * 1.2f, em * 2.6f);

                const ImVec2 corner = ImGui::GetCursorScreenPos ();

                ImGui::PushID (notice.text.c_str ());
                const bool pressed = ImGui::InvisibleButton ("notice", { width, height });
                ImGui::PopID ();

                const bool hovered = ImGui::IsItemHovered ();

                // It waits while it is being read.
                if (hovered) notice.age = std::min (notice.age, arrival);

                if (pressed)
                {
                    gone = i;
                    if (notice.on_click) pressed_one = notice.on_click;
                    else                 wants_console = true;
                }

                const float opacity = opacity_at (notice.age);
                const float shift   = less_motion ? 0.f : slide_at (notice.age) * (width + pad);

                const ImVec2 from (corner.x + shift, corner.y), to (from.x + width, from.y + height);

                const glm::vec3 & tone = ui::theme ().get (notice.tint);

                list.PushClipRectFullScreen ();

                list.AddRectFilled (from, to, ui::color (ui::theme ().raised, opacity), round);
                list.AddRectFilled (from, to, ui::color (tone, (hovered ? 0.24f : 0.12f) * opacity), round);
                list.AddRect       (from, to, ui::color (tone, (hovered ? 1.f : 0.65f) * opacity), round, ui::px (1.f));
                list.AddRectFilled (from, { from.x + em * 0.35f, to.y }, ui::color (tone, opacity), round, ImDrawFlags_RoundCornersLeft);

                ui::draw_icon (list, notice.icon, { from.x + em * 0.95f, from.y + (height - em * 1.15f) * 0.5f }, em * 1.15f, ui::color (tone, opacity));

                const ImVec2 place (from.x + text_left, from.y + (height - lines) * 0.5f);
                const ImVec4 clip  (place.x, place.y, place.x + room, place.y + lines);

                list.AddText (nullptr, 0.f, place, ui::color (ui::theme ().text, opacity), notice.text.c_str (), nullptr, room, &clip);

                if (notice.count > 1)
                {
                    const std::string times = "x" + std::to_string (notice.count);
                    const ImVec2      size  = ImGui::CalcTextSize (times.c_str ());

                    list.AddText ({ to.x - size.x - em * 0.7f, from.y + (height - size.y) * 0.5f }, ui::color (ui::theme ().dim, opacity), times.c_str ());
                }

                list.PopClipRect ();
            }
        }

        ImGui::End ();

        if (gone < notices.size ()) notices.erase (notices.begin () + std::ptrdiff_t(gone));

        // At the end: it may add another notice.
        if (pressed_one) pressed_one ();

        return wants_console;
    }

}
