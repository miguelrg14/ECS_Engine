// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Preferences_View.hpp"

#include "Fuzzy_Search.hpp"
#include "Theme_Library.hpp"
#include "Widgets.hpp"
#include "core/Log.hpp"
#include "core/Platform.hpp"
#include "core/Project.hpp"

#include <glm/geometric.hpp>

#include <imgui_internal.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <utility>
#include <vector>

namespace engine
{

    namespace
    {

        using Page = Preferences_View::Page;

        struct Page_Info { const char * name, * help; Icon icon; Tint tint; };

        constexpr Page_Info pages[std::size_t(Page::count)]
        {
            { "Appearance",    "A theme, the size of everything and its shape",     Icon::eye,     Tint::teal   },
            { "Your theme",    "Make one of your own. It is seen while you do it",  Icon::palette, Tint::pink   },
            { "Keys",          "Click the keys of anything to change them",         Icon::button,  Tint::yellow },
            { "Layouts",       "Where the windows are",                             Icon::layout,  Tint::violet },
            { "Code editor",   "The program that opens scripts and shaders",        Icon::script,  Tint::red    },
        };

        bool matches (std::string_view filter, std::string_view text) { return filter.empty () || fuzzy_match (filter, text).has_value (); }

        /// A title of a part of a page, in bold, with a line of the gradient under it.
        void section (const char * title)
        {
            const float em = ui::em ();

            ImGui::Dummy    ({ 0.f, em * 0.4f });
            ImGui::PushFont (ui::bold (), ImGui::GetStyle ().FontSizeBase * 1.15f);
            ImGui::TextUnformatted (title);
            ImGui::PopFont  ();

            const ImVec2 corner = ImGui::GetCursorScreenPos ();

            ui::draw_gradient (*ImGui::GetWindowDrawList (), corner, { corner.x + em * 3.f, corner.y + ui::px (3.f) });
            ImGui::Dummy      ({ 0.f, em * 0.5f });
        }

        /// The editor in small, with the colours of a theme: its paint, a list, its tints, a field and a button.
        void draw_miniature (ImDrawList & list, const Theme & theme, const ImVec2 & from, const ImVec2 & to)
        {
            const float width = to.x - from.x, height = to.y - from.y, round = width * 0.045f * ui::roundness ();

            const auto at   = [&] (float x, float y) { return ImVec2(std::round (from.x + width * x), std::round (from.y + height * y)); };
            const auto box  = [&] (float x, float y, float right, float bottom, const glm::vec3 & color, float corners)
            {
                list.AddRectFilled (at (x, y), at (right, bottom), ui::color (color), corners);
            };

            box (0.f, 0.f, 1.f, 1.f, theme.deep, round);

            ui::draw_paint (list, from, at (1.f, 0.36f), theme, 0.9f, round, ImDrawFlags_RoundCornersTop);

            // The list of objects, with one selected.

            box (0.035f, 0.42f, 0.29f, 0.94f, theme.window, round * 0.5f);

            static constexpr Tint  marks  [4] { Tint::teal, Tint::blue, Tint::yellow, Tint::pink };
            static constexpr float lengths[4] { 0.105f, 0.132f, 0.088f, 0.114f };

            for (std::size_t line = 0; line < 4; ++line)
            {
                const float y = 0.48f + float(line) * 0.105f;

                box (0.07f, y, 0.10f, y + 0.055f, theme.get (marks[line]), 2.f);
                box (0.12f, y, 0.12f + lengths[line], y + 0.055f, line == 1 ? theme.text : theme.dim, 2.f);
            }

            // The tints.

            box (0.32f, 0.42f, 0.965f, 0.70f, theme.window, round * 0.5f);

            for (std::size_t i = 0; i < tint_count; ++i)
            {
                list.AddCircleFilled (at (0.375f + float(i) * 0.0765f, 0.56f), width * 0.027f, ui::color (theme.tints[i]));
            }

            // A field and a button.

            box (0.32f, 0.77f, 0.65f, 0.94f, theme.raised, round * 0.5f);

            ui::draw_fade (list, at (0.675f, 0.77f), at (0.965f, 0.94f), theme.get (Tint::pink), melted (theme, Tint::pink), round * 0.5f);
        }

        /// The names of the keys of a chord: "Ctrl+Shift+S" are three.
        std::vector< std::string > split_keys (std::string_view text)
        {
            std::vector< std::string > keys;

            for (std::size_t plus = text.find ('+'); plus != std::string_view::npos && plus > 0 && plus + 1 < text.size (); plus = text.find ('+'))
            {
                keys.emplace_back (text.substr (0, plus));
                text.remove_prefix (plus + 1);
            }

            if (!text.empty ()) keys.emplace_back (text);
            return keys;
        }

        /// Draws the keys as in a keyboard. True if they are pressed.
        bool keycaps (const char * id, const std::string & text, const char * empty)
        {
            const float em = ui::em (), height = ImGui::GetFrameHeight (), pad = em * 0.45f, gap = em * 0.25f;

            const std::vector< std::string > keys = text.empty () ? std::vector< std::string > { empty } : split_keys (text);

            float width = 0.f;

            for (const std::string & key : keys) width += std::max (ImGui::CalcTextSize (key.c_str ()).x + pad * 2.f, height) + gap;

            const ImVec2 corner  = ImGui::GetCursorScreenPos ();
            const bool   pressed = ImGui::InvisibleButton (id, { width, height });
            const bool   hovered = ImGui::IsItemHovered ();

            ImDrawList & list  = *ImGui::GetWindowDrawList ();
            const float  round = em * 0.3f * ui::roundness ();

            float x = corner.x;

            for (const std::string & key : keys)
            {
                const ImVec2 size = ImGui::CalcTextSize (key.c_str ());
                const float  wide = std::max (size.x + pad * 2.f, height);
                const ImVec2 from (x, corner.y), to (x + wide, corner.y + height);

                if (text.empty ())
                {
                    list.AddRect (from, to, ui::color (hovered ? ui::theme ().accent : ui::theme ().dim, hovered ? 1.f : 0.4f), round);
                }
                else
                {
                    list.AddRectFilled (from, to, ui::color (ui::theme ().dim, 0.55f), round);
                    list.AddRectFilled (from, { to.x, to.y - ui::px (3.f) }, ui::color (ui::theme ().raised), round);
                    list.AddRect       (from, to, ui::color (hovered ? ui::theme ().accent : ui::theme ().dim, hovered ? 1.f : 0.5f), round);
                }

                list.AddText ({ x + (wide - size.x) * 0.5f, corner.y + (height - size.y) * 0.5f - ui::px (1.f) }, ui::color (text.empty () ? ui::theme ().dim : ui::theme ().text), key.c_str ());

                x += wide + gap;
            }

            return pressed;
        }

