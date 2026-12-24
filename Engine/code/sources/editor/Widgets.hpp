// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "editor/Icons.hpp"
#include "editor/Theme.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <imgui.h>

/// The widgets of the editor: Dear ImGui with the colours of the theme, icons, and the name of
/// each value in a column at its left.
namespace engine
{
    class Paints;
}

namespace engine::ui
{

    // ---- Style

    const Theme & theme ();

    /// What the user chooses besides the colours, and the scale of the monitor.
    struct Style_Options
    {
        float scale        = 1.f;                           // of everything
        float corners      = 1.f;                           // how round, 0 is square
        float spacing      = 1.f;                           // how much air
        float screen_scale = 1.f;
        bool  less_motion  = false;
    };

    /// Between frames.
    void set_style (const Theme & theme, const Style_Options & options);

    bool  has_less_motion ();
    float roundness       ();                               // of the options, for what is drawn by hand

    /// Once, after creating the context of ImGui. The fonts are the ones of Windows; without them, the one of ImGui.
    void load_fonts ();

    ImFont * bold      ();
    ImFont * monospace ();

    ImU32  color  (const glm::vec3 & value, float opacity = 1.f);
    ImU32  color  (Tint tint, float opacity = 1.f);
    ImVec4 color4 (const glm::vec3 & value, float opacity = 1.f);
    ImVec4 color4 (Tint tint, float opacity = 1.f);

    /// `amount` of a colour over the windows, or over `ground`, as tone_over.
    glm::vec3 tone (const glm::vec3 & color, float amount);
    glm::vec3 tone (const glm::vec3 & color, const glm::vec3 & ground, float amount);

    /// The unit for every size: the height of the text.
    float em ();

    /// Pixels at 100 % to pixels now, for what does not come from em ().
    float px (float size);

    /// Docked windows keep their size in pixels: `factor` changes all of them.
    void rescale_docks (float factor);

    // ---- Changes that no widget holds

    /// Something was changed by a key, a menu or a button of a hand drawn editor: it is a step to undo.
    void mark_touched ();

    /// True once after mark_touched.
    bool take_touched ();

    // ---- Drawing

    void draw_icon     (ImDrawList & list, Icon icon, const ImVec2 & corner, float size, ImU32 color);

    /// Who makes the pictures with the gradients. Without one, nothing is drawn of them.
    void set_paints    (Paints * paints);

    /// The cube of the engine, with three of the tints.
    void draw_logo     (ImDrawList & list, const ImVec2 & corner, float size);

    /// The gradient of a theme from left to right, with round corners if asked.
    void draw_gradient (ImDrawList & list, const ImVec2 & from, const ImVec2 & to, const Theme & theme,
                        float opacity = 1.f, float round = 0.f, ImDrawFlags corners = 0);

    /// The one of the theme.
    void draw_gradient (ImDrawList & list, const ImVec2 & from, const ImVec2 & to, float opacity = 1.f);

    /// Liquid paint with the colours of a theme. More `zoom` shows bigger shapes of less of it. With
    /// `moves` it flows slowly while the window has the focus.
    void draw_paint    (ImDrawList & list, const ImVec2 & from, const ImVec2 & to, const Theme & theme, float zoom,
                        float round = 0.f, ImDrawFlags corners = 0, bool moves = false);

    /// The box under a text that is over the paint.
    void draw_glass    (ImDrawList & list, const ImVec2 & from, const ImVec2 & to, float round);

    /// Two solid colours, one into the other. `way` is (1,0) to the right, (0,1) down and (1,1) across.
    void draw_fade     (ImDrawList & list, const ImVec2 & from, const ImVec2 & to, const glm::vec3 & first, const glm::vec3 & last,
                        float round = 0.f, ImDrawFlags corners = 0, const ImVec2 & way = { 1.f, 0.f });

    /// A tint that melts into the next one: main buttons, the chosen part of a group.
    void draw_melted   (ImDrawList & list, const ImVec2 & from, const ImVec2 & to, Tint tint, float round = 0.f, ImDrawFlags corners = 0);

    /// The background of what is chosen in a list, with its mark at the left.
    void draw_chosen_row (ImDrawList & list, const ImVec2 & from, const ImVec2 & to, Tint tint, float round);

    /// Paint at the top of the current window, fading into it. Returns its height. What goes over it
    /// is drawn afterwards, on glass.
    float paint_header (float height, float zoom, bool moves = false);

