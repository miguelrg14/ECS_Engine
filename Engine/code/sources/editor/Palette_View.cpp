// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Palette_View.hpp"

#include "Inspector_View.hpp"
#include "Look.hpp"
#include "Widgets.hpp"
#include "components/Scene_Folder.hpp"
#include "editor/Actions.hpp"
#include "editor/Editor.hpp"
#include "resources/Resource_Manager.hpp"
#include "scene/Type_Registry.hpp"
#include "systems/Debug_UI_System.hpp"

#include <imgui_internal.h>

#include <glm/common.hpp>
#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string_view>
#include <utility>

namespace engine
{

    namespace
    {

        constexpr const char * popup_name = "palette";

        struct Tab { const char * name; Icon icon; Tint tint; };

        constexpr Tab tabs[std::size_t(Palette_View::Kind::count)]
        {
            { "Everything", Icon::search, Tint::violet },
            { "Commands",   Icon::script, Tint::orange },
            { "Objects",    Icon::cube,   Tint::teal   },
            { "Assets",     Icon::assets, Tint::blue   },
        };

        /// A key as it is drawn on the keyboard. Returns its width.
        float draw_key (ImDrawList & list, const ImVec2 & corner, std::string_view name, float opacity = 1.f)
        {
            const float  em = ui::em ();
            const ImVec2 text = ImGui::CalcTextSize (name.data (), name.data () + name.size ());
            const ImVec2 to (corner.x + std::max (text.x + em * 0.7f, em * 1.5f), corner.y + em * 1.35f);

            list.AddRectFilled (corner, to, ui::color (ui::theme ().raised, opacity), em * 0.3f);
            list.AddRect       (corner, to, ui::color (ui::theme ().dim, 0.45f * opacity), em * 0.3f);
            list.AddText       ({ std::floor ((corner.x + to.x - text.x) * 0.5f), corner.y + (to.y - corner.y - text.y) * 0.5f },
                                ui::color (ui::theme ().text, opacity), name.data (), name.data () + name.size ());

            return to.x - corner.x;
        }

        /// The keys of a chord, one after another, ending at `right`. Returns where they start.
        float draw_chord (ImDrawList & list, float right, float top, std::string_view chord, float opacity)
        {
            const float em = ui::em ();

            while (!chord.empty ())
            {
                const std::size_t      plus = chord.rfind ('+');
                const std::string_view name = plus == std::string_view::npos ? chord : chord.substr (plus + 1);

                right -= std::max (ImGui::CalcTextSize (name.data (), name.data () + name.size ()).x + em * 0.7f, em * 1.5f);

                draw_key (list, { right, top }, name, opacity);

                right -= em * 0.2f;
                chord  = chord.substr (0, plus == std::string_view::npos ? 0 : plus);
            }

            return right;
        }

        /// A name with the letters that were searched over a mark of colour.
        void draw_name (ImDrawList & list, ImVec2 place, std::string_view name, const std::vector< std::size_t > & places, float opacity)
        {
            const Theme & theme = ui::theme ();

            for (std::size_t from = 0, next = 0; from < name.size ();)
            {
                const bool marked = next < places.size () && places[next] == from;

                std::size_t to = from;

                while (to < name.size () && (next < places.size () && places[next] == to) == marked)
                {
                    if (marked) ++next;
                    ++to;
                }

                if (marked) ImGui::PushFont (ui::bold (), 0.f);

                const ImVec2 size = ImGui::CalcTextSize (name.data () + from, name.data () + to);

                if (marked) list.AddRectFilled ({ place.x - 1.f, place.y }, { place.x + size.x + 1.f, place.y + size.y }, ui::color (theme.accent, 0.28f * opacity), ui::em () * 0.2f);

                list.AddText (place, ui::color (marked ? theme.accent : theme.text, opacity), name.data () + from, name.data () + to);

                if (marked) ImGui::PopFont ();

                place.x += size.x;
                from     = to;
            }
        }