        /// Where each window goes in a ready-made layout, as parts of the whole.
        void draw_layout_picture (ImDrawList & list, Workspace::Layout layout, const ImVec2 & from, const ImVec2 & to)
        {
            struct Box { float x, y, right, bottom; Workspace::Panel panel; };

            using P = Workspace::Panel;

            static const std::vector< Box > pictures[std::size_t(Workspace::Layout::count)]
            {
                { { 0.f, 0.f, 0.23f, 1.f, P::hierarchy }, { 0.23f, 0.f, 0.77f, 0.7f, P::scene }, { 0.23f, 0.7f, 0.77f, 1.f, P::assets }, { 0.77f, 0.f, 1.f, 1.f, P::inspector } },
                { { 0.f, 0.f, 0.75f, 1.f, P::scene }, { 0.75f, 0.f, 1.f, 0.38f, P::hierarchy }, { 0.75f, 0.38f, 1.f, 1.f, P::inspector } },
                { { 0.f, 0.f, 0.27f, 1.f, P::assets }, { 0.27f, 0.f, 0.69f, 1.f, P::scene }, { 0.69f, 0.f, 1.f, 0.7f, P::world }, { 0.69f, 0.7f, 1.f, 1.f, P::hierarchy } },
                { { 0.f, 0.f, 0.19f, 0.58f, P::hierarchy }, { 0.19f, 0.f, 0.74f, 0.58f, P::scene }, { 0.74f, 0.f, 1.f, 0.58f, P::stats }, { 0.f, 0.58f, 0.6f, 1.f, P::profiler }, { 0.6f, 0.58f, 1.f, 1.f, P::console } },
                { { 0.f, 0.f, 1.f, 1.f, P::scene } },
            };

            const float width = to.x - from.x, height = to.y - from.y, gap = ui::px (1.5f);

            for (const Box & box : pictures[std::size_t(layout)])
            {
                const ImVec2 a (from.x + width * box.x + gap, from.y + height * box.y + gap), b (from.x + width * box.right - gap, from.y + height * box.bottom - gap);

                list.AddRectFilled (a, b, ui::color (Workspace::tint_of (box.panel), 0.3f), ui::px (3.f) * ui::roundness ());

                const float picture = std::min (ui::em (), std::min (b.x - a.x, b.y - a.y) * 0.7f);

                ui::draw_icon (list, Workspace::icon_of (box.panel), { (a.x + b.x - picture) * 0.5f, (a.y + b.y - picture) * 0.5f }, picture, ui::color (Workspace::tint_of (box.panel)));
            }
        }

        /// As many columns of that width as fit.
        int columns_of (float width) { return std::max (int((ImGui::GetContentRegionAvail ().x + ImGui::GetStyle ().ItemSpacing.x) / (width + ImGui::GetStyle ().ItemSpacing.x)), 1); }

    }

    void Preferences_View::open (Page wanted)
    {
        page        = wanted;
        is_open     = true;
        wants_focus = true;
        query[0]    = 0;
    }

    void Preferences_View::draw ()
    {
        if (!is_open)
        {
            stop_preview ();
            capturing.clear ();
            return;
        }

        const float em = ui::em ();

        const ImGuiViewport & screen = *ImGui::GetMainViewport ();

        const ImVec2 size (std::min (em * 58.f, screen.WorkSize.x * 0.94f), std::min (em * 40.f, screen.WorkSize.y * 0.94f));

        ImGui::SetNextWindowSize            (size, ImGuiCond_Appearing);
        ImGui::SetNextWindowPos             (screen.GetCenter (), ImGuiCond_Appearing, { 0.5f, 0.5f });
        ImGui::SetNextWindowSizeConstraints ({ std::min (em * 34.f, size.x), std::min (em * 20.f, size.y) }, { FLT_MAX, FLT_MAX });

        if (std::exchange (wants_focus, false)) ImGui::SetNextWindowFocus ();

        if (ui::begin_panel ("Preferences", Icon::palette, Tint::pink, &is_open, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings))
        {
            draw_header ();

            ImGui::BeginChild ("pages", { em * 12.5f, 0.f });
            draw_sidebar ();
            ImGui::EndChild ();

            ImGui::SameLine (0.f, em);

            ImGui::PushStyleVar (ImGuiStyleVar_WindowPadding, { em * 0.6f, em * 0.3f });
            ImGui::BeginChild   (query[0] ? "found" : pages[std::size_t(page)].name, { 0.f, 0.f }, ImGuiChildFlags_AlwaysUseWindowPadding);
            ImGui::PopStyleVar  ();

            if      (query[0])                 draw_search     ();
            else if (page == Page::appearance) draw_appearance ();
            else if (page == Page::theme)      draw_theme      ();
            else if (page == Page::keys)       draw_keys       ();
            else if (page == Page::layouts)    draw_layouts    ();
            else                               draw_code       ();

            ImGui::EndChild ();

            draw_capture ();
        }

        ui::end_panel ();

        // The colours of a theme that is being made are only for its page.

        if (is_open && page == Page::theme && !query[0]) show_preview ();
        else                                             stop_preview ();
    }