    /// Round paint with an icon, a title and a hint, in the middle of the width.
    void empty_state   (Icon icon, const char * title, const char * text);

    /// The gradient of the theme around a round rectangle, with a soft light outside. `size` is the
    /// one of a text for a window; `over_all` draws it outside of what clips the list too.
    void draw_glow_frame (ImDrawList & list, const ImVec2 & from, const ImVec2 & to, float round, bool moves, float size, bool over_all);

    /// The same around a rectangle, moving.
    void draw_moving_border (ImDrawList & list, const ImVec2 & from, const ImVec2 & to, float thickness);

    // ---- Movement. With less motion nothing moves or shines.

    /// A value that follows the goal, kept by the window under that id.
    float animate  (ImGuiID id, float goal, float speed = 14.f);

    /// Something that has just been found or made shines for a moment.
    void  pulse    (std::uint64_t what);
    float pulse_of (std::uint64_t what);                                // from 1 to 0

    /// The name under which a file or a material shines. Entities do with their number.
    std::uint64_t pulse_id (std::string_view path);

    /// The light of a pulse over the last item, or over that rectangle.
    void  draw_pulse (ImDrawList & list, const ImVec2 & from, const ImVec2 & to, std::uint64_t what, float round);

    /// Once in each frame.
    void  update_pulses (float delta_time);

    // ---- Buttons and text

    /// One of the parts of a segmented control.
    struct Segment
    {
        const char * name;
        Icon         icon;
        Tint         tint;
    };

    /// Buttons side by side over the whole width, of which one is chosen. When their names do not fit they
    /// show only the icon, and the name in a tooltip. True when another one is chosen.
    bool segmented   (const char * id, int & chosen, const Segment * segments, int count);

    bool icon_button (const char * id, Icon icon, Tint tint, const char * tooltip = nullptr, bool active = false, float size = 0.f);

    /// A button that stands out, with an icon and a text. With `to_red` its colour is that far from
    /// green to red, for the one that changes between both.
    bool big_button  (const char * label, Icon icon, Tint tint, const ImVec2 & size = { 0.f, 0.f }, const float * to_red = nullptr);

    bool menu_item   (Icon icon, Tint tint, const char * label, const char * shortcut = nullptr, bool selected = false, bool enabled = true);
    bool begin_menu  (Icon icon, Tint tint, const char * label, bool enabled = true);

    void icon_text   (Icon icon, Tint tint, const char * text);
    void hint        (const char * text);                               // in the soft colour, in several lines if needed

    /// Text box with a magnifying glass. The width is the one of the next item.
    bool search      (const char * id, char * text, std::size_t size, const char * placeholder);

    // ---- Values: the label at the left, the widget at the right. True when the value changes.

    /// Writes the label and leaves the cursor, and the width, ready for a widget. A long label takes
    /// room from a widget that does not need it: `widget` is what it needs, in texts.
    void property    (const char * label, float widget = 9.f);

    bool toggle      (const char * label, bool & value);
    bool drag        (const char * label, float & value, float speed = 0.05f, float low = 0.f, float high = 0.f, const char * format = "%.2f");
    bool drag        (const char * label, int & value);
    bool slider      (const char * label, float & value, float low, float high, const char * format = "%.2f");
    bool edit        (const char * label, glm::vec2 & value, float speed = 0.05f);
    bool edit        (const char * label, glm::vec3 & value, float speed = 0.05f);
    bool edit        (const char * label, std::string & value);
    bool edit_color  (const char * label, glm::vec3 & value);

    /// The same without a label, over the whole width if there is none.
    bool edit_text   (const char * id, std::string & value, const char * placeholder = "", float width = 0.f);

    /// Text of several lines.
    bool edit_lines  (const char * id, std::string & value, int lines = 3);

    // ---- Groups

    /// A block with a coloured title that folds. Always call end_card. `more` becomes true when its
    /// three dots are pressed; without it there are none. `marked` puts a dot after the title.
    bool begin_card  (const char * label, Icon icon, Tint tint, bool * more = nullptr, bool marked = false);
    void end_card    ();

    /// A window that can be docked, with its icon in the tab. Always call end_panel.
    bool begin_panel (const char * name, Icon icon, Tint tint, bool * open = nullptr, ImGuiWindowFlags flags = 0);
    void end_panel   ();

}