        /// The gradient of the theme around the window, with a soft light outside.
        void draw_frame (ImDrawList & list, const ImVec2 & from, const ImVec2 & to, float round, bool moves)
        {
            const float time = moves ? float(std::fmod (ImGui::GetTime () * 0.08, 1.0)) : 0.f;

            std::vector< ImVec2 > points;

            // Around, from the top left, with every side in pieces so that each one has its colour.

            const auto line = [&] (ImVec2 a, ImVec2 b)
            {
                constexpr int parts = 24;
                for (int i = 0; i < parts; ++i) points.push_back ({ a.x + (b.x - a.x) * float(i) / parts, a.y + (b.y - a.y) * float(i) / parts });
            };

            const auto arc = [&] (ImVec2 center, float start)
            {
                constexpr int parts = 8;

                for (int i = 0; i < parts; ++i)
                {
                    const float angle = start + glm::half_pi< float >() * float(i) / parts;
                    points.push_back ({ center.x + std::cos (angle) * round, center.y + std::sin (angle) * round });
                }
            };

            const float half = glm::half_pi< float >();

            line ({ from.x + round, from.y }, { to.x - round, from.y });
            arc  ({ to.x - round, from.y + round }, -half);
            line ({ to.x, from.y + round }, { to.x, to.y - round });
            arc  ({ to.x - round, to.y - round }, 0.f);
            line ({ to.x - round, to.y }, { from.x + round, to.y });
            arc  ({ from.x + round, to.y - round }, half);
            line ({ from.x, to.y - round }, { from.x, from.y + round });
            arc  ({ from.x + round, from.y + round }, half * 2.f);

            const float em = ui::em ();

            list.PushClipRectFullScreen ();

            for (const auto & [width, opacity] : { std::pair{ 1.1f, 0.06f }, std::pair{ 0.6f, 0.14f }, std::pair{ 0.17f, 1.f } })
            {
                for (std::size_t i = 0; i < points.size (); ++i)
                {
                    const ImVec2 a = points[i], b = points[(i + 1) % points.size ()];

                    // There and back, so that the end meets the start.
                    const float turn  = std::fmod ((a.x - from.x) / (to.x - from.x) * 0.5f + time, 1.f);
                    const float place = 1.f - std::abs (turn * 2.f - 1.f);

                    list.AddLine (a, b, ui::color (ui::theme ().along_gradient (place), opacity), em * width);
                }
            }

            list.PopClipRect ();
        }

    }

    void Palette_View::run_chosen ()
    {
        if (chosen) std::exchange (chosen, nullptr) ();
    }

    std::string Palette_View::get_recent_key (const Entry & entry)
    {
        if (entry.source == Source::action) return "action:" + entry.id;
        if (entry.source == Source::asset ) return "asset:"  + entry.asset.path;

        return {};
    }

    void Palette_View::gather ()
    {
        entries.clear ();

        for (const Action & action : services.actions.get_all ())
        {
            if (action.id == "view.palette") continue;

            entries.push_back ({ Source::action, action.name, action.group, action.id, action.icon, action.tint });
        }

        // What can be added to what is selected.

        const Registry & registry = services.registry;
        const Entity     selected_entity = services.debug_ui.get_selected ();

        if (registry.valid (selected_entity))
        {
            const auto & components = services.types.components ();

            for (std::size_t i = 0; i < components.size (); ++i)
            {
                if (!components[i].is_offered || components[i].has (registry, selected_entity)) continue;

                const Look look = look_of_component (components[i].name);

                entries.push_back ({ Source::component, "Add " + to_label (components[i].name), "Component", {}, look.icon, look.tint, i });
            }

            const auto & scripts = services.types.scripts ();

            for (std::size_t i = 0; i < scripts.size (); ++i)
            {
                entries.push_back ({ Source::script, "Add " + to_label (scripts[i].name), "Script", {}, Icon::script, look_of_script (scripts[i].name).tint, i });
            }
        }

        services.registry.each ([this] (Entity entity)
        {
            const Look look = look_of (services.registry, entity);

            entries.push_back ({ Source::object, name_of (services.registry, entity), "Object", {}, look.icon, look.tint, 0, entity });
        });

        // It reads the disk: only here.
        for (const Asset & asset : list_assets (services.resources.get_root ()))
        {
            const Look look = look_of (asset.type);

            entries.push_back ({ Source::asset, asset.get_name (), asset.path, {}, look.icon, look.tint, 0, null_entity, asset });
        }
    }