    /// Paint with the name of the page on glass.
    void Preferences_View::draw_header ()
    {
        const float  em     = ui::em ();
        const float  height = ui::paint_header (em * 4.6f, 0.42f);
        const ImVec2 corner (ImGui::GetCursorScreenPos ().x, ImGui::GetCurrentWindow ()->InnerRect.Min.y);
        ImDrawList & list   = *ImGui::GetWindowDrawList ();

        const Page_Info &  info = pages[std::size_t(page)];
        const char * const name = query[0] ? "Search" : info.name;

        ImGui::PushFont (ui::bold (), ImGui::GetStyle ().FontSizeBase * 1.25f);

        const ImVec2 text = ImGui::CalcTextSize (name);

        ui::draw_glass (list, { corner.x, corner.y + em * 0.7f }, { corner.x + text.x + em * 3.8f, corner.y + em * 3.2f }, em * 0.7f * ui::roundness ());
        ui::draw_icon  (list, query[0] ? Icon::search : info.icon, { corner.x + em * 0.9f, corner.y + em * 1.3f }, em * 1.3f, ui::color (query[0] ? Tint::pink : info.tint));
        list.AddText   ({ corner.x + em * 2.8f, corner.y + em * 1.95f - text.y * 0.5f }, ui::color (ui::theme ().text), name);

        ImGui::PopFont ();

        ImGui::Dummy ({ 0.f, height - em * 1.2f });
    }

    void Preferences_View::draw_sidebar ()
    {
        const float em = ui::em ();

        ImGui::SetNextItemWidth (-FLT_MIN);
        ui::search ("search", query, sizeof(query), "Search");
        ImGui::Dummy ({ 0.f, em * 0.5f });

        for (std::size_t i = 0; i < std::size_t(Page::count); ++i)
        {
            const Page_Info & info     = pages[i];
            const bool        selected = !query[0] && page == Page(i);
            const ImVec2      corner   = ImGui::GetCursorScreenPos ();
            const float       width    = ImGui::GetContentRegionAvail ().x, height = em * 2.5f, round = ImGui::GetStyle ().FrameRounding;

            ImGui::PushID (int(i));

            if (ImGui::InvisibleButton ("page", { width, height })) { page = Page(i); query[0] = 0; }

            const float light = ui::animate (ImGui::GetItemID (), ImGui::IsItemHovered () && !selected ? 0.1f : 0.f);

            ImGui::PopID ();

            ImDrawList & list = *ImGui::GetWindowDrawList ();

            if      (selected)    ui::draw_chosen_row (list, corner, { corner.x + width, corner.y + height }, info.tint, round);
            else if (light > 0.f) list.AddRectFilled  (corner, { corner.x + width, corner.y + height }, ui::color (info.tint, light), round);

            ui::draw_icon (list, info.icon, { corner.x + em * 0.8f, corner.y + (height - em * 1.2f) * 0.5f }, em * 1.2f, ui::color (info.tint));

            ImGui::PushFont (selected ? ui::bold () : nullptr, 0.f);
            list.AddText    ({ corner.x + em * 2.7f, corner.y + (height - ImGui::GetTextLineHeight ()) * 0.5f }, ui::color (ui::theme ().text), info.name);
            ImGui::PopFont  ();
        }

        ImGui::Dummy ({ 0.f, em });
        ui::hint     ("The same in every project.");
    }

    // ------------------------------------------------------------------------
    // Appearance

    void Preferences_View::draw_appearance ()
    {
        ui::hint (pages[std::size_t(Page::appearance)].help);
        section  ("Theme");
        draw_theme_cards ({});
        section  ("Size and shape");
        draw_shape ({});
    }

    void Preferences_View::draw_theme_cards (std::string_view filter)
    {
        const float em = ui::em (), width = em * 12.5f, picture = em * 7.4f, height = picture + em * 1.8f;

        const std::string current = workspace.get_preferences ().theme;
        const int         columns = columns_of (width);

        std::string chosen;
        int         place = 0;

        const auto card = [&] (const char * id) -> std::pair< ImVec2, bool >
        {
            if (place++ % columns) ImGui::SameLine ();

            const ImVec2 corner = ImGui::GetCursorScreenPos ();

            return { corner, ImGui::InvisibleButton (id, { width, height }) };
        };

        const auto label = [&] (const ImVec2 & corner, const char * name, const char * mark)
        {
            ImDrawList & list = *ImGui::GetWindowDrawList ();
            const float  y    = corner.y + picture + (height - picture - ImGui::GetTextLineHeight ()) * 0.5f;

            list.PushClipRect (corner, { corner.x + width, corner.y + height }, true);
            list.AddText      ({ corner.x + em * 0.2f, y }, ui::color (ui::theme ().text), name);
            if (mark) list.AddText ({ corner.x + width - ImGui::CalcTextSize (mark).x - em * 0.2f, y }, ui::color (ui::theme ().dim), mark);
            list.PopClipRect  ();
        };

        const auto & all = themes.get_all ();

        for (std::size_t i = 0; i < all.size (); ++i)
        {
            const Theme & theme = all[i];

            if (!matches (filter, theme.name + " theme")) continue;

            ImGui::PushID (int(i));

            const auto [corner, pressed] = card ("theme");

            if (pressed) chosen = theme.name;

            ImDrawList & list = *ImGui::GetWindowDrawList ();
            const ImVec2 to (corner.x + width, corner.y + picture);

            draw_miniature (list, theme, corner, to);

            if (theme.name == current) ui::draw_glow_frame (list, corner, to, width * 0.04f * ui::roundness (), true, em * 0.5f, false);
            else                       list.AddRect (corner, to, ui::color (ImGui::IsItemHovered () ? ui::theme ().accent : ui::theme ().raised), width * 0.04f * ui::roundness (), ui::px (ImGui::IsItemHovered () ? 2.f : 1.f));

            label (corner, theme.name.c_str (), themes.is_own (theme.name) ? "yours" : nullptr);

            ImGui::PopID ();
        }

        if (filter.empty ())
        {
            const auto [corner, pressed] = card ("make");

            if (pressed) page = Page::theme;

            ImDrawList & list = *ImGui::GetWindowDrawList ();
            const ImVec2 to (corner.x + width, corner.y + picture);

            ui::draw_gradient (list, corner, to, ui::theme (), ImGui::IsItemHovered () ? 0.4f : 0.2f, width * 0.04f * ui::roundness ());
            list.AddRect      (corner, to, ui::color (ui::theme ().accent, 0.7f), width * 0.04f * ui::roundness ());
            ui::draw_icon     (list, Icon::plus, { corner.x + (width - em * 2.6f) * 0.5f, corner.y + (picture - em * 2.6f) * 0.5f }, em * 2.6f, ui::color (ui::theme ().text));

            label (corner, "Make your own", nullptr);
        }

        if (!chosen.empty ()) workspace.set_theme (chosen);
    }

