// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Widgets.hpp"

#include "Paints.hpp"

#include <SDL_stdinc.h>
#include <imgui_internal.h>

#include "editor/Motion.hpp"

#include <glm/common.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <array>
#include <cfloat>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace engine::ui
{

    namespace
    {

        ImFont * bold_font = nullptr;
        ImFont * mono_font = nullptr;
        Paints * painter   = nullptr;

        Style_Options current_options;

        /// Inside a function: the themes may not be built yet when the variables of this file are.
        Theme & current_theme ()
        {
            static Theme chosen = get_themes ().front ();
            return chosen;
        }

        /// `amount` of `b` over `a`.
        glm::vec3 blend (const glm::vec3 & a, const glm::vec3 & b, float amount) { return glm::mix (a, b, amount); }

        /// Text of a tab, a menu or a button that leaves room for an icon at its left.
        std::string with_gap (const char * label)
        {
            const float space = std::max (ImGui::CalcTextSize (" ").x, 1.f);

            return std::string(std::size_t(std::ceil (em () * 1.35f / space)), ' ') + label;
        }

        void tooltip (const char * text)
        {
            if (text && ImGui::IsItemHovered (ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip ("%s", text);
        }

        /// True for a tab that is not in front, in a place where the names of all do not fit.
        bool is_crowded_tab (const char * name)
        {
            const ImGuiWindow   * window = ImGui::FindWindowByName ((std::string("###") + name).c_str ());
            const ImGuiDockNode * node   = window ? window->DockNode : nullptr;

            if (!node || !node->TabBar || node->Windows.Size < 2 || node->TabBar->SelectedTabId == window->TabId) return false;

            float needed = 0.f;

            for (const ImGuiWindow * other : node->Windows)
            {
                // The name after "###": the one before may be already short.
                const char * const mark = std::strstr (other->Name, "###");
                const std::string  text = mark ? with_gap (mark + 3) : other->Name;

                needed += ImGui::TabItemCalcSize (text.c_str (), true).x + ImGui::GetStyle ().ItemInnerSpacing.x;
            }

            return needed > node->Size.x;
        }

        /// Text for a colour of the theme used as a background.
        ImU32 text_over (const glm::vec3 & background) { return color (choose_text_color (background)); }

    }

    // ------------------------------------------------------------------------
    // Style

    const Theme & theme () { return current_theme (); }

    namespace
    {
        bool   touched = false;
        Pulses pulses;
    }

    void mark_touched () { touched = true; }

    bool take_touched () { return std::exchange (touched, false); }

    bool  has_less_motion () { return current_options.less_motion; }
    float roundness       () { return current_options.corners; }

    ImFont * bold      () { return bold_font; }
    ImFont * monospace () { return mono_font; }

    ImU32  color  (const glm::vec3 & value, float opacity) { return ImGui::ColorConvertFloat4ToU32 (color4 (value, opacity)); }
    ImU32  color  (Tint tint, float opacity)               { return ImGui::ColorConvertFloat4ToU32 (color4 (tint, opacity)); }
    ImVec4 color4 (const glm::vec3 & value, float opacity) { return { value.r, value.g, value.b, opacity }; }

    ImVec4 color4 (Tint tint, float opacity)
    {
        // A faint orange or yellow over a dark window looks brown or olive: the faint ones lean to red.
        const bool faint = opacity < 0.33f && !theme ().is_light () && (tint == Tint::orange || tint == Tint::yellow);

        return color4 (faint ? mix_colors (theme ().get (tint), theme ().get (Tint::red), 0.7f) : theme ().get (tint), opacity);
    }

    glm::vec3 tone (const glm::vec3 & value, float amount)                           { return tone_over (theme (), value, theme ().window, amount); }
    glm::vec3 tone (const glm::vec3 & value, const glm::vec3 & ground, float amount) { return tone_over (theme (), value, ground, amount); }

    float em () { return ImGui::GetFontSize (); }

    float px (float size)
    {
        const ImGuiStyle & style = ImGui::GetStyle ();

        return size * style.FontScaleMain * style.FontScaleDpi;
    }

    void rescale_docks (float factor)
    {
        for (const ImGuiStoragePair & entry : ImGui::GetCurrentContext ()->DockContext.Nodes.Data)
        {
            if (auto * const node = static_cast< ImGuiDockNode * >(entry.val_p)) { node->SizeRef.x *= factor; node->SizeRef.y *= factor; }
        }

        ImGui::MarkIniSettingsDirty ();
    }

    void load_fonts ()
    {
        const char * const windows = SDL_getenv ("WINDIR");
        const std::string  folder  = std::string(windows ? windows : "C:/Windows") + "/Fonts/";

        ImFontAtlas & atlas = *ImGui::GetIO ().Fonts;

        ImFontConfig config;
        config.PixelSnapH = true;                           // every letter starts on a pixel: small text is sharper

        const auto load = [&] (const char * file) -> ImFont *
        {
            std::error_code error;
            return std::filesystem::exists (folder + file, error) ? atlas.AddFontFromFileTTF ((folder + file).c_str (), 0.f, &config) : nullptr;
        };

        ImFont * normal = load ("segoeui.ttf");             // the first one is the default
        if (!normal) normal = atlas.AddFontDefault ();

        bold_font = load ("seguisb.ttf");
        mono_font = load ("consola.ttf");

        if (!bold_font) bold_font = normal;
        if (!mono_font) mono_font = normal;
    }

    void set_style (const Theme & given, const Style_Options & options)
    {
        current_theme ()  = given;
        current_options   = options;

        const Theme & chosen = theme ();

        ImGuiStyle style;

        style.FontSizeBase             = 16.f;
        style.FontScaleMain            = options.scale;
        style.FontScaleDpi             = options.screen_scale;

        const float air = options.spacing, round = options.corners;

        style.WindowPadding            = { 10.f * air, 10.f * air };
        style.FramePadding             = {  8.f * air,  5.f * air };
        style.ItemSpacing              = {  8.f * air,  6.f * air };
        style.ItemInnerSpacing         = {  6.f * air,  4.f * air };
        style.CellPadding              = {  6.f * air,  4.f * air };
        style.IndentSpacing            = 16.f * air;
        style.ScrollbarSize            = 11.f;
        style.GrabMinSize              = 10.f;
        style.DockingSeparatorSize     = 5.f;

        style.WindowRounding           = 9.f * round;
        style.ChildRounding            = 8.f * round;
        style.FrameRounding            = 6.f * round;
        style.PopupRounding            = 8.f * round;
        style.ScrollbarRounding        = 9.f * round;
        style.GrabRounding             = 6.f * round;
        style.TabRounding              = 7.f * round;

        style.WindowBorderSize         = 1.f;
        style.ChildBorderSize          = 0.f;
        style.PopupBorderSize          = 1.f;
        style.TabBarOverlineSize       = 3.f;
        style.TabBarBorderSize         = 0.f;
        style.SeparatorTextBorderSize  = 2.f;

        style.WindowTitleAlign         = { 0.f, 0.5f };
        style.WindowMenuButtonPosition = ImGuiDir_None;

        const glm::vec3 & accent = chosen.accent;

        const auto set = [&style] (ImGuiCol place, const glm::vec3 & value, float opacity = 1.f) { style.Colors[place] = color4 (value, opacity); };

        const glm::vec3 lighter = blend (chosen.raised, chosen.text, 0.12f);

        set (ImGuiCol_Text,                      chosen.text);
        set (ImGuiCol_TextDisabled,              chosen.dim);
        set (ImGuiCol_WindowBg,                  chosen.window);
        set (ImGuiCol_ChildBg,                   chosen.window, 0.f);
        set (ImGuiCol_PopupBg,                   blend (chosen.window, chosen.raised, 0.35f), 0.98f);
        set (ImGuiCol_Border,                    blend (chosen.raised, accent, 0.25f), 0.7f);
        set (ImGuiCol_BorderShadow,              chosen.deep, 0.f);
        set (ImGuiCol_FrameBg,                   chosen.raised);
        set (ImGuiCol_FrameBgHovered,            lighter);
        set (ImGuiCol_FrameBgActive,             blend (chosen.raised, accent, 0.35f));
        set (ImGuiCol_TitleBg,                   chosen.deep);
        set (ImGuiCol_TitleBgActive,             chosen.deep);
        set (ImGuiCol_TitleBgCollapsed,          chosen.deep);
        set (ImGuiCol_MenuBarBg,                 chosen.deep);
        set (ImGuiCol_ScrollbarBg,               chosen.window, 0.f);
        set (ImGuiCol_ScrollbarGrab,             blend (chosen.raised, chosen.text, 0.15f));
        set (ImGuiCol_ScrollbarGrabHovered,      blend (chosen.raised, chosen.text, 0.3f));
        set (ImGuiCol_ScrollbarGrabActive,       accent);
        set (ImGuiCol_CheckMark,                 accent);
        set (ImGuiCol_CheckboxSelectedBg,        chosen.raised);
        set (ImGuiCol_SliderGrab,                accent);
        set (ImGuiCol_SliderGrabActive,          blend (accent, chosen.text, 0.3f));
        set (ImGuiCol_Button,                    chosen.raised);
        set (ImGuiCol_ButtonHovered,             blend (chosen.raised, accent, 0.45f));
        set (ImGuiCol_ButtonActive,              blend (chosen.raised, accent, 0.7f));
        set (ImGuiCol_Header,                    accent, 0.30f);
        set (ImGuiCol_HeaderHovered,             accent, 0.22f);
        set (ImGuiCol_HeaderActive,              accent, 0.45f);
        set (ImGuiCol_Separator,                 chosen.raised);
        set (ImGuiCol_SeparatorHovered,          accent, 0.7f);
        set (ImGuiCol_SeparatorActive,           accent);
        set (ImGuiCol_ResizeGrip,                accent, 0.15f);
        set (ImGuiCol_ResizeGripHovered,         accent, 0.6f);
        set (ImGuiCol_ResizeGripActive,          accent);
        set (ImGuiCol_InputTextCursor,           accent);
        set (ImGuiCol_Tab,                       chosen.deep);
        set (ImGuiCol_TabHovered,                blend (chosen.window, accent, 0.35f));
        set (ImGuiCol_TabSelected,               chosen.window);
        set (ImGuiCol_TabSelectedOverline,       accent);
        set (ImGuiCol_TabDimmed,                 chosen.deep);
        set (ImGuiCol_TabDimmedSelected,         chosen.window);
        set (ImGuiCol_TabDimmedSelectedOverline, accent, 0.5f);
        set (ImGuiCol_DockingPreview,            accent, 0.45f);
        set (ImGuiCol_DockingEmptyBg,            chosen.deep);
        set (ImGuiCol_PlotLines,                 accent);
        set (ImGuiCol_PlotLinesHovered,          chosen.get (Tint::orange));
        set (ImGuiCol_PlotHistogram,             accent);
        set (ImGuiCol_PlotHistogramHovered,      chosen.get (Tint::orange));
        set (ImGuiCol_TableHeaderBg,             chosen.raised);
        set (ImGuiCol_TableBorderStrong,         chosen.raised);
        set (ImGuiCol_TableBorderLight,          chosen.raised);
        set (ImGuiCol_TableRowBg,                chosen.window, 0.f);
        set (ImGuiCol_TableRowBgAlt,             chosen.text, 0.03f);
        set (ImGuiCol_TextLink,                  accent);
        set (ImGuiCol_TextSelectedBg,            accent, 0.4f);
        set (ImGuiCol_TreeLines,                 chosen.dim, 0.35f);
        set (ImGuiCol_DragDropTarget,            chosen.get (Tint::yellow));
        set (ImGuiCol_DragDropTargetBg,          chosen.get (Tint::yellow), 0.12f);
        set (ImGuiCol_UnsavedMarker,             chosen.get (Tint::orange));
        set (ImGuiCol_NavCursor,                 accent);
        set (ImGuiCol_NavWindowingHighlight,     accent);
        set (ImGuiCol_NavWindowingDimBg,         chosen.deep, 0.5f);
        set (ImGuiCol_ModalWindowDimBg,          chosen.deep, 0.6f);

        style.ScaleAllSizes (options.scale * options.screen_scale);

        // Windows outside the main one are windows of the system: they cannot have round corners.
        if (ImGui::GetIO ().ConfigFlags & ImGuiConfigFlags_ViewportsEnable) style.Colors[ImGuiCol_WindowBg].w = 1.f;

        ImGui::GetStyle () = style;
    }

    // ------------------------------------------------------------------------
    // Drawing

    void draw_icon (ImDrawList & list, Icon icon, const ImVec2 & given_corner, float given_size, ImU32 line_color)
    {
        // Whole pixels: half a pixel makes two soft lines of one.
        const ImVec2 corner (std::round (given_corner.x), std::round (given_corner.y));
        const float  size = std::round (given_size);

        const std::string_view text = get_shapes (icon);

        const float unit      = size / 16.f;
        const float thickness = std::max (1.4f * unit, px (1.1f));
        const ImU32 soft      = (line_color & ~IM_COL32_A_MASK) | (ImU32(float(line_color >> IM_COL32_A_SHIFT) * 0.32f) << IM_COL32_A_SHIFT);

        std::array< float, 40 > numbers;

        for (std::size_t place = 0; place < text.size ();)
        {
            const char kind = text[place++];

            std::size_t count = 0;

            while (place < text.size () && count < numbers.size ())
            {
                if (text[place] == ' ') { ++place; continue; }

                const auto [end, error] = std::from_chars (text.data () + place, text.data () + text.size (), numbers[count]);
                if (error != std::errc()) break;

                ++count;
                place = std::size_t(end - text.data ());
            }

            const auto point = [&] (std::size_t index) { return ImVec2(corner.x + numbers[index * 2] * unit, corner.y + numbers[index * 2 + 1] * unit); };

            switch (kind)
            {
                case 'c': list.AddCircle       (point (0), numbers[2] * unit, line_color, 0, thickness); break;
                case 'd': list.AddCircleFilled (point (0), numbers[2] * unit, line_color);               break;
                case 'D': list.AddCircleFilled (point (0), numbers[2] * unit, soft);                     break;

                case 'r':
                {
                    // Without round corners: with a thick line they lose their shape.
                    const ImVec2 from = point (0), to = point (1);

                    list.PathLineTo (from);
                    list.PathLineTo ({ to.x, from.y });
                    list.PathLineTo (to);
                    list.PathLineTo ({ from.x, to.y });
                    list.PathStroke (line_color, thickness, ImDrawFlags_Closed);
                    break;
                }

                case 'b': list.AddRectFilled   (point (0), point (1), line_color, unit);                 break;
                case 'B': list.AddRectFilled   (point (0), point (1), soft, unit);                       break;

                default:
                {
                    for (std::size_t i = 0; i < count / 2; ++i) list.PathLineTo (point (i));

                    if      (kind == 'f') list.PathFillConvex (line_color);
                    else if (kind == 'F') list.PathFillConvex (soft);
                    else                  list.PathStroke     (line_color, thickness, kind == 'P' ? ImDrawFlags_Closed : ImDrawFlags_None);
                }
            }
        }
    }

    void set_paints (Paints * paints) { painter = paints; }

    void draw_logo (ImDrawList & list, const ImVec2 & corner, float size)
    {
        // A cube seen from a corner: each face has one of the tints.

        const auto at = [&] (float x, float y) { return ImVec2(corner.x + x * size, corner.y + y * size); };

        list.AddQuadFilled (at (0.50f, 0.02f), at (0.93f, 0.26f), at (0.50f, 0.50f), at (0.07f, 0.26f), color (Tint::yellow));
        list.AddQuadFilled (at (0.07f, 0.26f), at (0.50f, 0.50f), at (0.50f, 0.98f), at (0.07f, 0.74f), color (Tint::pink));
        list.AddQuadFilled (at (0.93f, 0.26f), at (0.93f, 0.74f), at (0.50f, 0.98f), at (0.50f, 0.50f), color (Tint::teal));
    }

    namespace
    {

        /// The strip of 256 colours, from the middle of the first one to the middle of the last one.
        void draw_strip (ImDrawList & list, const ImVec2 & from, const ImVec2 & to, std::uint32_t texture, float opacity, float round, ImDrawFlags corners)
        {
            if (texture == 0) return;

            list.AddImageRounded (ImTextureRef(ImTextureID(texture)), from, to, { 0.5f / 256.f, 0.5f }, { 255.5f / 256.f, 0.5f },
                                  IM_COL32(255, 255, 255, int(std::clamp (opacity, 0.f, 1.f) * 255.f + 0.5f)), round, corners);
        }

    }

    void draw_gradient (ImDrawList & list, const ImVec2 & from, const ImVec2 & to, const Theme & chosen, float opacity, float round, ImDrawFlags corners)
    {
        if (painter) draw_strip (list, from, to, painter->ramp (chosen), opacity, round, corners);
    }

    void draw_gradient (ImDrawList & list, const ImVec2 & from, const ImVec2 & to, float opacity)
    {
        draw_gradient (list, from, to, theme (), opacity);
    }

    void draw_paint (ImDrawList & list, const ImVec2 & from, const ImVec2 & to, const Theme & chosen, float zoom, float round, ImDrawFlags corners, bool moves)
    {
        if (!painter) return;

        float time = 0.f;

        if (moves && !has_less_motion ())
        {
            // It starts again with the window, and goes round where every sheet is back where it was.
            float & drift = *ImGui::GetStateStorage ()->GetFloatRef (ImGui::GetID ("drift"), 0.f);

            if (ImGui::IsWindowAppearing ()) drift = 0.f;
            else if (ImGui::IsWindowFocused (ImGuiFocusedFlags_RootAndChildWindows)) drift = std::fmod (drift + ImGui::GetIO ().DeltaTime * 0.05f, glm::two_pi< float >() * 10.f);

            time = std::floor (drift * 600.f) / 600.f;              // drawn again 30 times a second at most
        }

        // Whole pixels: a size with fractions would be another picture in each frame.
        const int width  = int(std::round (to.x - from.x)), height = int(std::round (to.y - from.y));

        const std::uint32_t texture = painter->paint (chosen, width, height, zoom, time);

        // The first row of the texture is the one at the bottom.
        if (texture != 0) list.AddImageRounded (ImTextureRef(ImTextureID(texture)), from, to, { 0.f, 1.f }, { 1.f, 0.f }, IM_COL32_WHITE, round, corners);
    }

    void draw_glass (ImDrawList & list, const ImVec2 & from, const ImVec2 & to, float round)
    {
        list.AddRectFilled (from, to, color (theme ().deep, glass_opacity), round);
    }

    void draw_fade (ImDrawList & list, const ImVec2 & from, const ImVec2 & to, const glm::vec3 & first, const glm::vec3 & last,
                    float round, ImDrawFlags corners, const ImVec2 & way)
    {
        const int start = list.VtxBuffer.Size;

        list.AddRectFilled (from, to, color (first), round, corners);

        ImGui::ShadeVertsLinearColorGradientKeepAlpha (&list, start, list.VtxBuffer.Size, from, { from.x + (to.x - from.x) * way.x, from.y + (to.y - from.y) * way.y },
                                                       color (first), color (last));
    }

    void draw_melted (ImDrawList & list, const ImVec2 & from, const ImVec2 & to, Tint tint, float round, ImDrawFlags corners)
    {
        draw_fade (list, from, to, theme ().get (tint), melted (theme (), tint), round, corners);
    }

    void draw_chosen_row (ImDrawList & list, const ImVec2 & from, const ImVec2 & to, Tint tint, float round)
    {
        draw_fade (list, from, to, tone (theme ().get (tint), 0.38f), tone (theme ().get (fading_into (tint)), 0.12f), round);

        list.AddRectFilled (from, { from.x + em () * 0.25f, to.y }, color (tint), round, ImDrawFlags_RoundCornersLeft);
    }

    float paint_header (float height, float zoom, bool moves)
    {
        const ImGuiWindow & window = *ImGui::GetCurrentWindow ();
        ImDrawList &        list   = *window.DrawList;

        const ImVec2 from = window.InnerRect.Min, to (window.InnerRect.Max.x, window.InnerRect.Min.y + std::floor (height));

        // A window without a title bar has the paint up to its round corners.
        const bool  at_the_top = from.y <= window.Pos.y + window.WindowBorderSize + 1.f;
        const float round      = at_the_top ? window.WindowRounding : 0.f;

        const bool popup = (window.Flags & (ImGuiWindowFlags_Popup | ImGuiWindowFlags_Modal)) != 0;

        ImVec4 ground = ImGui::GetStyleColorVec4 (popup ? ImGuiCol_PopupBg : ImGuiCol_WindowBg);
        ImVec4 clear  = ground;
        clear.w = 0.f;

        list.PushClipRect (from, to, false);

        draw_paint (list, from, to, theme (), zoom, round, at_the_top ? ImDrawFlags_RoundCornersTop : ImDrawFlags_RoundCornersNone, moves);

        const ImU32 first = ImGui::ColorConvertFloat4ToU32 (clear), last = ImGui::ColorConvertFloat4ToU32 (ground);

        list.AddRectFilledMultiColor ({ from.x, from.y + std::floor (height * 0.45f) }, to, first, first, last, last);
        list.PopClipRect ();

        return std::floor (height);
    }

    namespace
    {

        /// A line in the middle of the room for it.
        void centered_text (const char * text, const char * end, float width, const ImVec4 & tint)
        {
            const ImVec2 size = ImGui::CalcTextSize (text, end);

            ImGui::SetCursorPosX      (ImGui::GetCursorPosX () + std::max ((width - size.x) * 0.5f, 0.f));
            ImGui::PushStyleColor     (ImGuiCol_Text, tint);
            ImGui::TextUnformatted    (text, end);
            ImGui::PopStyleColor      ();
        }

    }

    void empty_state (Icon icon, const char * title, const char * text)
    {
        const float unit  = em ();
        const float room  = std::max (ImGui::GetContentRegionAvail ().x, unit);
        const float side  = std::floor (std::min (unit * 9.f, room * 0.8f));
        const float start = ImGui::GetCursorPosX ();

        ImGui::SetCursorPosX (start + std::floor ((room - side) * 0.5f));

        const ImVec2 corner = ImGui::GetCursorScreenPos ();
        const ImVec2 middle (corner.x + side * 0.5f, corner.y + side * 0.5f);

        ImGui::Dummy ({ side, side });

        ImDrawList & list = *ImGui::GetWindowDrawList ();

        draw_paint           (list, corner, { corner.x + side, corner.y + side }, theme (), 2.2f, side * 0.5f);
        list.AddCircleFilled (middle, side * 0.28f, color (theme ().deep, glass_opacity));
        draw_icon            (list, icon, { middle.x - side * 0.145f, middle.y - side * 0.145f }, side * 0.29f, color (theme ().text));

        ImGui::Dummy    ({ 0.f, unit * 0.8f });
        ImGui::PushFont (bold_font, ImGui::GetStyle ().FontSizeBase * 1.1f);
        ImGui::SetCursorPosX (start);
        centered_text   (title, nullptr, room, color4 (theme ().text));
        ImGui::PopFont  ();

        // The hint, in lines of a width that is read well, each one centred.

        const float wide = std::min (room - unit, unit * 18.f);

        for (const char * line = text; *line;)
        {
            const char * end = line;

            for (const char * next = line;;)
            {
                while (*next == ' ') ++next;
                while (*next && *next != ' ') ++next;

                if (end != line && ImGui::CalcTextSize (line, next).x > wide) break;

                end = next;

                if (!*next) break;
            }

            ImGui::SetCursorPosX (start);
            centered_text        (line, end, room, color4 (theme ().dim));

            for (line = end; *line == ' ';) ++line;
        }

        ImGui::SetCursorPosX (start);
        ImGui::Dummy         ({ 0.f, 0.f });
    }

    void draw_glow_frame (ImDrawList & list, const ImVec2 & from, const ImVec2 & to, float round, bool moves, float size, bool over_all)
    {
        const float time = moves && !current_options.less_motion ? float(std::fmod (ImGui::GetTime () * 0.08, 1.0)) : 0.f;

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

        if (over_all) list.PushClipRectFullScreen ();

        for (const auto & [width, opacity] : { std::pair{ 1.1f, 0.06f }, std::pair{ 0.6f, 0.14f }, std::pair{ 0.17f, 1.f } })
        {
            for (std::size_t i = 0; i < points.size (); ++i)
            {
                const ImVec2 a = points[i], b = points[(i + 1) % points.size ()];

                // There and back, so that the end meets the start.
                const float turn  = std::fmod ((a.x - from.x) / (to.x - from.x) * 0.5f + time, 1.f);
                const float place = 1.f - std::abs (turn * 2.f - 1.f);

                list.AddLine (a, b, color (theme ().along_gradient (place), opacity), size * width);
            }
        }

        if (over_all) list.PopClipRect ();
    }

    void draw_moving_border (ImDrawList & list, const ImVec2 & from, const ImVec2 & to, float thickness)
    {
        const float width = to.x - from.x, height = to.y - from.y, length = 2.f * (width + height);

        if (width <= 0.f || height <= 0.f) return;

        const auto at = [&] (float place) -> ImVec2
        {
            if (place < width)                   return { from.x + place, from.y };
            if (place < width + height)          return { to.x, from.y + place - width };
            if (place < width * 2.f + height)    return { to.x - (place - width - height), to.y };
            return { from.x, to.y - (place - width * 2.f - height) };
        };

        // Every side is cut in parts of its own, so that the corners stay square.

        const float time = current_options.less_motion ? 0.f : float(std::fmod (ImGui::GetTime () * 0.15, 1.0));

        float start = 0.f;

        for (const float side : { width, height, width, height })
        {
            constexpr int parts = 24;

            for (int i = 0; i < parts; ++i)
            {
                const float a = start + side * float(i) / parts, b = start + side * float(i + 1) / parts;

                // There and back, so that the end meets the start.
                const float turn = std::fmod (a / length * 2.f + time, 1.f);

                list.AddLine (at (a), at (std::min (b, length - 0.01f)), color (theme ().along_gradient (1.f - std::abs (turn * 2.f - 1.f))), thickness);
            }

            start += side;
        }
    }

    // ------------------------------------------------------------------------
    // Movement

    float animate (ImGuiID id, float goal, float speed)
    {
        if (current_options.less_motion) return goal;

        ImGuiStorage & storage = *ImGui::GetStateStorage ();

        const float value = storage.GetFloat (id, 0.f);

        if (value == goal) return goal;                                 // what rests at 0 is never written

        const float next = approach (value, goal, ImGui::GetIO ().DeltaTime, speed);

        storage.SetFloat (id, next);

        return next;
    }

    void pulse (std::uint64_t what) { pulses.start (what); }

    float pulse_of (std::uint64_t what) { return current_options.less_motion ? 0.f : pulses.get (what); }

    void update_pulses (float delta_time) { pulses.update (delta_time); }

    // The high bit keeps the files apart from the entities.
    std::uint64_t pulse_id (std::string_view path) { return std::hash< std::string_view >{} (path) | (std::uint64_t(1) << 63); }

    void draw_pulse (ImDrawList & list, const ImVec2 & from, const ImVec2 & to, std::uint64_t what, float round)
    {
        const float light = pulse_of (what);

        if (light <= 0.f) return;

        list.AddRectFilled (from, to, color (theme ().accent, 0.35f * light), round);
        list.AddRect       (from, to, color (theme ().accent, light), round, px (2.f));
    }

    // ------------------------------------------------------------------------
    // Buttons and text

    bool segmented (const char * id, int & chosen, const Segment * segments, int count)
    {
        const float unit  = em ();
        const float gap   = unit * 0.3f;
        const float width = std::floor ((ImGui::GetContentRegionAvail ().x - gap * float(count - 1)) / float(count)), height = std::floor (unit * 1.9f);

        // All with their name, or none: a mix would look like another thing.
        bool named = true;
        for (int i = 0; i < count; ++i) named = named && ImGui::CalcTextSize (segments[i].name).x + unit * 2.f <= width;

        bool changed = false;

        ImGui::PushID (id);

        for (int i = 0; i < count; ++i)
        {
            const Segment & segment = segments[i];
            const ImVec2    corner  = ImGui::GetCursorScreenPos ();

            ImGui::PushID (i);

            if (ImGui::InvisibleButton ("segment", { width, height }) && chosen != i) { chosen = i; changed = true; }

            if (!named) tooltip (segment.name);

            const bool  active  = chosen == i;
            const float opacity = animate (ImGui::GetItemID (), active ? 1.f : ImGui::IsItemHovered () ? 0.3f : 0.13f);

            ImGui::PopID ();

            ImDrawList & list = *ImGui::GetWindowDrawList ();

            // Chosen, its colour melts; the others have only a little of it.
            const glm::vec3 & own = theme ().get (segment.tint);

            draw_fade (list, corner, { corner.x + width, corner.y + height }, tone (own, opacity), tone (active ? melted (theme (), segment.tint) : own, opacity),
                       height * 0.5f * roundness ());

            const ImU32  front = color (active ? choose_text_color (theme ().get (segment.tint)) : theme ().text);
            const ImVec2 text  = named ? ImGui::CalcTextSize (segment.name) : ImVec2 (0.f, 0.f);
            const float  left  = corner.x + (width - unit - (named ? text.x + unit * 0.4f : 0.f)) * 0.5f;

            draw_icon (list, segment.icon, { left, corner.y + (height - unit) * 0.5f }, unit, active ? front : color (segment.tint));

            if (named) list.AddText ({ left + unit * 1.4f, corner.y + (height - text.y) * 0.5f }, front, segment.name);

            if (i + 1 < count) ImGui::SameLine (0.f, gap);
        }

        ImGui::PopID ();

        return changed;
    }

    bool icon_button (const char * id, Icon icon, Tint tint, const char * help, bool active, float size)
    {
        const float  side   = size > 0.f ? size : ImGui::GetFrameHeight ();
        const ImVec2 corner = ImGui::GetCursorScreenPos ();

        const bool pressed = ImGui::InvisibleButton (id, { side, side });

        const bool  disabled = (ImGui::GetItemFlags () & ImGuiItemFlags_Disabled) != 0;
        const bool  hovered  = ImGui::IsItemHovered ();
        const float wanted   = ImGui::IsItemActive () ? 0.55f : active ? 0.38f : hovered ? 0.22f : 0.f;
        const float strength = animate (ImGui::GetItemID (), wanted);

        ImDrawList & list = *ImGui::GetWindowDrawList ();

        if (strength > 0.01f)
        {
            draw_fade (list, corner, { corner.x + side, corner.y + side }, tone (theme ().get (tint), strength), tone (theme ().get (fading_into (tint)), strength * 0.5f),
                       ImGui::GetStyle ().FrameRounding, 0, { 1.f, 1.f });
        }

        const float picture = side * 0.62f, margin = (side - picture) * 0.5f;

        draw_icon (list, icon, { corner.x + margin, corner.y + margin }, picture, disabled ? color (theme ().dim, 0.4f) : color (tint, active || hovered ? 1.f : 0.85f));

        tooltip (help);

        return pressed;
    }

    bool big_button (const char * label, Icon icon, Tint tint, const ImVec2 & wanted, const float * to_red)
    {
        const char * const end  = ImGui::FindRenderedTextEnd (label);
        const ImVec2       text = ImGui::CalcTextSize (label, end);
        const float        gap  = text.x > 0.f ? em () * 0.4f : 0.f, picture = em () * 0.95f;

        const ImVec2 size (wanted.x < 0.f ? ImGui::GetContentRegionAvail ().x : std::max (wanted.x, picture + gap + text.x + em () * 1.6f),
                           wanted.y > 0.f ? wanted.y : ImGui::GetFrameHeight ());

        const ImVec2 corner   = ImGui::GetCursorScreenPos ();
        const bool   pressed  = ImGui::InvisibleButton (label, size);
        const bool   disabled = (ImGui::GetItemFlags () & ImGuiItemFlags_Disabled) != 0;

        // A solid yellow dark enough for a light theme is olive: its buttons are orange there.
        if (tint == Tint::yellow && theme ().is_light ()) tint = Tint::orange;

        // Its colour and the one it melts into; with `to_red`, both go from green to red.
        glm::vec3 first = theme ().get (tint), last = melted (theme (), tint);

        if (to_red)
        {
            first = blend (theme ().get (Tint::green), theme ().get (Tint::red), *to_red);
            last  = blend (melted (theme (), Tint::green), melted (theme (), Tint::red), *to_red);
        }

        const float light = animate (ImGui::GetItemID (), ImGui::IsItemHovered () ? 0.18f : 0.f);

        // Decided once, from the colour of the tint.
        const ImU32 front = disabled ? color (theme ().dim, 0.6f) : text_over (first);

        for (glm::vec3 * each : { &first, &last })
        {
            if      (disabled)               *each = blend (theme ().raised, theme ().window, 0.3f);
            else if (ImGui::IsItemActive ()) *each = blend (*each, theme ().deep, 0.25f);
            else                             *each = blend (*each, glm::vec3(1.f), light);
        }

        ImDrawList & list = *ImGui::GetWindowDrawList ();

        draw_fade (list, corner, { corner.x + size.x, corner.y + size.y }, first, last, ImGui::GetStyle ().FrameRounding);

        const float left = corner.x + (size.x - picture - gap - text.x) * 0.5f;

        draw_icon    (list, icon, { left, corner.y + (size.y - picture) * 0.5f }, picture, front);
        list.AddText ({ left + picture + gap, corner.y + (size.y - text.y) * 0.5f }, front, label, end);

        return pressed;
    }

    namespace
    {

        void icon_of_last_item (Icon icon, Tint tint, const ImVec2 & corner, bool enabled)
        {
            const float size = em ();

            draw_icon (*ImGui::GetWindowDrawList (), icon, corner, size, color (tint, enabled ? 1.f : 0.35f));
        }

    }

    bool menu_item (Icon icon, Tint tint, const char * label, const char * shortcut, bool selected, bool enabled)
    {
        const ImVec2 corner = ImGui::GetCursorScreenPos ();

        const bool pressed = ImGui::MenuItem (with_gap (label).c_str (), shortcut, selected, enabled);

        icon_of_last_item (icon, tint, corner, enabled);

        return pressed;
    }

    bool begin_menu (Icon icon, Tint tint, const char * label, bool enabled)
    {
        // Once it opens, the list is the one of the new window.

        ImDrawList & list   = *ImGui::GetWindowDrawList ();
        const ImVec2 corner = ImGui::GetCursorScreenPos ();

        const bool open = ImGui::BeginMenu (with_gap (label).c_str (), enabled);

        draw_icon (list, icon, corner, em (), color (tint, enabled ? 1.f : 0.35f));

        return open;
    }

    void icon_text (Icon icon, Tint tint, const char * text)
    {
        const ImVec2 corner = ImGui::GetCursorScreenPos ();
        const float  size   = em ();

        // In a line with buttons or fields the text is lower than the cursor.
        const float lower = ImGui::GetCurrentWindow ()->DC.CurrLineTextBaseOffset;

        draw_icon (*ImGui::GetWindowDrawList (), icon, { corner.x, corner.y + lower + (ImGui::GetTextLineHeight () - size) * 0.5f }, size, color (tint));

        ImGui::Dummy    ({ size, ImGui::GetTextLineHeight () });
        ImGui::SameLine (0.f, em () * 0.4f);
        ImGui::TextUnformatted (text);
    }

    void hint (const char * text)
    {
        ImGui::PushStyleColor (ImGuiCol_Text, color (theme ().dim));
        ImGui::TextWrapped    ("%s", text);
        ImGui::PopStyleColor  ();
    }

    bool search (const char * id, char * text, std::size_t size, const char * placeholder)
    {
        const ImVec2 corner = ImGui::GetCursorScreenPos ();
        const ImVec2 inside = ImGui::GetStyle ().FramePadding;

        ImGui::PushID       (id);
        ImGui::PushStyleVar (ImGuiStyleVar_FrameRounding, ImGui::GetFrameHeight () * 0.5f * std::min (current_options.corners, 1.f));
        ImGui::PushStyleVar (ImGuiStyleVar_FramePadding,  { inside.x + em () * 1.3f, inside.y });

        const bool changed = ImGui::InputTextWithHint ("##text", placeholder, text, size, ImGuiInputTextFlags_EscapeClearsAll);

        ImGui::PopStyleVar (2);
        ImGui::PopID       ();

        const float picture = em () * 0.85f;

        draw_icon (*ImGui::GetWindowDrawList (), Icon::search, { corner.x + inside.x, corner.y + (ImGui::GetItemRectSize ().y - picture) * 0.5f }, picture, color (theme ().dim));

        return changed;
    }

    // ------------------------------------------------------------------------
    // Values

    void property (const char * label, float widget)
    {
        const float  available = ImGui::GetContentRegionAvail ().x;
        const float  usual     = std::clamp (available * 0.36f, em () * 4.5f, em () * 11.f);
        const float  air       = em () * 0.4f;
        const float  start     = ImGui::GetCursorPosX ();
        const ImVec2 corner    = ImGui::GetCursorScreenPos ();
        const char * end       = ImGui::FindRenderedTextEnd (label);
        const ImVec2 text      = ImGui::CalcTextSize (label, end);

        // A long name takes what the widget can leave; if it still does not fit, it ends in "..." and
        // the whole of it is shown under the mouse.

        const float column = std::max (usual, std::min (text.x + air, available - em () * widget));
        const bool  fits   = text.x <= column - air + 0.5f;

        ImGui::AlignTextToFramePadding ();

        const ImVec2 place = ImGui::GetCursorScreenPos ();
        const float  top   = place.y + ImGui::GetCurrentWindow ()->DC.CurrLineTextBaseOffset;
        const float  right = corner.x + column - air;

        ImGui::Dummy          ({ std::max (column - air, 1.f), ImGui::GetTextLineHeight () });
        const bool hovered = ImGui::IsItemHovered ();

        ImGui::PushStyleColor     (ImGuiCol_Text, color (blend (theme ().dim, theme ().text, 0.45f)));
        ImGui::RenderTextEllipsis (ImGui::GetWindowDrawList (), { place.x, top }, { right, top + text.y }, right, label, end, &text);
        ImGui::PopStyleColor      ();

        if (!fits && hovered) ImGui::SetTooltip ("%.*s", int(end - label), label);

        ImGui::SameLine         (start + column);
        ImGui::SetNextItemWidth (-FLT_MIN);
    }

    bool toggle (const char * label, bool & value)
    {
        property (label, 2.5f);

        const float  height = ImGui::GetFrameHeight (), track = height * 0.68f, width = track * 1.85f;
        const ImVec2 corner = ImGui::GetCursorScreenPos ();

        const bool pressed = ImGui::InvisibleButton (label, { width, height });

        if (pressed) value = !value;

        // The knob slides.

        // With its label: two of the same card would move the same knob.
        ImGui::PushID (label);
        const ImGuiID slides = ImGui::GetID ("slide");
        ImGui::PopID ();

        // The first time it is where it says, without moving there.
        if (value && ImGui::GetStateStorage ()->GetFloat (slides, -1.f) < 0.f) ImGui::GetStateStorage ()->SetFloat (slides, 1.f);

        const float place = animate (slides, value ? 1.f : 0.f);

        ImDrawList & list = *ImGui::GetWindowDrawList ();

        const float top = corner.y + (height - track) * 0.5f, radius = track * 0.5f;

        list.AddRectFilled   ({ corner.x, top }, { corner.x + width, top + track }, color (blend (blend (theme ().raised, theme ().text, 0.12f), theme ().accent, place)), radius);
        list.AddCircleFilled ({ corner.x + radius + place * (width - track), top + radius }, radius * 0.74f, IM_COL32_WHITE);

        if (ImGui::IsItemHovered ()) list.AddRect ({ corner.x, top }, { corner.x + width, top + track }, color (theme ().accent, 0.8f), radius, 1.5f);

        return pressed;
    }

    bool drag (const char * label, float & value, float speed, float low, float high, const char * format)
    {
        property (label);
        ImGui::PushID (label);
        const bool changed = ImGui::DragFloat ("##value", &value, speed, low, high, format, low < high ? ImGuiSliderFlags_AlwaysClamp : ImGuiSliderFlags_NoRoundToFormat);
        ImGui::PopID ();
        return changed;
    }

    bool drag (const char * label, int & value)
    {
        property (label);
        ImGui::PushID (label);
        const bool changed = ImGui::DragInt ("##value", &value, 0.1f);
        ImGui::PopID ();
        return changed;
    }

    bool slider (const char * label, float & value, float low, float high, const char * format)
    {
        property (label);

        // The part under the value is filled with the gradient of the theme.

        const ImVec2 corner = ImGui::GetCursorScreenPos ();
        const float  width  = ImGui::CalcItemWidth (), height = ImGui::GetFrameHeight ();
        const float  place  = std::clamp ((value - low) / (high - low), 0.f, 1.f);
        const float  round  = ImGui::GetStyle ().FrameRounding;

        ImDrawList & list = *ImGui::GetWindowDrawList ();

        list.AddRectFilled (corner, { corner.x + width, corner.y + height }, color (theme ().raised), round);

        // The gradient is over the whole track, cut at the value: soft, so that the number is read, and
        // solid in a line at the bottom.
        if (place > 0.f && painter)
        {
            const ImVec2 to (corner.x + width, corner.y + height);

            list.PushClipRect (corner, { corner.x + width * place, to.y }, true);
            draw_strip        (list, corner, to, painter->ramp (theme (), fill_opacity), 1.f, round, 0);
            list.PopClipRect  ();

            list.PushClipRect (corner.x < to.x ? ImVec2(corner.x, to.y - std::round (px (4.f))) : corner, { corner.x + width * place, to.y }, true);
            draw_strip        (list, corner, to, painter->ramp (theme ()), 1.f, round, 0);
            list.PopClipRect  ();
        }

        // The mark of the value. Where the number is, in the middle, only its two ends: it would read "5|00".
        const float line = corner.x + std::clamp (width * place, 2.f, width - 2.f);

        char number[64];
        std::snprintf (number, sizeof(number), format, double(value));

        const ImU32 mark = color (theme ().text, 0.9f);

        if (std::abs (line - (corner.x + width * 0.5f)) < ImGui::CalcTextSize (number).x * 0.5f + px (3.f))
        {
            const float end = ImGui::GetStyle ().FramePadding.y + px (1.f);

            list.AddLine ({ line, corner.y + px (1.f) },          { line, corner.y + end },                mark, px (2.f));
            list.AddLine ({ line, corner.y + height - end },      { line, corner.y + height - px (1.f) },  mark, px (2.f));
        }
        else list.AddLine ({ line, corner.y + px (3.f) }, { line, corner.y + height - px (3.f) }, mark, px (2.f));

        for (const ImGuiCol place_of_color : { ImGuiCol_FrameBg, ImGuiCol_FrameBgHovered, ImGuiCol_FrameBgActive, ImGuiCol_SliderGrab, ImGuiCol_SliderGrabActive })
        {
            ImGui::PushStyleColor (place_of_color, IM_COL32(0, 0, 0, 0));
        }

        ImGui::PushID (label);
        const bool changed = ImGui::SliderFloat ("##value", &value, low, high, format);
        ImGui::PopID ();

        ImGui::PopStyleColor (5);

        return changed;
    }

    namespace
    {

        bool edit_axes (const char * label, float * values, int count, float speed)
        {
            static constexpr const char * names[] = { "X", "Y", "Z" };
            static constexpr Tint         tints[] = { Tint::red, Tint::green, Tint::blue };

            property (label);
            ImGui::PushID (label);

            const float gap   = em () * 0.3f, chip = em () * 1.15f, round = ImGui::GetStyle ().FrameRounding;
            const float each  = std::floor ((ImGui::GetContentRegionAvail ().x - gap * float(count - 1)) / float(count));
            const float field = std::max (each - chip, em ());

            // With room, three decimals.
            const char * const format = field > em () * 4.2f ? "%.3f" : field > em () * 2.6f ? "%.2f" : "%.1f";

            bool changed = false;

            for (int axis = 0; axis < count; ++axis)
            {
                if (axis > 0) ImGui::SameLine (0.f, gap);

                const ImVec2 corner = ImGui::GetCursorScreenPos ();
                const float  height = ImGui::GetFrameHeight ();

                ImGui::PushID (axis);
                ImGui::SetCursorScreenPos ({ corner.x + chip, corner.y });
                ImGui::SetNextItemWidth   (field);
                ImGui::PushStyleVar       (ImGuiStyleVar_FramePadding, { em () * 0.2f, ImGui::GetStyle ().FramePadding.y });

                // Rounding leaves things like -0.00001, which would be read as "-0.00".
                float shown = std::abs (values[axis]) < 0.0005f ? 0.f : values[axis];

                if (ImGui::DragFloat ("##axis", &shown, speed, 0.f, 0.f, format, ImGuiSliderFlags_NoRoundToFormat)) { values[axis] = shown; changed = true; }

                ImGui::PopStyleVar ();
                ImGui::PopID       ();

                const glm::vec3 & tint = theme ().get (tints[axis]);
                const ImVec2      text = ImGui::CalcTextSize (names[axis]);

                ImDrawList & list = *ImGui::GetWindowDrawList ();
                list.AddRectFilled (corner, { corner.x + chip + round * 0.5f, corner.y + height }, color (tint), round, ImDrawFlags_RoundCornersLeft);
                list.AddText       ({ corner.x + (chip - text.x) * 0.5f, corner.y + (height - text.y) * 0.5f }, text_over (tint), names[axis]);
            }

            ImGui::PopID ();

            return changed;
        }

    }

    bool edit (const char * label, glm::vec2 & value, float speed) { return edit_axes (label, glm::value_ptr (value), 2, speed); }
    bool edit (const char * label, glm::vec3 & value, float speed) { return edit_axes (label, glm::value_ptr (value), 3, speed); }

    bool edit_text (const char * id, std::string & value, const char * placeholder, float width)
    {
        char buffer[256];
        std::snprintf (buffer, sizeof(buffer), "%s", value.c_str ());

        ImGui::SetNextItemWidth (width > 0.f ? width : -FLT_MIN);

        if (!ImGui::InputTextWithHint (id, placeholder, buffer, sizeof(buffer))) return false;

        value = buffer;
        return true;
    }

    bool edit_lines (const char * id, std::string & value, int lines)
    {
        // The text of ImGui is an array: the string grows when it asks for more room.
        const auto grow = [] (ImGuiInputTextCallbackData * data)
        {
            if (data->EventFlag == ImGuiInputTextFlags_CallbackResize)
            {
                std::string & text = *static_cast< std::string * >(data->UserData);
                text.resize (std::size_t(data->BufTextLen));
                data->Buf = text.data ();
            }
            return 0;
        };

        const ImVec2 size (-FLT_MIN, ImGui::GetTextLineHeight () * float(lines) + ImGui::GetStyle ().FramePadding.y * 2.f);

        return ImGui::InputTextMultiline (id, value.data (), value.capacity () + 1, size, ImGuiInputTextFlags_CallbackResize, grow, &value);
    }

    bool edit (const char * label, std::string & value)
    {
        property (label);
        ImGui::PushID (label);
        const bool changed = edit_text ("##value", value);
        ImGui::PopID ();
        return changed;
    }

    bool edit_color (const char * label, glm::vec3 & value)
    {
        property (label);
        ImGui::PushID (label);

        const float  width  = ImGui::GetContentRegionAvail ().x, height = ImGui::GetFrameHeight ();
        const ImVec2 corner = ImGui::GetCursorScreenPos ();

        // A wide sample with its code; the wheel is inside.

        const ImVec4 shown = color4 (glm::clamp (value, 0.f, 1.f));

        if (ImGui::ColorButton ("##sample", shown, ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoDragDrop, { width, height })) ImGui::OpenPopup ("wheel");

        char code[16];
        std::snprintf (code, sizeof(code), "#%02X%02X%02X", int(shown.x * 255.f + 0.5f), int(shown.y * 255.f + 0.5f), int(shown.z * 255.f + 0.5f));

        ImGui::GetWindowDrawList ()->AddText ({ corner.x + em () * 0.5f, corner.y + ImGui::GetStyle ().FramePadding.y }, text_over (glm::vec3(shown.x, shown.y, shown.z)), code);

        bool changed = false;

        if (ImGui::BeginPopup ("wheel"))
        {
            ImGui::SetNextItemWidth (em () * 14.f);
            changed = ImGui::ColorPicker3 ("##wheel", glm::value_ptr (value), ImGuiColorEditFlags_PickerHueWheel | ImGuiColorEditFlags_NoSidePreview);
            ImGui::EndPopup ();
        }

        ImGui::PopID ();

        return changed;
    }

    // ------------------------------------------------------------------------
    // Groups

    bool begin_card (const char * label, Icon icon, Tint tint, bool * more, bool marked)
    {
        const glm::vec3 & own  = theme ().get (tint);
        const ImGuiID     id   = ImGui::GetID (label);

        bool & open = *ImGui::GetStateStorage ()->GetBoolRef (id, true);

        const float height = em () * 1.9f, round = ImGui::GetStyle ().ChildRounding;

        ImGui::PushStyleColor (ImGuiCol_ChildBg, color (blend (theme ().window, theme ().raised, 0.42f)));
        ImGui::PushStyleVar   (ImGuiStyleVar_WindowPadding, { em () * 0.6f, 0.f });
        ImGui::BeginChild     (id, { 0.f, 0.f }, ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding);
        ImGui::PopStyleVar    ();
        ImGui::PopStyleColor  ();

        // The title.

        const ImVec2 corner = ImGui::GetWindowPos ();
        const float  width  = ImGui::GetWindowWidth ();
        const float  dots   = more ? height : 0.f;

        ImGui::SetCursorPos (ImVec2(0.f, 0.f));

        if (ImGui::InvisibleButton ("title", { std::max (width - dots, 1.f), height })) open = !open;

        const bool hovered = ImGui::IsItemHovered ();

        if (more)
        {
            ImGui::SameLine (0.f, 0.f);
            ImGui::PushID   (label);
            if (icon_button ("more", Icon::more, tint, "Options", false, height)) *more = true;
            ImGui::PopID    ();
        }

        ImDrawList & list = *ImGui::GetWindowDrawList ();

        const ImDrawFlags corners = open ? ImDrawFlags_RoundCornersTop : ImDrawFlags_RoundCornersAll;

        // A strip of the colour of the component that fades to the right.

        const glm::vec3 ground = blend (theme ().window, theme ().raised, 0.42f);

        draw_fade (list, corner, { corner.x + width, corner.y + height }, ui::tone (own, ground, hovered ? 0.52f : 0.42f),
                   ui::tone (theme ().get (fading_into (tint)), ground, hovered ? 0.18f : 0.10f), round, corners);

        list.AddRectFilled (corner, { corner.x + em () * 0.3f, corner.y + height }, color (own), round, open ? ImDrawFlags_RoundCornersTopLeft : ImDrawFlags_RoundCornersLeft);

        const float picture = em () * 1.1f, arrow = em () * 0.75f;

        // The arrow turns, from the right when folded to down when open.

        const ImGuiID turns = ImGui::GetID ("turn");

        if (open && ImGui::GetStateStorage ()->GetFloat (turns, -1.f) < 0.f) ImGui::GetStateStorage ()->SetFloat (turns, 1.f);

        const float  turned = animate (turns, open ? 1.f : 0.f);
        const ImVec2 arrow_at (corner.x + em () * 0.6f, corner.y + (height - arrow) * 0.5f);
        const int    first_vertex = list.VtxBuffer.Size;

        draw_icon (list, Icon::right, arrow_at, arrow, color (theme ().dim));

        const ImVec2 middle (arrow_at.x + arrow * 0.5f, arrow_at.y + arrow * 0.5f);
        const float  angle = turned * glm::half_pi< float >(), cosine = std::cos (angle), sine = std::sin (angle);

        for (int i = first_vertex; i < list.VtxBuffer.Size; ++i)
        {
            ImVec2 &    point = list.VtxBuffer[i].pos;
            const float x     = point.x - middle.x, y = point.y - middle.y;

            point = { middle.x + x * cosine - y * sine, middle.y + x * sine + y * cosine };
        }
        draw_icon (list, icon, { corner.x + em () * 1.6f, corner.y + (height - picture) * 0.5f }, picture, color (own));

        ImGui::PushFont (bold_font, 0.f);
        list.AddText    ({ corner.x + em () * 3.05f, corner.y + (height - ImGui::GetTextLineHeight ()) * 0.5f }, color (theme ().text), label, ImGui::FindRenderedTextEnd (label));
        ImGui::PopFont  ();

        if (marked)
        {
            const float x = corner.x + em () * 3.6f + ImGui::CalcTextSize (label).x * 1.08f;
            list.AddCircleFilled ({ x, corner.y + height * 0.5f }, em () * 0.2f, color (Tint::teal));
            if (hovered) ImGui::SetTooltip ("It is not like the prefab");
        }

        ImGui::SetCursorPos ({ em () * 0.6f, height + (open ? em () * 0.45f : 0.f) });

        // Folded there is nothing after the title, and ImGui wants something where the cursor is moved.
        if (!open) ImGui::Dummy ({ 0.f, 0.f });

        // What it has appears little by little. The height is not animated: what is under it would
        // move while the mouse goes there.
        ImGui::PushStyleVar (ImGuiStyleVar_Alpha, ImGui::GetStyle ().Alpha * (open ? std::clamp (turned, 0.05f, 1.f) : 1.f));

        // The same names in two components are different widgets.
        ImGui::PushID (label);

        return open;
    }

    void end_card ()
    {
        ImGui::PopID       ();
        ImGui::PopStyleVar ();                                          // of the fade

        // Some air under the last value.
        if (ImGui::GetCursorPosY () > em () * 2.f) ImGui::Dummy ({ 0.f, em () * 0.05f });

        ImGui::EndChild ();
    }

    namespace
    {

        /// The body of a tab goes from more of its colour at the top to less, and the line over it
        /// melts into the next tint.
        void melt_tab (ImDrawList & list, const ImRect & tab, ImU32 body, ImU32 line, Tint tint)
        {
            const glm::vec3 & own    = theme ().get (tint);
            const glm::vec3   top    = tone (own, 0.30f), bottom = tone (own, 0.13f);
            const glm::vec3   melts  = melted (theme (), tint);
            constexpr ImU32   colors = IM_COL32_R_SHIFT == 0 ? 0x00FFFFFF : 0xFFFFFF00;

            for (ImDrawVert & vertex : list.VtxBuffer)
            {
                if (vertex.pos.x < tab.Min.x - 1.f || vertex.pos.x > tab.Max.x + 1.f || vertex.pos.y < tab.Min.y - 1.f || vertex.pos.y > tab.Max.y + 1.f) continue;

                const bool is_body = (vertex.col & colors) == (body & colors), is_line = (vertex.col & colors) == (line & colors);

                if (!is_body && !is_line) continue;

                const float across = std::clamp ((vertex.pos.x - tab.Min.x) / std::max (tab.GetWidth  (), 1.f), 0.f, 1.f);
                const float down   = std::clamp ((vertex.pos.y - tab.Min.y) / std::max (tab.GetHeight (), 1.f), 0.f, 1.f);

                const glm::vec3 value = is_line ? glm::mix (own, melts, across) : glm::mix (top, bottom, down);

                vertex.col = (color (value) & colors) | (vertex.col & ~colors);
            }
        }

    }

    bool begin_panel (const char * name, Icon icon, Tint tint, bool * open, ImGuiWindowFlags flags)
    {
        const glm::vec3 & own = theme ().get (tint);

        // The tab remembers these colours with its window. They are flat: what melts is painted over them
        // afterwards, in the vertices that have them, so that the name and the cross stay on top.

        const glm::vec3 line = own, body = ui::tone (own, 0.13f);

        ImGui::PushStyleColor (ImGuiCol_TabSelectedOverline,       color (line));
        ImGui::PushStyleColor (ImGuiCol_TabDimmedSelectedOverline, color (line));
        ImGui::PushStyleColor (ImGuiCol_TabHovered,                color (ui::tone (own, 0.35f)));
        ImGui::PushStyleColor (ImGuiCol_TabSelected,               color (body));
        ImGui::PushStyleColor (ImGuiCol_TabDimmedSelected,         color (body));

        // In a narrow place the tabs that are not in front show only their icon.

        const bool        compact = is_crowded_tab (name);
        const std::string title   = (compact ? with_gap ("") : with_gap (name)) + "###" + name;

        const bool visible = ImGui::Begin (title.c_str (), compact ? nullptr : open, flags | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoFocusOnAppearing);

        ImGui::PopStyleColor (5);

        ImGuiWindow & window = *ImGui::GetCurrentWindow ();

        const float size = em ();

        if (window.DockIsActive && window.DockNode && window.DockNode->HostWindow)
        {
            // Drawn over the tab, in the window that has the tabs.

            const ImRect & tab = window.DC.DockTabItemRect;

            if (tab.GetWidth () > size * 2.f && !window.DockNode->IsHiddenTabBar ())
            {
                ImDrawList & list = *window.DockNode->HostWindow->DrawList;

                melt_tab (list, tab, color (body), color (line), tint);

                list.PushClipRect (tab.Min, tab.Max, false);
                draw_icon         (list, icon, { tab.Min.x + ImGui::GetStyle ().FramePadding.x, tab.Min.y + (tab.GetHeight () - size) * 0.5f }, size, color (own));
                list.PopClipRect  ();
            }

            if (compact && ImGui::IsMouseHoveringRect (tab.Min, tab.Max, false) && ImGui::GetCurrentContext ()->HoveredWindow == window.DockNode->HostWindow)
            {
                ImGui::SetTooltip ("%s", name);
            }
        }
        else if (!(flags & ImGuiWindowFlags_NoTitleBar))
        {
            const ImRect bar = window.TitleBarRect ();

            window.DrawList->PushClipRect (bar.Min, bar.Max, false);
            draw_icon (*window.DrawList, icon, { bar.Min.x + ImGui::GetStyle ().FramePadding.x, bar.Min.y + (bar.GetHeight () - size) * 0.5f }, size, color (own));
            window.DrawList->PopClipRect ();
        }

        // A little of its colour under the top of the panel. Not around the scene nor the material: they
        // are judged by their colours.
        if (visible && tint != Tint::yellow && icon != Icon::material)
        {
            const ImRect & inner = window.InnerRect;

            const ImU32 top    = color (ui::tone (own, theme ().is_light () ? 0.10f : 0.13f));
            const ImU32 bottom = color (theme ().window);

            window.DrawList->PushClipRect            (inner.Min, inner.Max, false);
            window.DrawList->AddRectFilledMultiColor (inner.Min, { inner.Max.x, std::min (inner.Min.y + size * 4.5f, inner.Max.y) }, top, top, bottom, bottom);
            window.DrawList->PopClipRect             ();
        }

        return visible;
    }

    void end_panel () { ImGui::End (); }

}