    void Palette_View::search ()
    {
        searched = query;
        selected = 0;
        scrolls  = true;

        results.clear ();

        const auto & recent = workspace.get_preferences ().recent_choices;

        for (std::size_t i = 0; i < entries.size (); ++i)
        {
            const Entry & entry = entries[i];

            const bool wanted = kind == Kind::everything
                             || (kind == Kind::objects && entry.source == Source::object)
                             || (kind == Kind::assets  && entry.source == Source::asset )
                             || (kind == Kind::commands && entry.source != Source::object && entry.source != Source::asset);

            if (!wanted) continue;

            auto match = fuzzy_match (searched, entry.name);

            if (!match) continue;

            // The last ones that were chosen: first of all without a query, and between equals with one.
            if (const std::string key = get_recent_key (entry); !key.empty ())
            {
                if (const auto found = std::ranges::find (recent, key); found != recent.end ())
                {
                    match->score += searched.empty () ? int(recent.end () - found) : 1;
                }
            }

            results.push_back ({ i, std::move(*match) });
        }

        const std::size_t shown = std::min (results.size (), most_results);

        std::partial_sort (results.begin (), results.begin () + std::ptrdiff_t(shown), results.end (), [] (const Result & a, const Result & b)
        {
            return a.match.score != b.match.score ? a.match.score > b.match.score : a.entry < b.entry;
        });

        results.erase (results.begin () + std::ptrdiff_t(shown), results.end ());
    }

    bool Palette_View::choose (const Entry & entry)
    {
        if (entry.source == Source::action && !services.actions.can_run (entry.id)) return false;

        switch (entry.source)
        {
            case Source::action:
                services.actions.run_later (entry.id);
                break;

            case Source::component:
                chosen = [this, type = entry.type] { add_component (services, services.types.components ()[type]); };
                break;

            case Source::script:
                chosen = [this, type = entry.type] { add_script (services, services.types.scripts ()[type]); };
                break;

            case Source::object:
                chosen = [this, entity = entry.entity]
                {
                    if (!services.registry.valid (entity)) return;          // it may have died meanwhile

                    if (services.registry.has< Scene_Folder >(entity)) services.editor.select_folder (entity);
                    else                                               services.debug_ui.set_selected (entity);

                    services.editor.focus ();
                };
                break;

            case Source::asset:
                chosen = [this, asset = entry.asset] { workspace.use_asset (asset); };
                break;
        }

        if (const std::string key = get_recent_key (entry); !key.empty ())
        {
            put_first (workspace.get_preferences ().recent_choices, key, Preferences::most_choices);
            workspace.change_preferences ();
        }

        return true;
    }