    void Preferences_View::draw_shape (std::string_view filter)
    {
        Preferences & preferences = workspace.get_preferences ();

        const float em = ui::em ();

        ImGui::PushItemWidth (em * 20.f);

        if (matches (filter, "Size of everything, text zoom scale"))
        {
            const bool held = ImGui::GetStateStorage ()->GetBool (ImGui::GetID ("size held"));

            if (!held) size_shown = preferences.scale * 100.f;

            ui::slider ("Size", size_shown, 70.f, 200.f, "%.0f %%");

            ImGui::GetStateStorage ()->SetBool (ImGui::GetID ("size held"), ImGui::IsItemActive ());

            // Not while it moves: the window would run away from the mouse.
            if (ImGui::IsItemDeactivatedAfterEdit ()) workspace.set_scale (std::clamp (size_shown, 70.f, 200.f) / 100.f);
        }

        if (matches (filter, "Corners, round or square"))
        {
            float corners = preferences.corners * 100.f;

            if (ui::slider ("Corners", corners, 0.f, 160.f, "%.0f %%"))
            {
                preferences.corners = std::clamp (corners / 100.f, 0.f, 1.6f);
                workspace.change_preferences ();
            }
        }

        if (matches (filter, "Spacing, space between things, compact"))
        {
            float spacing = preferences.spacing * 100.f;

            if (ui::slider ("Spacing", spacing, 70.f, 140.f, "%.0f %%"))
            {
                preferences.spacing = std::clamp (spacing / 100.f, 0.7f, 1.4f);
                workspace.change_preferences ();
            }
        }

        if (matches (filter, "Less motion, animations still"))
        {
            if (ui::toggle ("Less motion", preferences.less_motion)) workspace.change_preferences ();
        }

        ImGui::PopItemWidth ();

        if (filter.empty ())
        {
            ui::hint     ("Less motion keeps still what moves on its own: borders, switches and notices.");
            ImGui::Dummy ({ 0.f, em * 0.3f });

            if (ui::big_button ("Back to normal", Icon::undo, Tint::orange, { em * 12.f, em * 1.9f }))
            {
                preferences.scale = preferences.corners = preferences.spacing = 1.f;
                preferences.less_motion = false;
                workspace.change_preferences ();
            }
        }
    }

    // ------------------------------------------------------------------------
    // A theme of one's own

    void Preferences_View::start_draft ()
    {
        based_on = workspace.get_preferences ().theme;

        const Theme & theme = themes.find (based_on);

        draft    = theme;
        original = themes.is_own (theme.name) ? theme.name : "";

        // The ones of the editor stay as they are: a copy is edited.
        if (original.empty ()) draft->name = themes.find_free_name ("My " + theme.name);

        std::snprintf (theme_name, sizeof(theme_name), "%s", draft->name.c_str ());

        makes_light = theme.is_light ();
        seed        = theme.accent;
        is_dirty    = false;

        stop_preview ();
    }

    void Preferences_View::change_draft (const Theme & theme)
    {
        draft        = theme;
        is_dirty     = true;
        is_previewed = false;                               // again, with the new colours
    }

    void Preferences_View::inspire (bool from_seed)
    {
        static constexpr const char * hues[] { "Coral", "Amber", "Honey", "Lime", "Mint", "Lagoon", "Sky", "Cobalt", "Iris", "Orchid", "Peony", "Rose" };

        float hue = 0.f, saturation = 0.f, value = 0.f;

        if (!from_seed)
        {
            std::uniform_real_distribution< float > part (0.f, 1.f);

            hue = part (random);
            ImGui::ColorConvertHSVtoRGB (hue, 0.55f + part (random) * 0.35f, 1.f, seed.r, seed.g, seed.b);
        }

        ImGui::ColorConvertRGBtoHSV (seed.r, seed.g, seed.b, hue, saturation, value);

        const std::string name = std::string(hues[std::size_t(hue * 12.f) % 12]) + (makes_light ? " morning" : " night");

        original.clear ();                                  // a new one, not over the one that was being edited

        change_draft (make_theme (themes.find_free_name (name), seed, makes_light));

        std::snprintf (theme_name, sizeof(theme_name), "%s", draft->name.c_str ());
    }

    void Preferences_View::show_preview ()
    {
        if (!draft || !is_dirty || is_previewed) return;

        // With text that cannot be seen there would be no way to put it right.
        is_toned_down = compute_contrast (draft->text, draft->window) < 3.f || compute_contrast (draft->text, draft->raised) < 2.f;

        workspace.preview_theme (is_toned_down ? fix_contrast (*draft) : *draft);
        is_previewed = true;
    }

    void Preferences_View::stop_preview ()
    {
        if (!is_previewed) return;

        workspace.preview_theme (std::nullopt);
        is_previewed = false;
    }

