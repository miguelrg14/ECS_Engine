// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Curve_Editor.hpp"

#include "Widgets.hpp"
#include "core/Color.hpp"

#include <glm/common.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace engine::ui
{

    namespace
    {

        int popup_frame = -10;                              // last one in which an editor was drawn

        constexpr float field_height = 2.f;                 // in em

        ImU32 mixed (const glm::vec3 & a, const glm::vec3 & b, float amount) { return color (glm::mix (a, b, amount)); }

        /// Squares of two greys, so what is transparent is seen.
        void draw_checkers (ImDrawList & list, const ImVec2 & from, const ImVec2 & to)
        {
            const float side = std::max (em () * 0.45f, 2.f);

            list.AddRectFilled (from, to, IM_COL32(205, 205, 212, 255));

            for (int row = 0; from.y + float(row) * side < to.y; ++row)
            {
                for (float x = from.x + (row % 2 ? side : 0.f); x < to.x; x += side * 2.f)
                {
                    const float y = from.y + float(row) * side;
                    list.AddRectFilled ({ x, y }, { std::min (x + side, to.x), std::min (y + side, to.y) }, IM_COL32(150, 150, 160, 255));
                }
            }
        }

        /// ImGui mixes the numbers of a picker and the gradient mixes light: many small pieces show it as it is.
        void draw_strip (ImDrawList & list, const Gradient & gradient, const ImVec2 & from, const ImVec2 & to, bool with_opacity = true)
        {
            constexpr int pieces = 96;

            if (with_opacity) draw_checkers (list, from, to);

            const auto tone = [&] (float place)
            {
                const glm::vec4 value = gradient.evaluate (place);
                return color (to_picker (glm::vec3(value)), with_opacity ? value.w : 1.f);
            };

            for (int i = 0; i < pieces; ++i)
            {
                const float a = float(i) / pieces, b = float(i + 1) / pieces;
                const ImU32 left = tone (a), right = tone (b);

                list.AddRectFilledMultiColor ({ from.x + (to.x - from.x) * a, from.y }, { from.x + (to.x - from.x) * b, to.y }, left, right, right, left);
            }
        }

        /// The curve inside a rectangle, with a soft colour under it.
        void draw_line (ImDrawList & list, const Curve & curve, const ImVec2 & from, const ImVec2 & to, float low, float high, float thickness, const glm::vec3 * tone = nullptr)
        {
            constexpr int pieces = 120;

            const float span = std::max (high - low, 1e-6f);

            const auto point = [&] (float time)
            {
                return ImVec2 (from.x + (to.x - from.x) * time, to.y - (to.y - from.y) * ((curve.evaluate (time) - low) / span));
            };

            const float base = to.y - (to.y - from.y) * std::clamp ((0.f - low) / span, 0.f, 1.f);

            const ImDrawListFlags flags = list.Flags;
            list.Flags &= ~ImDrawListFlags_AntiAliasedFill;             // or every piece shows its edges

            for (int i = 0; i < pieces; ++i)
            {
                const float     a = float(i) / pieces, b = float(i + 1) / pieces;
                const ImVec2    p = point (a), q = point (b);
                const glm::vec3 paint = tone ? *tone : theme ().along_gradient (a);

                // The colour of the line, faint: toned first, or its orange and yellow would look olive underneath.
                const glm::vec3 under = theme ().is_light () ? paint : ui::tone (paint, 0.6f);

                list.AddQuadFilled ({ p.x, p.y }, { q.x, q.y }, { q.x, base }, { p.x, base }, color (under, 0.22f));
            }

            list.Flags = flags;

            for (int i = 0; i < pieces; ++i)
            {
                const float     a = float(i) / pieces, b = float(i + 1) / pieces;
                const glm::vec3 paint = tone ? *tone : theme ().along_gradient (a);

                // A light theme has pale colours: a little of the text makes them stand out.
                list.AddLine (point (a), point (b), mixed (paint, theme ().text, theme ().is_light () ? 0.25f : 0.f), thickness);
            }
        }

        /// The strip of the top of a popup: what is being edited.
        void draw_title (Icon icon, Tint tint, const char * label)
        {
            const ImVec2 corner = ImGui::GetCursorScreenPos ();
            const float  width  = ImGui::GetContentRegionAvail ().x, height = em () * 1.9f;
            const float  round  = ImGui::GetStyle ().FrameRounding;

            ImDrawList & list = *ImGui::GetWindowDrawList ();

            list.AddRectFilled (corner, { corner.x + width, corner.y + height }, color (tint, 0.18f), round);
            list.AddRectFilled (corner, { corner.x + em () * 0.3f, corner.y + height }, color (tint), round, ImDrawFlags_RoundCornersLeft);
            draw_icon          (list, icon, { corner.x + em () * 0.8f, corner.y + em () * 0.4f }, em () * 1.1f, color (tint));

            ImGui::PushFont (bold (), 0.f);
            list.AddText    ({ corner.x + em () * 2.4f, corner.y + (height - ImGui::GetTextLineHeight ()) * 0.5f }, color (theme ().text), label, ImGui::FindRenderedTextEnd (label));
            ImGui::PopFont  ();

            ImGui::Dummy ({ width, height });
        }

        /// The note of several objects, until the first change makes them equal.
        void draw_note (const Shared_Value & shared, const char * kind, bool changed)
        {
            ImGuiStorage & storage = *ImGui::GetStateStorage ();
            const ImGuiID  id      = ImGui::GetID ("different");

            if (ImGui::IsWindowAppearing ()) storage.SetBool (id, shared.objects > 1 && shared.is_different && shared.is_different ());
            if (changed)                     storage.SetBool (id, false);

            if (!storage.GetBool (id)) return;

            ImGui::PushTextWrapPos (ImGui::GetCursorPosX () + em () * 24.f);
            ImGui::PushStyleColor  (ImGuiCol_Text, color (Tint::orange));
            ImGui::Text            ("%zu objects with different %s. The first change gives them this one.", shared.objects, kind);
            ImGui::PopStyleColor   ();
            ImGui::PopTextWrapPos  ();
        }

        /// The box of a field, which opens the popup "value". Returns its corners.
        std::pair< ImVec2, ImVec2 > draw_field_button (const char * label)
        {
            property (label);

            const ImVec2 corner = ImGui::GetCursorScreenPos ();
            const ImVec2 size (std::max (ImGui::GetContentRegionAvail ().x, em () * 3.f), em () * field_height);

            if (ImGui::InvisibleButton ("##field", size)) ImGui::OpenPopup ("value");

            if (ImGui::IsItemHovered ()) ImGui::SetTooltip ("Click to edit");

            return { corner, { corner.x + size.x, corner.y + size.y } };
        }

        float nice_step (float span)
        {
            const float raw  = span / 20.f;
            const float unit = std::pow (10.f, std::floor (std::log10 (raw)));

            return unit * (raw / unit < 1.5f ? 1.f : raw / unit < 3.5f ? 2.f : raw / unit < 7.5f ? 5.f : 10.f);
        }

        // ------------------------------------------------------------------------
        // Curve

        constexpr const char * shape_names[]        = { "Smooth", "Straight", "Step", "Free" };
        constexpr const char * curve_preset_names[] = { "Constant", "Grow", "Shrink", "Soft", "Bell" };
        constexpr Tint         preset_tints[]       = { Tint::teal, Tint::green, Tint::orange, Tint::blue, Tint::pink };

        /// What has to be remembered between frames of the popup.
        struct Curve_State
        {
            int    chosen = 0;
            int    held   = 0;                              // 0 nothing, 1 a key, 2 the handle before it, 3 the one after
            int    axis   = 0;                              // with Shift: 1 only time, 2 only value
            bool   moved  = false;
            float  low    = 0.f, high = 1.f;                // of the canvas; frozen while something is held
            ImVec2 start {};                                // where the key was when it was taken, in time and value
        };

        Curve_State curve_state;                            // only one popup is open at a time

        bool draw_canvas (Curve & value)
        {
            Curve_State & state = curve_state;
            const ImGuiIO & io  = ImGui::GetIO ();

            std::vector< Curve::Key > keys = value.get_keys ();

            state.chosen = std::clamp (state.chosen, 0, int(keys.size ()) - 1);

            const ImVec2 corner = ImGui::GetCursorScreenPos ();
            const ImVec2 size (em () * 24.f, em () * 11.f);

            ImGui::InvisibleButton ("canvas", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);

            const bool hovered = ImGui::IsItemHovered ();
            const bool active  = ImGui::IsItemActive ();

            if (!active) state.held = 0;

            if (state.held == 0)
            {
                auto [low, high] = value.get_range ();

                low  = std::min (low, 0.f);
                high = std::max (high, low + 0.1f);

                state.low  = low < 0.f ? low - (high - low) * 0.08f : 0.f;
                state.high = high + (high - low) * 0.12f;
            }

            const float margin = em () * 0.6f;
            const ImVec2 from (corner.x + margin, corner.y + margin), to (corner.x + size.x - margin, corner.y + size.y - margin);

            const float span = state.high - state.low;

            const auto at = [&] (float time, float height)
            {
                return ImVec2 (from.x + (to.x - from.x) * time, to.y - (to.y - from.y) * ((height - state.low) / span));
            };

            const auto time_of  = [&] (float x) { return (x - from.x) / (to.x - from.x); };
            const auto value_of = [&] (float y) { return state.low + (to.y - y) / (to.y - from.y) * span; };

            // Where the handles of the chosen key are: at the same distance whatever the slope.

            const auto handle = [&] (const Curve::Key & key, bool after)
            {
                const float side   = after ? 1.f : -1.f;
                const ImVec2 middle = at (key.time, key.value);
                const float x      = (to.x - from.x), y = -(after ? key.slope_out : key.slope_in) * (to.y - from.y) / span;
                const float length = std::max (std::sqrt (x * x + y * y), 1e-3f);

                return ImVec2 (middle.x + side * x / length * em () * 2.6f, middle.y + side * y / length * em () * 2.6f);
            };

            const auto is_near = [&] (const ImVec2 & point)
            {
                const float x = io.MousePos.x - point.x, y = io.MousePos.y - point.y;
                return x * x + y * y < em () * em () * 0.36f;
            };

            int under = -1, under_handle = 0;

            for (std::size_t i = 0; i < keys.size (); ++i) if (is_near (at (keys[i].time, keys[i].value))) under = int(i);

            const Curve::Key & current = keys[std::size_t(state.chosen)];

            if (state.chosen > 0                     && is_near (handle (current, false))) under_handle = 2;
            if (state.chosen + 1 < int(keys.size ()) && is_near (handle (current, true ))) under_handle = 3;

            bool changed = false;

            const auto take = [&] (int key, int held)
            {
                state.chosen = key;
                state.held   = held;
                state.axis   = 0;
                state.moved  = false;
                state.start  = { keys[std::size_t(key)].time, keys[std::size_t(key)].value };
            };

            if (hovered && ImGui::IsMouseClicked (ImGuiMouseButton_Left))
            {
                if      (under_handle) take (state.chosen, under_handle);
                else if (under >= 0)   take (under, 1);
                else if (ImGui::IsMouseDoubleClicked (ImGuiMouseButton_Left) && keys.size () < Curve::most_keys)
                {
                    const float time = std::clamp (time_of (io.MousePos.x), 0.f, 1.f);

                    keys.push_back ({ time, value_of (io.MousePos.y) });
                    value.set_keys (keys);
                    keys = value.get_keys ();

                    int added = 0;
                    for (std::size_t i = 0; i < keys.size (); ++i) if (std::abs (keys[i].time - time) < std::abs (keys[std::size_t(added)].time - time)) added = int(i);

                    take (added, 1);
                    changed = true;
                    mark_touched ();
                }
            }

            if (hovered && under >= 0 && ImGui::IsMouseClicked (ImGuiMouseButton_Right))
            {
                state.chosen = under;
                ImGui::OpenPopup ("key");
            }

            // Dragging.

            if (state.held && ImGui::IsMouseDragging (ImGuiMouseButton_Left, 2.f)) state.moved = true;

            if (state.held && state.moved && ImGui::IsMouseDown (ImGuiMouseButton_Left))
            {
                const std::size_t i   = std::size_t(state.chosen);
                Curve::Key      & key = keys[i];

                if (state.held == 1)
                {
                    const ImVec2 drag = ImGui::GetMouseDragDelta (ImGuiMouseButton_Left, 0.f);

                    float time   = state.start.x + drag.x / (to.x - from.x);
                    float height = state.start.y - drag.y / (to.y - from.y) * span;

                    if (!io.KeyShift)    state.axis = 0;
                    else if (!state.axis) state.axis = std::abs (drag.x) >= std::abs (drag.y) ? 1 : 2;

                    if (state.axis == 1) height = state.start.y;
                    if (state.axis == 2) time   = state.start.x;

                    if (io.KeyCtrl)
                    {
                        const float step = nice_step (span);
                        time   = std::round (time * 20.f) / 20.f;
                        height = std::round (height / step) * step;
                    }

                    // Between its neighbours, so it stays the same key.
                    const float first = i > 0               ? keys[i - 1].time + Curve::nearest_key : 0.f;
                    const float last  = i + 1 < keys.size () ? keys[i + 1].time - Curve::nearest_key : 1.f;

                    key.time  = std::clamp (time, first, std::max (first, last));
                    key.value = height;
                }
                else
                {
                    const bool  after = state.held == 3;
                    float       time  = time_of (io.MousePos.x) - key.time;
                    const float rise  = value_of (io.MousePos.y) - key.value;

                    time = after ? std::max (time, 0.005f) : std::min (time, -0.005f);

                    const float slope = std::clamp (rise / time, -200.f, 200.f);

                    key.shape = Curve::Shape::free;

                    if (after  || !io.KeyAlt) key.slope_out = slope;
                    if (!after || !io.KeyAlt) key.slope_in  = slope;
                }

                if (keys != value.get_keys ()) { value.set_keys (keys); changed = true; }

                keys = value.get_keys ();
            }

            // The Delete key removes the chosen one. The last one stays.

            bool remove = ImGui::IsWindowFocused () && !io.WantTextInput && ImGui::IsKeyPressed (ImGuiKey_Delete, false);

            if (ImGui::BeginPopup ("key"))
            {
                for (int i = 0; i < 4; ++i)
                {
                    if (ImGui::MenuItem (shape_names[i], nullptr, keys[std::size_t(state.chosen)].shape == Curve::Shape(i)))
                    {
                        keys[std::size_t(state.chosen)].shape = Curve::Shape(i);
                        value.set_keys (keys);
                        keys    = value.get_keys ();
                        changed = true;
                        mark_touched ();
                    }
                }

                ImGui::Separator ();

                if (menu_item (Icon::trash, Tint::red, "Delete", "Del", false, keys.size () > 1)) remove = true;

                ImGui::EndPopup ();
            }

            if (remove && keys.size () > 1)
            {
                keys.erase (keys.begin () + state.chosen);
                value.set_keys (keys);
                keys         = value.get_keys ();
                state.chosen = std::min (state.chosen, int(keys.size ()) - 1);
                state.held   = 0;
                changed      = true;
                mark_touched ();
            }

            // Drawing.

            ImDrawList & list = *ImGui::GetWindowDrawList ();

            list.AddRectFilled (corner, { corner.x + size.x, corner.y + size.y }, color (theme ().deep), ImGui::GetStyle ().FrameRounding);

            for (int i = 0; i <= 4; ++i)
            {
                const float x = from.x + (to.x - from.x) * float(i) / 4.f, y = from.y + (to.y - from.y) * float(i) / 4.f;

                list.AddLine ({ x, from.y }, { x, to.y }, color (theme ().dim, 0.16f));
                list.AddLine ({ from.x, y }, { to.x, y }, color (theme ().dim, 0.16f));
            }

            list.AddLine (at (0.f, 0.f), at (1.f, 0.f), color (theme ().dim, 0.55f), px (1.5f));

            list.PushClipRect (corner, { corner.x + size.x, corner.y + size.y }, true);

            draw_line (list, value, at (0.f, state.high), at (1.f, state.low), state.low, state.high, px (2.6f));

            const Curve::Key & chosen = keys[std::size_t(state.chosen)];
            const ImVec2       middle = at (chosen.time, chosen.value);

            for (const bool after : { false, true })
            {
                if (after ? state.chosen + 1 >= int(keys.size ()) : state.chosen == 0) continue;

                const ImVec2 end    = handle (chosen, after);
                const bool   lit    = under_handle == (after ? 3 : 2) || state.held == (after ? 3 : 2);
                const float  radius = px (lit ? 6.f : 4.5f);

                list.AddLine          (middle, end, color (theme ().text, 0.6f), px (1.5f));
                list.AddCircleFilled  (end, radius, color (Tint::yellow));
                list.AddCircle        (end, radius, color (theme ().deep), 0, px (1.5f));
            }

            for (std::size_t i = 0; i < keys.size (); ++i)
            {
                const ImVec2 point  = at (keys[i].time, keys[i].value);
                const bool   picked = int(i) == state.chosen;
                const float  radius = px (picked ? 7.f : int(i) == under ? 6.5f : 5.f);

                list.AddCircleFilled (point, radius, color (picked ? theme ().accent : theme ().along_gradient (keys[i].time)));
                list.AddCircle       (point, radius, color (theme ().text), 0, px (picked ? 2.2f : 1.3f));
            }

            list.PopClipRect ();

            char text[32];
            std::snprintf (text, sizeof(text), "%.3g", double(state.high));
            list.AddText ({ from.x + px (4.f), from.y }, color (theme ().dim), text);

            std::snprintf (text, sizeof(text), "%.3g", double(state.low));
            list.AddText ({ from.x + px (4.f), to.y - ImGui::GetTextLineHeight () }, color (theme ().dim), text);

            if (hovered && !state.held && under < 0 && !under_handle) ImGui::SetItemTooltip ("Double click adds a key. Drag moves it; Shift keeps one direction, Ctrl goes in steps.\nRight click: shape and delete. Alt moves one handle only.");
            else if (state.held == 1) ImGui::SetTooltip ("%.3f  :  %.3f", double(chosen.time), double(chosen.value));

            return changed;
        }

        /// A button with the drawing of a shape.
        bool preset_button (const char * name, const Curve & shape, Tint tint, const ImVec2 & size)
        {
            const ImVec2 corner  = ImGui::GetCursorScreenPos ();
            const bool   pressed = ImGui::InvisibleButton (name, size);

            ImDrawList & list = *ImGui::GetWindowDrawList ();

            list.AddRectFilled (corner, { corner.x + size.x, corner.y + size.y }, color (tint, ImGui::IsItemHovered () ? 0.34f : 0.16f), ImGui::GetStyle ().FrameRounding);

            const glm::vec3 tone = theme ().get (tint);

            draw_line (list, shape, { corner.x + size.x * 0.14f, corner.y + size.y * 0.22f }, { corner.x + size.x * 0.86f, corner.y + size.y * 0.8f }, 0.f, 1.f, px (2.f), &tone);

            ImGui::SetItemTooltip ("%s", name);

            return pressed;
        }

        bool draw_curve_popup (const char * label, Curve & value, const Shared_Value & shared)
        {
            Curve_State & state = curve_state;

            if (ImGui::IsWindowAppearing ()) state = {};

            draw_title (Icon::animation, Tint::violet, label);

            bool changed = draw_canvas (value);

            // Presets, between the lowest and highest value of now.

            auto [low, high] = value.get_range ();

            if (high - low < 1e-4f) { low = std::min (0.f, high); if (high == low) high = low + 1.f; }

            const float gap   = ImGui::GetStyle ().ItemSpacing.x;
            const float width = (em () * 24.f - gap * 4.f) / 5.f;

            for (int i = 0; i < int(Curve_Preset::count); ++i)
            {
                if (i) ImGui::SameLine ();

                if (preset_button (curve_preset_names[i], make_curve (Curve_Preset(i), 0.f, 1.f), preset_tints[i], { width, em () * 2.3f }))
                {
                    value   = make_curve (Curve_Preset(i), low, high);
                    changed = true;
                    state.chosen = 0;
                    mark_touched ();
                }
            }

            // The chosen key.

            std::vector< Curve::Key > keys = value.get_keys ();

            state.chosen = std::clamp (state.chosen, 0, int(keys.size ()) - 1);

            const std::size_t index = std::size_t(state.chosen);
            Curve::Key        key   = keys[index];

            const float first = index > 0               ? keys[index - 1].time + Curve::nearest_key : 0.f;
            const float last  = index + 1 < keys.size () ? keys[index + 1].time - Curve::nearest_key : 1.f;

            ImGui::TextDisabled ("Key %d of %zu", state.chosen + 1, keys.size ());

            bool edited = false;

            ImGui::AlignTextToFramePadding ();
            ImGui::TextUnformatted ("Time");
            ImGui::SameLine        ();
            ImGui::SetNextItemWidth (em () * 6.f);
            edited |= ImGui::DragFloat ("##time", &key.time, 0.005f, first, std::max (first, last), "%.3f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SameLine        (0.f, em ());
            ImGui::TextUnformatted ("Value");
            ImGui::SameLine        ();
            ImGui::SetNextItemWidth (em () * 6.f);
            edited |= ImGui::DragFloat ("##value", &key.value, std::max (std::abs (high - low), 0.1f) * 0.005f, 0.f, 0.f, "%.3f");

            for (int i = 0; i < 4; ++i)
            {
                if (i) ImGui::SameLine (0.f, px (3.f));

                const bool picked = key.shape == Curve::Shape(i);

                ImGui::PushStyleColor (ImGuiCol_Button, color (theme ().accent, picked ? 0.85f : 0.14f));
                if (picked) ImGui::PushStyleColor (ImGuiCol_Text, color (choose_text_color (theme ().accent)));

                if (ImGui::Button (shape_names[i], { (em () * 24.f - px (9.f)) / 4.f, 0.f })) { key.shape = Curve::Shape(i); edited = true; mark_touched (); }

                ImGui::PopStyleColor (picked ? 2 : 1);
            }

            if (edited)
            {
                keys[index] = key;
                value.set_keys (keys);
                changed = true;
            }

            draw_note (shared, "curves", changed);

            return changed;
        }

        // ------------------------------------------------------------------------
        // Gradient

        constexpr const char * gradient_preset_names[] = { "Fire", "Smoke", "Ice", "Magic", "White fade" };

        struct Gradient_State
        {
            int  chosen  = 0;
            bool opacity = false;                           // the chosen stop is one of opacity
            bool held    = false;
        };

        Gradient_State gradient_state;

        /// The markers of one kind of stop, above the strip or below it.
        bool draw_stops (Gradient & value, bool of_opacity, float width)
        {
            Gradient_State & state = gradient_state;
            const ImGuiIO  & io    = ImGui::GetIO ();

            std::vector< Gradient::Color_Stop   > colors    = value.get_colors ();
            std::vector< Gradient::Opacity_Stop > opacities = value.get_opacities ();

            const std::size_t count  = of_opacity ? opacities.size () : colors.size ();
            const float       height = em () * 1.5f, half = em () * 0.5f;

            const ImVec2 corner = ImGui::GetCursorScreenPos ();

            ImGui::PushID (of_opacity);
            ImGui::InvisibleButton ("stops", { width, height }, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);

            const bool hovered = ImGui::IsItemHovered (), active = ImGui::IsItemActive ();

            const float from = corner.x + half, length = width - half * 2.f;

            const auto place_of = [&] (std::size_t i) { return of_opacity ? opacities[i].place : colors[i].place; };

            int under = -1;
            for (std::size_t i = 0; i < count; ++i) if (std::abs (io.MousePos.x - (from + length * place_of (i))) < half) under = int(i);

            bool changed = false;

            if (hovered && (ImGui::IsMouseClicked (ImGuiMouseButton_Left) || ImGui::IsMouseClicked (ImGuiMouseButton_Right)))
            {
                if (under >= 0)
                {
                    state = { under, of_opacity, ImGui::IsMouseClicked (ImGuiMouseButton_Left) };
                    if (ImGui::IsMouseClicked (ImGuiMouseButton_Right)) ImGui::OpenPopup ("stop");
                }
                else if (ImGui::IsMouseClicked (ImGuiMouseButton_Left) && count < Gradient::most_stops)
                {
                    // A new stop with what was there, so nothing changes until it does.

                    const float     place = std::clamp ((io.MousePos.x - from) / length, 0.f, 1.f);
                    const glm::vec4 there = value.evaluate (place);

                    int added = 0;
                    for (std::size_t i = 0; i < count; ++i) if (place_of (i) <= place) added = int(i) + 1;

                    if (of_opacity) opacities.insert (opacities.begin () + added, { place, there.w });
                    else            colors   .insert (colors   .begin () + added, { place, to_picker (glm::vec3(there)) });

                    value.set (colors, opacities);
                    state   = { added, of_opacity, true };
                    changed = true;
                    mark_touched ();
                }
            }

            if (!active) { if (state.opacity == of_opacity) state.held = false; }
            else if (state.held && state.opacity == of_opacity && ImGui::IsMouseDragging (ImGuiMouseButton_Left, 2.f))
            {
                const std::size_t i = std::size_t(state.chosen);

                const float first = i > 0                                                  ? place_of (i - 1) : 0.f;
                const float last  = i + 1 < (of_opacity ? opacities.size () : colors.size ()) ? place_of (i + 1) : 1.f;

                float place = (io.MousePos.x - from) / length;
                if (io.KeyCtrl) place = std::round (place * 20.f) / 20.f;
                place = std::clamp (place, first, std::max (first, last));

                if (place != place_of (i))
                {
                    if (of_opacity) opacities[i].place = place;
                    else            colors   [i].place = place;

                    value.set (colors, opacities);
                    changed = true;
                }
            }

            bool remove = false;

            if (ImGui::BeginPopup ("stop"))
            {
                if (menu_item (Icon::trash, Tint::red, "Delete", "Del", false, count > 1)) remove = true;
                ImGui::EndPopup ();
            }

            if (state.opacity == of_opacity && ImGui::IsWindowFocused () && !io.WantTextInput && ImGui::IsKeyPressed (ImGuiKey_Delete, false)) remove = true;

            colors    = value.get_colors ();
            opacities = value.get_opacities ();

            const std::size_t now = of_opacity ? opacities.size () : colors.size ();

            if (remove && now > 1 && state.opacity == of_opacity && state.chosen < int(now))
            {
                if (of_opacity) opacities.erase (opacities.begin () + state.chosen);
                else            colors   .erase (colors   .begin () + state.chosen);

                value.set (colors, opacities);
                colors       = value.get_colors ();
                opacities    = value.get_opacities ();
                state.chosen = std::max (state.chosen - 1, 0);
                state.held   = false;
                changed      = true;
                mark_touched ();
            }

            // Drawing: a rounded square that points at the strip, filled with the value of the stop.

            ImDrawList & list = *ImGui::GetWindowDrawList ();

            for (std::size_t i = 0; i < (of_opacity ? opacities.size () : colors.size ()); ++i)
            {
                const float x      = from + length * place_of (i);
                const bool  picked = state.opacity == of_opacity && int(i) == state.chosen;

                const float tip  = of_opacity ? corner.y + height : corner.y;
                const float way  = of_opacity ? -1.f : 1.f;
                const float base = tip + way * em () * 0.5f, end = tip + way * em () * 1.4f;

                const float     grey = of_opacity ? opacities[i].opacity : 0.f;
                const ImU32     fill = of_opacity ? color (glm::vec3(grey)) : color (colors[i].color);
                const ImU32     ring = color (picked ? theme ().accent : theme ().text, picked ? 1.f : 0.75f);

                const ImVec2 points[] = { { x, tip }, { x + half * 0.85f, base }, { x + half * 0.85f, end }, { x - half * 0.85f, end }, { x - half * 0.85f, base } };

                list.AddConvexPolyFilled (points, 5, fill);
                list.AddPolyline         (points, 5, ring, px (picked ? 2.6f : 1.3f), ImDrawFlags_Closed);
            }

            if (hovered && under < 0) ImGui::SetItemTooltip ("Click adds a stop of %s", of_opacity ? "opacity" : "colour");

            ImGui::PopID ();

            return changed;
        }

        bool draw_gradient_popup (const char * label, Gradient & value, const Shared_Value & shared)
        {
            Gradient_State & state = gradient_state;

            if (ImGui::IsWindowAppearing ()) state = {};

            draw_title (Icon::palette, Tint::pink, label);

            const float width = em () * 24.f, half = em () * 0.5f;

            bool changed = draw_stops (value, true, width);

            const ImVec2 corner = ImGui::GetCursorScreenPos ();

            draw_strip (*ImGui::GetWindowDrawList (), value, { corner.x + half, corner.y }, { corner.x + width - half, corner.y + em () * 2.6f });
            ImGui::Dummy ({ width, em () * 2.6f });

            changed |= draw_stops (value, false, width);

            // Presets.

            const float gap  = ImGui::GetStyle ().ItemSpacing.x;
            const ImVec2 swatch ((width - gap * 4.f) / 5.f, em () * 1.5f);

            for (int i = 0; i < int(Gradient_Preset::count); ++i)
            {
                if (i) ImGui::SameLine ();

                const Gradient preset = make_gradient (Gradient_Preset(i));
                const ImVec2   at     = ImGui::GetCursorScreenPos ();

                if (ImGui::InvisibleButton (gradient_preset_names[i], swatch))
                {
                    value   = preset;
                    changed = true;
                    state   = {};
                    mark_touched ();
                }

                ImDrawList & list = *ImGui::GetWindowDrawList ();

                draw_strip   (list, preset, at, { at.x + swatch.x, at.y + swatch.y });
                list.AddRect (at, { at.x + swatch.x, at.y + swatch.y }, color (theme ().text, ImGui::IsItemHovered () ? 1.f : 0.25f), 0.f, px (ImGui::IsItemHovered () ? 2.f : 1.f));

                ImGui::SetItemTooltip ("%s", gradient_preset_names[i]);
            }

            ImGui::Spacing ();

            // The chosen stop.

            std::vector< Gradient::Color_Stop   > colors    = value.get_colors ();
            std::vector< Gradient::Opacity_Stop > opacities = value.get_opacities ();

            const int count = int(state.opacity ? opacities.size () : colors.size ());

            state.chosen = std::clamp (state.chosen, 0, count - 1);

            const std::size_t i = std::size_t(state.chosen);

            ImGui::TextDisabled ("%s stop %d of %d", state.opacity ? "Opacity" : "Colour", state.chosen + 1, count);

            const auto place_field = [&] (float & place, float first, float last)
            {
                ImGui::SetNextItemWidth (em () * 14.f);
                return ImGui::SliderFloat ("Place", &place, first, std::max (first, last), "%.3f", ImGuiSliderFlags_AlwaysClamp);
            };

            bool edited = false;

            if (state.opacity)
            {
                ImGui::SetNextItemWidth (em () * 14.f);
                edited |= ImGui::SliderFloat ("Opacity", &opacities[i].opacity, 0.f, 1.f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                edited |= place_field (opacities[i].place, i > 0 ? opacities[i - 1].place : 0.f, i + 1 < opacities.size () ? opacities[i + 1].place : 1.f);
            }
            else
            {
                // Only the code under the wheel: with every number the popup does not fit in a small window.
                ImGui::SetNextItemWidth (em () * 11.f);
                edited |= ImGui::ColorPicker3 ("##colour", glm::value_ptr (colors[i].color), ImGuiColorEditFlags_PickerHueWheel | ImGuiColorEditFlags_NoSidePreview | ImGuiColorEditFlags_DisplayHex);
                edited |= place_field (colors[i].place, i > 0 ? colors[i - 1].place : 0.f, i + 1 < colors.size () ? colors[i + 1].place : 1.f);
            }

            if (edited)
            {
                value.set (colors, opacities);
                changed = true;
            }

            draw_note (shared, "gradients", changed);

            return changed;
        }

    }

    bool edit_curve (const char * label, Curve & value, const Shared_Value & shared)
    {
        ImGui::PushID (label);

        const auto [from, to] = draw_field_button (label);

        ImDrawList & list  = *ImGui::GetWindowDrawList ();
        const float  round = ImGui::GetStyle ().FrameRounding;

        list.AddRectFilled (from, to, color (theme ().raised), round);

        auto [low, high] = value.get_range ();

        low  = std::min (low, 0.f);
        high = std::max (high, low + 1e-3f);

        list.PushClipRect (from, to, true);
        draw_line         (list, value, { from.x + px (4.f), from.y + px (4.f) }, { to.x - px (4.f), to.y - px (4.f) }, low, high, px (2.f));
        list.PopClipRect  ();

        if (ImGui::IsItemHovered ()) list.AddRect (from, to, color (theme ().accent), round, px (1.5f));

        bool changed = false;

        if (ImGui::BeginPopup ("value"))
        {
            popup_frame = ImGui::GetFrameCount ();
            changed     = draw_curve_popup (label, value, shared);
            ImGui::EndPopup ();
        }

        ImGui::PopID ();

        return changed;
    }

    bool edit_gradient (const char * label, Gradient & value, const Shared_Value & shared)
    {
        ImGui::PushID (label);

        const auto [from, to] = draw_field_button (label);

        ImDrawList & list  = *ImGui::GetWindowDrawList ();
        const float  round = ImGui::GetStyle ().FrameRounding;

        draw_strip (list, value, from, to);

        list.AddRect (from, to, ImGui::IsItemHovered () ? color (theme ().accent) : color (theme ().text, 0.2f), round * 0.4f, px (ImGui::IsItemHovered () ? 2.f : 1.f));

        bool changed = false;

        if (ImGui::BeginPopup ("value"))
        {
            popup_frame = ImGui::GetFrameCount ();
            changed     = draw_gradient_popup (label, value, shared);
            ImGui::EndPopup ();
        }

        ImGui::PopID ();

        return changed;
    }

    bool is_value_popup_open () { return ImGui::GetFrameCount () - popup_frame <= 1; }

}