    void Palette_View::draw ()
    {
        if (std::exchange (wants_open, false))
        {
            query[0]    = 0;
            kind        = Kind::everything;
            takes_focus = true;

            gather ();
            search ();

            ImGui::OpenPopup (popup_name);
        }

        if (!ImGui::IsPopupOpen (popup_name)) return;

        const ImGuiViewport & screen = *ImGui::GetMainViewport ();
        const Theme         & theme  = ui::theme ();
        const float           em     = ui::em ();
        const float           round  = em * 0.9f;

        ImGui::SetNextWindowViewport (screen.ID);
        ImGui::SetNextWindowPos      ({ screen.Pos.x + screen.Size.x * 0.5f, screen.Pos.y + screen.Size.y * 0.12f }, ImGuiCond_Always, { 0.5f, 0.f });
        ImGui::SetNextWindowSize     ({ std::min (em * 40.f, screen.Size.x * 0.9f), 0.f });

        ImGui::PushStyleVar   (ImGuiStyleVar_PopupRounding, round);
        ImGui::PushStyleVar   (ImGuiStyleVar_PopupBorderSize, 0.f);
        ImGui::PushStyleVar   (ImGuiStyleVar_WindowPadding, { em * 0.8f, em * 0.8f });
        ImGui::PushStyleColor (ImGuiCol_PopupBg, ui::color (glm::mix (theme.window, theme.raised, 0.25f)));

        // Without the navigation of ImGui, the arrows and Tab stay for the list.
        const bool visible = ImGui::BeginPopup (popup_name, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav);

        ImGui::PopStyleColor ();
        ImGui::PopStyleVar   (3);

        if (!visible) return;

        // The field would take the first Escape for itself.
        if (ImGui::IsKeyPressed (ImGuiKey_Escape, false)) ImGui::CloseCurrentPopup ();

        const std::size_t count = results.size ();
        const std::size_t page  = 8;
        const std::size_t before = selected;

        if (count)
        {
            if (ImGui::IsKeyPressed (ImGuiKey_DownArrow)) selected = (selected + 1) % count;
            if (ImGui::IsKeyPressed (ImGuiKey_UpArrow))   selected = (selected + count - 1) % count;
            if (ImGui::IsKeyPressed (ImGuiKey_PageDown))  selected = std::min (selected + page, count - 1);
            if (ImGui::IsKeyPressed (ImGuiKey_PageUp))    selected = selected > page ? selected - page : 0;
        }

        scrolls |= selected != before;

        if (ImGui::IsKeyPressed (ImGuiKey_Tab, false))
        {
            constexpr int kinds = int(Kind::count);

            kind        = Kind((int(kind) + (ImGui::GetIO ().KeyShift ? kinds - 1 : 1)) % kinds);
            takes_focus = true;
            search ();
        }

        draw_field  ();
        draw_tabs   ();
        draw_list   ();
        draw_footer ();

        const ImVec2 from = ImGui::GetWindowPos (), size = ImGui::GetWindowSize ();

        draw_frame (*ImGui::GetWindowDrawList (), from, { from.x + size.x, from.y + size.y }, round, !workspace.get_preferences ().less_motion);

        ImGui::EndPopup ();
    }

    void Palette_View::draw_field ()
    {
        const Theme & theme = ui::theme ();

        ImGui::PushFont (nullptr, ImGui::GetStyle ().FontSizeBase * 1.3f);

        const float  em      = ui::em ();
        const ImVec2 corner  = ImGui::GetCursorScreenPos ();
        const float  padding = em * 0.55f;

        ImGui::PushStyleVar   (ImGuiStyleVar_FrameRounding, em * 0.6f);
        ImGui::PushStyleVar   (ImGuiStyleVar_FramePadding, { em * 2.2f, padding });
        ImGui::PushStyleColor (ImGuiCol_FrameBg, ui::color (theme.deep));
        ImGui::PushStyleColor (ImGuiCol_FrameBgHovered, ui::color (theme.deep));
        ImGui::PushStyleColor (ImGuiCol_FrameBgActive, ui::color (theme.deep));

        if (takes_focus) ImGui::SetKeyboardFocusHere ();

        ImGui::SetNextItemWidth (-1.f);

        const bool entered = ImGui::InputTextWithHint ("##query", "Search a command, an object, an asset...", query, sizeof(query), ImGuiInputTextFlags_EnterReturnsTrue);

        if (ImGui::IsItemActive ()) takes_focus = false;

        const ImVec2 end = ImGui::GetItemRectMax ();

        ImGui::PopStyleColor (3);
        ImGui::PopStyleVar   (2);

        ui::draw_icon (*ImGui::GetWindowDrawList (), Icon::search, { corner.x + em * 0.65f, (corner.y + end.y - em) * 0.5f }, em, ui::color (theme.accent));

        ImGui::PopFont ();

        if (searched != query) search ();

        if (entered)
        {
            if (selected < results.size () && choose (entries[results[selected].entry])) ImGui::CloseCurrentPopup ();
            else takes_focus = true;                                        // Enter leaves the field
        }
    }