    void Preferences_View::draw_theme ()
    {
        // Choosing another theme somewhere else starts again from it, if nothing was changed.
        if (!draft || (!is_dirty && based_on != workspace.get_preferences ().theme)) start_draft ();

        const float em = ui::em ();

        ui::hint     (pages[std::size_t(Page::theme)].help);
        ImGui::Dummy ({ 0.f, em * 0.4f });

        // ---- A theme from a colour.

        if (ui::big_button ("Inspire me", Icon::star, Tint::pink, { em * 11.f, em * 2.4f })) inspire (false);
        ImGui::SetItemTooltip ("A theme from a colour by chance. It can always be read");

        ImGui::SameLine (0.f, em);

        const auto kind = [&] (const char * name, bool light, Icon icon)
        {
            const bool on = makes_light == light;

            ImGui::PushStyleColor (ImGuiCol_Button, on ? ui::color (ui::theme ().accent, 0.45f) : ui::color (ui::theme ().raised));
            ImGui::PushID         (name);

            if (ImGui::Button ("##kind", { em * 6.f, em * 2.4f }) && !on) { makes_light = light; inspire (true); }

            const ImVec2 from = ImGui::GetItemRectMin ();

            ui::draw_icon (*ImGui::GetWindowDrawList (), icon, { from.x + em * 0.7f, from.y + em * 0.7f }, em, ui::color (light ? Tint::yellow : Tint::violet));
            ImGui::GetWindowDrawList ()->AddText ({ from.x + em * 2.2f, from.y + (em * 2.4f - ImGui::GetTextLineHeight ()) * 0.5f }, ui::color (ui::theme ().text), name);

            ImGui::PopID         ();
            ImGui::PopStyleColor ();
        };

        kind ("Dark",  false, Icon::eye_off);
        ImGui::SameLine (0.f, ui::px (2.f));
        kind ("Light", true,  Icon::sun);

        ImGui::SameLine (0.f, em);

        ImGui::PushStyleVar (ImGuiStyleVar_FramePadding, { em * 0.5f, (em * 2.4f - ImGui::GetTextLineHeight ()) * 0.5f });

        ImGui::ColorEdit3 ("From this colour", &seed.x, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_PickerHueWheel);

        ImGui::PopStyleVar ();

        if (ImGui::IsItemDeactivatedAfterEdit ()) inspire (true);

        // ---- How it looks, and what cannot be read.

        ImGui::Dummy ({ 0.f, em * 0.5f });

        const float  wide    = std::min (ImGui::GetContentRegionAvail ().x, em * 24.f);
        const ImVec2 corner  = ImGui::GetCursorScreenPos ();
        const ImVec2 to      (corner.x + wide, corner.y + wide * 0.58f);
        const bool   beside  = ImGui::GetContentRegionAvail ().x > wide + em * 17.f;

        draw_miniature (*ImGui::GetWindowDrawList (), *draft, corner, to);
        ImGui::Dummy   ({ wide, wide * 0.58f });

        if (beside) ImGui::SameLine (0.f, em);

        ImGui::BeginGroup ();

        const std::vector< Theme_Problem > problems = find_problems (*draft);

        if (problems.empty ())
        {
            ui::icon_text (Icon::info, Tint::green, "Everything can be read.");
        }
        else
        {
            ui::icon_text (Icon::warning, Tint::yellow, problems.size () == 1 ? "Something is hard to see:" : "Some things are hard to see:");

            ImGui::PushTextWrapPos (ImGui::GetCursorPosX () + std::max (ImGui::GetContentRegionAvail ().x, em * 14.f));

            for (std::size_t i = 0; i < std::min< std::size_t > (problems.size (), 6); ++i)
            {
                ImGui::Bullet          ();                              // BulletText does not break its lines
                ImGui::TextUnformatted (problems[i].text.c_str ());
            }

            if (problems.size () > 6) ImGui::TextDisabled ("and %zu more", problems.size () - 6);

            ImGui::PopTextWrapPos ();

            if (ui::big_button ("Fix it", Icon::magnet, Tint::green, { em * 9.f, em * 2.f })) change_draft (fix_contrast (*draft));
        }

        if (is_toned_down) ui::hint ("The editor is shown with its text put right, so that you can go on.");

        ImGui::EndGroup ();

        // ---- Name and what to do with it.

        ImGui::Dummy            ({ 0.f, em * 0.5f });
        ImGui::AlignTextToFramePadding ();
        ImGui::TextUnformatted  ("Name");
        ImGui::SameLine         ();
        ImGui::SetNextItemWidth (em * 14.f);

        if (ImGui::InputText ("##theme name", theme_name, sizeof(theme_name))) { draft->name = theme_name; is_dirty = true; }

        const ImVec2 button (em * 7.5f, ImGui::GetFrameHeight ());

        ImGui::SameLine ();
        ImGui::BeginDisabled (!theme_name[0] || (!is_dirty && !original.empty ()));
        if (ui::big_button ("Save", Icon::save, Tint::green, button)) save_draft ();
        ImGui::EndDisabled ();

        ImGui::SameLine ();
        ImGui::BeginDisabled (!is_dirty);
        if (ui::big_button ("Discard", Icon::undo, Tint::orange, button)) start_draft ();
        ImGui::EndDisabled ();

        if (!original.empty ())
        {
            if (ui::big_button ("Delete", Icon::trash, Tint::red, button)) delete_draft ();
            ImGui::SameLine ();
        }

        if (ui::big_button ("Export...", Icon::up, Tint::blue, button)) export_draft ();
        ImGui::SameLine ();
        if (ui::big_button ("Import...", Icon::down, Tint::teal, button)) import_theme ();

        // ---- Each colour.

        Theme edited  = *draft;
        bool  changed = false;

        const auto color = [&changed] (const char * label, glm::vec3 & value) { changed |= ui::edit_color (label, value); };

        ImGui::PushItemWidth (em * 20.f);

        section ("Backgrounds and text");
        color ("Behind",      edited.deep);
        color ("Windows",     edited.window);
        color ("Buttons",     edited.raised);
        color ("Text",        edited.text);
        color ("Soft text",   edited.dim);
        color ("Accent",      edited.accent);

        section ("Gradient");
        changed |= draw_stops (edited.gradient);

        section ("Tints");

        static constexpr const char * names[tint_count] { "Red", "Orange", "Yellow", "Green", "Teal", "Blue", "Violet", "Pink" };

        for (std::size_t i = 0; i < tint_count; ++i) color (names[i], edited.tints[i]);

        ImGui::PopItemWidth ();

        if (changed) change_draft (edited);
    }

