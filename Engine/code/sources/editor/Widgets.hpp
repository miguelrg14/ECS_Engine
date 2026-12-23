// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "editor/Icons.hpp"
#include "editor/Theme.hpp"

#include <cstddef>
#include <string>
#include <vector>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <imgui.h>

/// The widgets of the editor: Dear ImGui with the colours of the theme, icons, and the name of
/// each value in a column at its left.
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

    /// The gradient of the theme, from left to right.
    void draw_gradient (ImDrawList & list, const ImVec2 & from, const ImVec2 & to, float opacity = 1.f);

    /// The same around a rectangle, moving.
    void draw_moving_border (ImDrawList & list, const ImVec2 & from, const ImVec2 & to, float thickness);

    // ---- Buttons and text

    bool icon_button (const char * id, Icon icon, Tint tint, const char * tooltip = nullptr, bool active = false, float size = 0.f);

    /// A button that stands out, with an icon and a text.
    bool big_button  (const char * label, Icon icon, Tint tint, const ImVec2 & size = { 0.f, 0.f });

    bool menu_item   (Icon icon, Tint tint, const char * label, const char * shortcut = nullptr, bool selected = false, bool enabled = true);
    bool begin_menu  (Icon icon, Tint tint, const char * label, bool enabled = true);

    void icon_text   (Icon icon, Tint tint, const char * text);
    void hint        (const char * text);                               // in the soft colour, in several lines if needed

    /// Text box with a magnifying glass. The width is the one of the next item.
    bool search      (const char * id, char * text, std::size_t size, const char * placeholder);

    // ---- Values: the label at the left, the widget at the right. True when the value changes.

    /// Writes the label and leaves the cursor, and the width, ready for a widget.
    void property    (const char * label);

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