    void Palette_View::draw_tabs ()
    {
        const float em    = ui::em ();
        const float gap   = em * 0.4f;
        const float width = std::floor ((ImGui::GetContentRegionAvail ().x - gap * 3.f) / 4.f), height = std::floor (em * 1.9f);

        ImGui::Dummy ({ 0.f, em * 0.1f });

        for (std::size_t i = 0; i < std::size_t(Kind::count); ++i)
        {
            const Tab  & tab    = tabs[i];
            const bool   active = kind == Kind(i);
            const ImVec2 corner = ImGui::GetCursorScreenPos ();

            ImGui::PushID (int(i));

            if (ImGui::InvisibleButton ("tab", { width, height }))
            {
                kind        = Kind(i);
                takes_focus = true;
                search ();
            }

            ImGui::PopID ();

            ImDrawList & list = *ImGui::GetWindowDrawList ();

            const float opacity = active ? 1.f : ImGui::IsItemHovered () ? 0.3f : 0.13f;

            list.AddRectFilled (corner, { corner.x + width, corner.y + height }, ui::color (tab.tint, opacity), height * 0.5f);

            const ImU32 front = ui::color (active ? choose_text_color (ui::theme ().get (tab.tint)) : ui::theme ().text);
            const ImVec2 text = ImGui::CalcTextSize (tab.name);
            const float  left = corner.x + (width - text.x - em * 1.4f) * 0.5f;

            ui::draw_icon (list, tab.icon, { left, corner.y + (height - em) * 0.5f }, em, active ? front : ui::color (tab.tint));
            list.AddText  ({ left + em * 1.4f, corner.y + (height - text.y) * 0.5f }, front, tab.name);

            if (i + 1 < std::size_t(Kind::count)) ImGui::SameLine (0.f, gap);
        }

        ImGui::Dummy ({ 0.f, em * 0.1f });
    }

    void Palette_View::draw_list ()
    {
        const float em     = ui::em ();
        const float height = std::floor (em * 2.4f);

        ImGui::PushStyleVar (ImGuiStyleVar_ItemSpacing, { 0.f, 0.f });
        ImGui::BeginChild   ("rows", { 0.f, height * 9.f }, ImGuiChildFlags_None, ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoSavedSettings);

        if (results.empty ())
        {
            const char * const text = "Nothing matches";

            ImGui::SetCursorPos ({ (ImGui::GetWindowWidth () - ImGui::CalcTextSize (text).x) * 0.5f, height * 4.f });
            ImGui::TextDisabled ("%s", text);
        }

        if (std::exchange (scrolls, false))
        {
            const float top = height * float(selected), room = ImGui::GetWindowHeight ();

            if      (top < ImGui::GetScrollY ())                 ImGui::SetScrollY (top);
            else if (top + height > ImGui::GetScrollY () + room) ImGui::SetScrollY (top + height - room);
        }

        ImGuiListClipper clipper;
        clipper.Begin (int(results.size ()), height);

        while (clipper.Step ())
        {
            for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) draw_row (std::size_t(i), height);
        }