    bool Preferences_View::draw_stops (std::vector< glm::vec3 > & stops)
    {
        const float side    = ImGui::GetFrameHeight ();
        bool        changed = false;
        std::size_t removed = stops.size ();

        // From left to right, each with its button to take it away: two are needed.

        for (std::size_t i = 0; i < stops.size (); ++i)
        {
            ImGui::PushID (int(i));

            const ImVec2 row    = ImGui::GetCursorScreenPos ();
            const float  column = std::clamp (ImGui::GetContentRegionAvail ().x * 0.36f, ui::em () * 4.5f, ui::em () * 11.f);     // as ui::property

            char label[24];
            std::snprintf (label, sizeof(label), "Colour %zu", i + 1);

            changed |= ui::edit_color (label, stops[i]);

            // In the room that the short label leaves, so that the colours stay in line with the others.
            const ImVec2 next = ImGui::GetCursorScreenPos ();

            ImGui::SetCursorScreenPos ({ row.x + column - side - ui::em () * 0.4f, row.y });
            ImGui::BeginDisabled      (stops.size () <= 2);
            if (ui::icon_button ("remove", Icon::trash, Tint::red, "Take this colour away", false, side)) removed = i;
            ImGui::EndDisabled        ();
            ImGui::SetCursorScreenPos (next);

            ImGui::PopID ();
        }

        if (removed < stops.size ())
        {
            stops.erase (stops.begin () + std::ptrdiff_t(removed));
            changed = true;
        }

        ImGui::BeginDisabled (stops.size () >= most_stops);

        if (ui::big_button ("Add a colour", Icon::plus, Tint::green, { ui::em () * 10.f, side }))
        {
            // Between the two neighbours that are most unlike, which is where there is room for one.
            std::size_t after = 0;

            for (std::size_t i = 1; i + 1 < stops.size (); ++i)
            {
                if (glm::distance (stops[i], stops[i + 1]) > glm::distance (stops[after], stops[after + 1])) after = i;
            }

            stops.insert (stops.begin () + std::ptrdiff_t(after) + 1, mix_colors (stops[after], stops[after + 1], 0.5f));
            changed = true;
        }

        ImGui::EndDisabled ();

        return changed;
    }

    void Preferences_View::save_draft ()
    {
        Theme theme = *draft;

        // The name of another theme gets a number.
        theme.name = theme_name;
        if (theme.name != original) theme.name = themes.find_free_name (theme.name);

        const std::string replaced = original != theme.name ? original : "";

        if (!themes.save (theme)) { log_warning ("Themes: %s could not be saved", theme.name.c_str ()); return; }

        if (!replaced.empty ()) themes.remove (replaced);       // it has another name now

        workspace.themes_changed ();
        workspace.set_theme      (theme.name);
        workspace.notify         (Icon::palette, Tint::pink, "Theme " + theme.name + " saved");

        start_draft ();
    }

    void Preferences_View::delete_draft ()
    {
        const std::string name = original;

        if (!themes.remove (name)) { log_warning ("Themes: %s could not be deleted", name.c_str ()); return; }

        workspace.themes_changed ();
        if (workspace.get_preferences ().theme == name) workspace.set_theme ("Genesis");
        workspace.notify (Icon::trash, Tint::orange, "Theme " + name + " sent to the recycle bin");

        start_draft ();
    }

    void Preferences_View::export_draft ()
    {
        Theme theme = *draft;
        theme.name  = theme_name;

        const auto path = platform::pick_file_to_save ("Export the theme", to_file_name (theme.name) + ".json", "Theme of Genesis Engine", ".json");

        if (!path) return;

        std::ofstream file (*path, std::ios::binary | std::ios::trunc);

        file << to_text (theme);
        file.close ();

        if (file) workspace.notify (Icon::palette, Tint::blue, "Theme " + theme.name + " exported", [at = *path] { platform::show_file (at); });
        else      log_warning ("Themes: %s could not be written", platform::to_utf8 (*path).c_str ());
    }

    void Preferences_View::import_theme ()
    {
        const auto path = platform::pick_file_to_open ("Import a theme", "Theme of Genesis Engine", ".json");

        if (!path) return;

        std::ifstream file (*path, std::ios::binary);

        try
        {
            Theme theme = theme_from_text ({ std::istreambuf_iterator< char >(file), std::istreambuf_iterator< char >() });

            theme.name = themes.find_free_name (theme.name);

            if (!themes.save (theme)) return;

            workspace.themes_changed ();
            workspace.set_theme      (theme.name);
            workspace.notify         (Icon::palette, Tint::pink, "Theme " + theme.name + " imported");

            start_draft ();
        }
        catch (const std::exception & exception) { log_warning ("Themes: %s is not a theme: %s", platform::to_utf8 (path->filename ()).c_str (), exception.what ()); }
    }

    // ------------------------------------------------------------------------
    // Keys

    void Preferences_View::draw_keys ()
    {
        const float em = ui::em ();

        ui::hint     (pages[std::size_t(Page::keys)].help);
        ImGui::Dummy ({ 0.f, em * 0.3f });

        if (ui::big_button ("Reset every key", Icon::undo, Tint::orange, { em * 12.f, em * 1.9f }))
        {
            services.actions.reset_all ();
            workspace.notify (Icon::button, Tint::yellow, "The keys are the ones of the start");
        }

        draw_key_rows ({});

        ImGui::Dummy ({ 0.f, em * 0.5f });
        ui::hint     ("The mouse, the camera and the key left of 1 cannot be changed: see Help, Keys and mouse.");
    }

    void Preferences_View::draw_key_rows (std::string_view filter)
    {
        Actions &   actions = services.actions;
        const float em      = ui::em ();

        std::vector< std::string > groups;

        const auto wanted = [&] (const Action & action) { return matches (filter, action.group + ' ' + action.name) || (!filter.empty () && matches (filter, actions.get_keys (action.id))); };

        for (const Action & action : actions.get_all ())
        {
            if (wanted (action) && std::ranges::find (groups, action.group) == groups.end ()) groups.push_back (action.group);
        }

        for (const std::string & group : groups)
        {
            section (group.c_str ());

            if (!ImGui::BeginTable (group.c_str (), 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_PadOuterX)) continue;

            ImGui::TableSetupColumn ("what",  ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn ("keys",  ImGuiTableColumnFlags_WidthFixed, em * 13.f);
            ImGui::TableSetupColumn ("reset", ImGuiTableColumnFlags_WidthFixed, em * 2.f);

            for (const Action & action : actions.get_all ())
            {
                if (action.group != group || !wanted (action)) continue;

                ImGui::PushID         (action.id.c_str ());
                ImGui::TableNextRow   ();
                ImGui::TableNextColumn ();

                ImGui::AlignTextToFramePadding ();
                ui::icon_text (action.icon, action.tint, action.name.c_str ());

                if (const auto others = actions.find_conflicts (action); !others.empty ())
                {
                    ImGui::PushStyleColor (ImGuiCol_Text, ui::color4 (Tint::yellow));
                    ImGui::TextWrapped    ("Same keys as \"%s\": only one of the two answers.", others.front ()->name.c_str ());
                    ImGui::PopStyleColor  ();
                }

                ImGui::TableNextColumn ();

                if (keycaps ("keys", actions.get_keys (action.id), "Add"))
                {
                    capturing  = action.id;
                    asked_keys = 0;
                    refused.clear ();
                }

                ImGui::SetItemTooltip ("Change the keys");
                ImGui::TableNextColumn ();

                if (actions.is_changed (action.id) && ui::icon_button ("reset", Icon::undo, Tint::orange, "Back to the keys of the start")) actions.reset (action.id);

                ImGui::PopID ();
            }

            ImGui::EndTable ();
        }
    }

    void Preferences_View::draw_capture ()
    {
        if (capturing.empty ()) return;

        const Action * const action = services.actions.find (capturing);

        if (!action) { capturing.clear (); return; }

        services.actions.pause ();                          // what is pressed now is not to run anything

        if (!ImGui::IsPopupOpen ("New keys"))
        {
            ImGui::OpenPopup        ("New keys");
            ImGui::SetNextWindowPos (ImGui::GetMainViewport ()->GetCenter (), ImGuiCond_Always, { 0.5f, 0.5f });
        }

        constexpr ImGuiWindowFlags flags = ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoNav;

        if (!ImGui::BeginPopupModal ("New keys", nullptr, flags)) return;

        const float     em = ui::em ();
        const ImGuiIO & io = ImGui::GetIO ();
        const ImVec2    button (em * 9.f, em * 2.f);

        const auto close = [this] { capturing.clear (); ImGui::CloseCurrentPopup (); };

        const auto take = [&] (Keys keys)
        {
            const std::string loser = services.actions.set_keys (capturing, keys);

            if (!loser.empty ()) workspace.notify (Icon::button, Tint::yellow, "\"" + loser + "\" has no keys now");

            close ();
        };

        ui::icon_text (action->icon, action->tint, action->name.c_str ());
        ImGui::Dummy  ({ em * 24.f, em * 0.4f });

        if (!asked_keys)
        {
            ImGui::TextUnformatted ("Press the new keys. Escape leaves them as they are.");
            ImGui::Dummy           ({ 0.f, em * 0.3f });

            std::string held;

            if (io.KeyCtrl)  held += "Ctrl+";
            if (io.KeyShift) held += "Shift+";
            if (io.KeyAlt)   held += "Alt+";

            keycaps ("held", held + "...", "");

            if (!refused.empty ()) ImGui::TextColored (ui::color4 (Tint::orange), "%s", refused.c_str ());

            for (int key = ImGuiKey_NamedKey_BEGIN; key < ImGuiKey_GamepadStart && !capturing.empty (); ++key)
            {
                if (key >= ImGuiKey_LeftCtrl && key <= ImGuiKey_RightSuper) continue;
                if (!ImGui::IsKeyPressed (ImGuiKey(key), false)) continue;

                const Keys keys = Keys(io.KeyMods & ImGuiMod_Mask_) | key;

                if (io.KeyAlt) ImGui::SetKeyOwner (ImGuiMod_Alt, ImHashStr ("actions"));   // or releasing it would go to the menus

                if (keys == ImGuiKey_Escape) { close (); break; }

                if (!can_be_assigned (keys)) { refused = to_text (keys) + " is kept by the editor or by Windows."; break; }

                const auto & all   = services.actions.get_all ();
                const auto   owner = std::ranges::find_if (all, [&] (const Action & other) { return other.keys == keys && other.id != capturing; });

                if (owner == all.end ()) take (keys);
                else asked_keys = keys;

                break;
            }

            ImGui::Dummy ({ 0.f, em * 0.4f });

            if (ui::big_button ("No keys", Icon::trash, Tint::orange, button) && !capturing.empty ()) take (0);
            ImGui::SameLine ();
            if (ImGui::Button ("Cancel", button)) close ();
        }
        else
        {
            const auto & all   = services.actions.get_all ();
            const auto   owner = std::ranges::find_if (all, [this] (const Action & other) { return other.keys == asked_keys && other.id != capturing; });

            keycaps ("asked", to_text (asked_keys), "");

            if (owner != all.end ()) ImGui::Text ("These are the keys of \"%s\".\nIf you take them, it is left without keys.", owner->name.c_str ());

            ImGui::Dummy ({ 0.f, em * 0.4f });

            if (ui::big_button ("Take them", Icon::button, Tint::yellow, button)) take (asked_keys);
            ImGui::SameLine ();
            if (ui::big_button ("Try others", Icon::undo, Tint::teal, button)) asked_keys = 0;
            ImGui::SameLine ();
            if (ImGui::Button ("Cancel", button) || ImGui::IsKeyPressed (ImGuiKey_Escape, false)) close ();
        }

        ImGui::EndPopup ();
    }

    // ------------------------------------------------------------------------
    // Layouts

    void Preferences_View::draw_layouts ()
    {
        const float em = ui::em (), width = em * 12.5f, picture = em * 7.f, height = picture + em * 1.8f;

        ui::hint (pages[std::size_t(Page::layouts)].help);
        section  ("Ready-made");

        const int columns = columns_of (width);

        for (std::size_t i = 0; i < std::size_t(Workspace::Layout::count); ++i)
        {
            const Workspace::Layout layout = Workspace::Layout(i);

            if (i % std::size_t(columns)) ImGui::SameLine ();

            const ImVec2 corner = ImGui::GetCursorScreenPos ();

            ImGui::PushID (int(i));
            if (ImGui::InvisibleButton ("layout", { width, height })) workspace.set_layout (layout);
            ImGui::PopID ();

            ImDrawList & list  = *ImGui::GetWindowDrawList ();
            const ImVec2 to    (corner.x + width, corner.y + picture);
            const float  round = em * 0.5f * ui::roundness ();

            list.AddRectFilled (corner, to, ui::color (ui::theme ().deep), round);
            draw_layout_picture (list, layout, corner, to);
            list.AddRect (corner, to, ui::color (ImGui::IsItemHovered () ? ui::theme ().accent : ui::theme ().raised), round, ui::px (ImGui::IsItemHovered () ? 2.f : 1.f));
            list.AddText ({ corner.x + em * 0.2f, to.y + em * 0.35f }, ui::color (ui::theme ().text), Workspace::to_text (layout));
        }

        section ("Yours");

        ImGui::SetNextItemWidth (em * 16.f);
        const bool entered = ImGui::InputTextWithHint ("##layout name", "Name for the places of now", layout_name, sizeof(layout_name), ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine ();

        const auto & own    = workspace.get_own_layouts ();
        const bool   exists = layout_name[0] && std::ranges::find (own, to_file_name (layout_name)) != own.end ();

        ImGui::BeginDisabled (!layout_name[0]);

        if ((ui::big_button (exists ? "Replace###save" : "Save###save", Icon::save, exists ? Tint::orange : Tint::green, { em * 7.f, ImGui::GetFrameHeight () }) || entered) && layout_name[0])
        {
            workspace.save_layout (layout_name);
            layout_name[0] = 0;
        }

        ImGui::EndDisabled ();
        ImGui::Dummy       ({ 0.f, em * 0.3f });

        draw_own_layouts ({});

        if (own.empty ()) ui::hint ("Put the windows as you like and save them with a name.");
    }

    void Preferences_View::draw_own_layouts (std::string_view filter)
    {
        const float em = ui::em ();

        std::string removed;

        const auto & own = workspace.get_own_layouts ();

        for (std::size_t i = 0; i < own.size (); ++i)
        {
            if (!matches (filter, own[i] + " layout")) continue;

            ImGui::PushID (int(i));

            ImGui::AlignTextToFramePadding ();
            ui::icon_text (Icon::star, Tint(i % tint_count), own[i].c_str ());
            ImGui::SameLine (em * 18.f);

            if (ui::big_button ("Load", Icon::layout, Tint::violet, { em * 6.f, ImGui::GetFrameHeight () })) workspace.load_layout (own[i]);
            ImGui::SameLine ();
            if (ui::icon_button ("remove", Icon::trash, Tint::red, "Send it to the recycle bin")) removed = own[i];

            ImGui::PopID ();
        }

        if (!removed.empty ()) workspace.remove_layout (removed);
    }

    // ------------------------------------------------------------------------
    // Search

    void Preferences_View::draw_search ()
    {
        const std::string_view filter = query;

        section ("Appearance");
        draw_shape       (filter);
        draw_theme_cards (filter);
        draw_own_layouts (filter);
        draw_key_rows    (filter);
        draw_code_editor (filter);
    }

    // ------------------------------------------------------------------------
    // Code editor

    void Preferences_View::draw_code ()
    {
        ui::hint (pages[std::size_t(Page::code)].help);
        section  ("Program");
        draw_code_editor ({});
    }

    void Preferences_View::draw_code_editor (std::string_view filter)
    {
        if (!matches (filter, "Code editor")) return;

        Preferences & preferences = workspace.get_preferences ();

        ui::property ("Code editor", 20.f);

        if (ui::edit_text ("##code_editor", preferences.code_editor, "Automatic")) workspace.change_preferences ();

        if (ui::big_button ("Browse...", Icon::folder, Tint::teal))
        {
            if (const auto chosen = platform::pick_file_to_open ("Choose a code editor", "Programs", ".exe"))
            {
                preferences.code_editor = platform::to_utf8 (*chosen);
                workspace.change_preferences ();
            }
        }

        ImGui::SameLine ();

        if (ui::big_button ("Automatic", Icon::undo, Tint::violet) && !preferences.code_editor.empty ())
        {
            preferences.code_editor.clear ();
            workspace.change_preferences ();
        }

        ImGui::Dummy ({ 0.f, ui::em () * 0.4f });
        ui::hint ("Automatic is Visual Studio Code if it is installed, or the notepad. Visual Studio Code also opens the folder of the project.");
        ui::hint ("A double click on a script or a shader opens it, and so does a message of the console that names its line.");
    }

}