        ImGui::EndChild    ();
        ImGui::PopStyleVar ();
    }

    void Palette_View::draw_row (std::size_t index, float height)
    {
        const Result & result = results[index];
        const Entry  & entry  = entries[result.entry];
        const Theme  & theme  = ui::theme ();

        const float  em     = ui::em ();
        const float  width  = ImGui::GetContentRegionAvail ().x;
        const ImVec2 corner = ImGui::GetCursorScreenPos ();

        ImGui::PushID (int(index));
        const bool pressed = ImGui::InvisibleButton ("row", { width, height });
        ImGui::PopID ();

        // Only when the mouse moves, or it would take the selection from the keyboard.
        const ImVec2 moved = ImGui::GetIO ().MouseDelta;

        if (ImGui::IsItemHovered () && (moved.x != 0.f || moved.y != 0.f)) selected = index;

        if (pressed)
        {
            selected = index;

            if (choose (entry)) ImGui::CloseCurrentPopup ();
            else takes_focus = true;
        }

        ImDrawList & list = *ImGui::GetWindowDrawList ();

        const bool  action  = entry.source == Source::action;
        const float opacity = action && !services.actions.can_run (entry.id) ? 0.4f : 1.f;
        const bool  current = selected == index;

        if (current)
        {
            list.AddRectFilled (corner, { corner.x + width, corner.y + height }, ui::color (entry.tint, 0.17f), em * 0.5f);
            list.AddRectFilledMultiColor ({ corner.x + em * 0.1f, corner.y + em * 0.45f }, { corner.x + em * 0.32f, corner.y + height - em * 0.45f },
                                          ui::color (theme.gradient[0]), ui::color (theme.gradient[0]), ui::color (theme.gradient[2]), ui::color (theme.gradient[2]));
        }

        // The icon, on a square of its colour.

        const float  chip = std::floor (height * 0.74f);
        const ImVec2 at (corner.x + em * 0.65f, corner.y + (height - chip) * 0.5f);

        list.AddRectFilled (at, { at.x + chip, at.y + chip }, ui::color (entry.tint, (current ? 0.34f : 0.18f) * opacity), em * 0.45f);
        ui::draw_icon      (list, entry.icon, { at.x + chip * 0.2f, at.y + chip * 0.2f }, chip * 0.6f, ui::color (entry.tint, opacity));

        // At the right: its keys, if it is on, and where it is from.

        const float key_top = corner.y + (height - em * 1.35f) * 0.5f;
        const float text_y  = corner.y + (height - ImGui::GetTextLineHeight ()) * 0.5f;

        float right = corner.x + width - em * 0.6f;

        if (action)
        {
            right = draw_chord (list, right, key_top, services.actions.get_keys (entry.id), opacity);

            const Action * const found = services.actions.find (entry.id);

            if (found && found->is_on && found->is_on ())
            {
                const float side = em * 0.35f;

                right -= em * 0.9f;
                list.AddCircleFilled ({ right + side, corner.y + height * 0.5f }, side, ui::color (Tint::green, opacity));
            }
        }

        const float left       = at.x + chip + em * 0.7f;
        const float name_width = ImGui::CalcTextSize (entry.name.c_str ()).x;
        const float room       = right - em - left - name_width - em;

        if (room > em * 3.f)
        {
            const float detail = std::min (ImGui::CalcTextSize (entry.detail.c_str ()).x, room);

            list.PushClipRect ({ right - em * 0.5f - detail, corner.y }, { right - em * 0.5f, corner.y + height }, true);
            list.AddText      ({ right - em * 0.5f - detail, text_y }, ui::color (theme.dim, opacity), entry.detail.c_str ());
            list.PopClipRect  ();
        }

        list.PushClipRect ({ left, corner.y }, { right - em * 0.3f, corner.y + height }, true);
        draw_name         (list, { left, text_y }, entry.name, result.match.places, opacity);
        list.PopClipRect  ();
    }

    void Palette_View::draw_footer ()
    {
        const float em = ui::em ();

        ImGui::Dummy ({ 0.f, em * 0.15f });

        ImDrawList & list   = *ImGui::GetWindowDrawList ();
        const ImVec2 corner = ImGui::GetCursorScreenPos ();
        const float  width  = ImGui::GetContentRegionAvail ().x;

        ui::draw_gradient (list, corner, { corner.x + width, corner.y + std::max (em * 0.12f, 1.f) }, 0.8f);

        const float top = corner.y + em * 0.6f, text_y = top + (em * 1.35f - ImGui::GetTextLineHeight ()) * 0.5f;

        float x = corner.x;

        const auto part = [&] (std::initializer_list< const char * > keys, const char * what)
        {
            for (const char * key : keys) x += draw_key (list, { x, top }, key) + em * 0.2f;

            list.AddText ({ x + em * 0.2f, text_y }, ui::color (ui::theme ().dim), what);
            x += ImGui::CalcTextSize (what).x + em * 1.4f;
        };

        part ({ "Up", "Down" }, "move");
        part ({ "Enter" },      "run");
        part ({ "Tab" },        "next list");
        part ({ "Esc" },        "close");

        char count[32];
        std::snprintf (count, sizeof(count), results.size () == most_results ? "first %zu" : "%zu found", results.size ());

        list.AddText ({ corner.x + width - ImGui::CalcTextSize (count).x, text_y }, ui::color (ui::theme ().dim), count);

        ImGui::Dummy ({ width, em * 2.f });
    }

}
