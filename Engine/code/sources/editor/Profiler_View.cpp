// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Profiler_View.hpp"

#include "Widgets.hpp"
#include "core/Log.hpp"

#include <glm/common.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string_view>
#include <vector>

namespace engine
{

    namespace
    {

        const char * const trace_path = "profile.json";

        /// The same name always has the same colour.
        ImU32 color_of (std::string_view name)
        {
            std::uint32_t hash = 2166136261u;
            for (const char c : name) hash = (hash ^ std::uint8_t(c)) * 16777619u;

            // Between two colours of the theme, a little darker so that the text is read.
            const glm::vec3 & from = ui::theme ().tints[hash % tint_count];
            const glm::vec3 & to   = ui::theme ().tints[(hash % tint_count + 1) % tint_count];

            return ui::color (glm::mix (from, to, float(hash / 97u % 10u) * 0.05f) * 0.92f);
        }

        bool has_card_times (const Profiler::Frame & frame) { return !frame.lanes.empty () && frame.lanes.back ().name == "GPU"; }

    }

    void Profiler_View::draw ()
    {
        Profiler & profiler = Profiler::get ();

        if (!started) { started = true; profiler.set_recording (true); }

        const bool recording = profiler.is_recording ();

        if (ui::big_button (recording ? "Pause###record" : "Record###record", recording ? Icon::pause : Icon::record, recording ? Tint::yellow : Tint::red, { ui::em () * 6.5f, 0.f }))
        {
            profiler.set_recording (!recording);
            follow = true;
        }

        ImGui::SameLine ();
        ImGui::AlignTextToFramePadding ();
        ImGui::TextUnformatted ("Stop by itself at a slow frame");
        ImGui::SameLine ();

        // A switch and the limit next to it: a number that says "never" does not look like something to change.

        float limit = profiler.get_spike_limit ();
        bool  stops = limit > 0.f;

        if (ImGui::Checkbox ("##stops", &stops)) profiler.set_spike_limit (stops ? 20.f : 0.f);

        if (stops)
        {
            ImGui::SameLine ();
            ImGui::SetNextItemWidth (ui::em () * 8.f);
            if (ImGui::SliderFloat ("##limit", &limit, 1.f, 100.f, "over %.1f ms", ImGuiSliderFlags_Logarithmic)) profiler.set_spike_limit (std::max (limit, 0.1f));
            if (ImGui::IsItemHovered ()) ImGui::SetTooltip ("The recording stops at the first frame that takes longer, to look at it.\nCtrl + click to write a number.");
        }

        ImGui::SameLine ();

        if (ui::icon_button ("trace", Icon::save, Tint::blue, "Save the frames in profile.json, for ui.perfetto.dev"))
        {
            std::ofstream file (trace_path, std::ios::binary);
            file << profiler.to_trace ();

            if (file) log_info  ("Profiler: %zu frames in %s. Open it in https://ui.perfetto.dev", profiler.get_frames ().size (), trace_path);
            else      log_error ("Profiler: cannot write %s", trace_path);
        }

        const Profiler::Frame * const frame = choose_frame ();

        if (frame)
        {
            float card = 0.f;
            if (has_card_times (*frame)) for (const Profiler::Span & span : frame->lanes.back ().spans) if (span.depth == 0) card += span.get_milliseconds ();

            ImGui::SameLine ();
            ImGui::Text ("Frame %.2f ms   GPU %.2f ms", double(frame->get_milliseconds ()), double(card));
        }

        draw_history (frame);

        if (frame) draw_timeline (*frame);
        else       ImGui::TextDisabled ("Nothing recorded yet.");
    }

    const Profiler::Frame * Profiler_View::choose_frame ()
    {
        const auto & frames = Profiler::get ().get_frames ();

        if (frames.empty ()) return nullptr;

        const auto current = std::ranges::find (frames, selected, &Profiler::Frame::number);

        if (!follow) return current != frames.end () ? &*current : &frames.back ();

        // Changing all the time it could not be read: four times per second. When it stops, the very last one.

        const bool recording = Profiler::get ().is_recording ();

        if (recording && current != frames.end () && ImGui::GetTime () < next_frame) return &*current;

        next_frame = ImGui::GetTime () + 0.25;

        // The times of the card take some frames to arrive.
        auto chosen = frames.rbegin ();
        while (recording && std::next (chosen) != frames.rend () && !has_card_times (*chosen)) ++chosen;

        selected = chosen->number;

        return &*chosen;
    }

    void Profiler_View::draw_history (const Profiler::Frame * shown)
    {
        const auto & frames = Profiler::get ().get_frames ();

        const ImVec2 corner = ImGui::GetCursorScreenPos ();
        const ImVec2 size (std::max (ImGui::GetContentRegionAvail ().x, 50.f), ui::em () * 3.2f);

        ImGui::InvisibleButton ("history", size);

        ImDrawList & list = *ImGui::GetWindowDrawList ();
        list.AddRectFilled (corner, { corner.x + size.x, corner.y + size.y }, ui::color (ui::theme ().deep), ui::em () * 0.4f);

        // Up to twice 60 frames per second, unless there is a longer one.
        float top = 1000.f / 30.f;
        for (const Profiler::Frame & frame : frames) top = std::max (top, frame.get_milliseconds ());
        top = std::min (top, 200.f);

        const float width = size.x / float(Profiler::max_frames);

        for (std::size_t i = 0; i < frames.size (); ++i)
        {
            const float milliseconds = frames[i].get_milliseconds ();
            const float height       = std::max (std::min (milliseconds / top, 1.f) * size.y, 1.f);
            const float x            = corner.x + float(i) * width;

            const ImU32 color = &frames[i] == shown      ? ui::color (ui::theme ().text)
                              : milliseconds > 1000.f/30 ? ui::color (Tint::red)
                              : milliseconds > 1000.f/60 ? ui::color (Tint::yellow)
                              :                            ui::color (Tint::green);

            list.AddRectFilled ({ x, corner.y + size.y - height }, { x + std::max (width - 0.5f, 1.f), corner.y + size.y }, color);
        }

        const float line = corner.y + size.y * (1.f - 1000.f / 60.f / top);
        list.AddLine ({ corner.x, line }, { corner.x + size.x, line }, ui::color (ui::theme ().text, 0.3f));
        list.AddText ({ corner.x + size.x - ui::em () * 3.4f, line - ImGui::GetTextLineHeight () }, ui::color (ui::theme ().text, 0.55f), "16.7 ms");

        if (frames.empty () || !(ImGui::IsItemHovered () || ImGui::IsItemActive ())) return;

        const float place = (ImGui::GetIO ().MousePos.x - corner.x) / width;
        const auto  index = std::size_t(std::clamp (place, 0.f, float(frames.size () - 1)));

        ImGui::SetTooltip ("%.2f ms", double(frames[index].get_milliseconds ()));

        if (ImGui::IsItemActive ())
        {
            // Looking at one frame while the others go by makes no sense.
            Profiler::get ().set_recording (false);

            follow   = false;
            selected = frames[index].number;
        }
    }

    void Profiler_View::draw_timeline (const Profiler::Frame & frame)
    {
        const float row = std::floor (ui::em () * 1.25f), labels = ui::em () * 5.5f;

        if (!ImGui::BeginChild ("timeline", { 0.f, 0.f }, ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollWithMouse)) { ImGui::EndChild (); return; }

        // The card can end after the frame of the processor.
        std::int64_t end = frame.end;
        for (const Profiler::Lane & lane : frame.lanes) for (const Profiler::Span & span : lane.spans) end = std::max (end, span.end);

        const float  length = float(end - frame.begin);
        const ImVec2 origin = ImGui::GetCursorScreenPos ();
        const float  width  = std::max (ImGui::GetContentRegionAvail ().x - labels, 50.f);
        const float  left   = origin.x + labels;

        // Wheel: zoom around the mouse. Dragging: moves along the frame.

        const ImGuiIO & io = ImGui::GetIO ();

        if (ImGui::IsWindowHovered ())
        {
            const float under_mouse = (io.MousePos.x - left) / width;

            if (io.MouseWheel != 0.f && io.KeyShift) ImGui::SetScrollY (ImGui::GetScrollY () - io.MouseWheel * row * 3.f);
            else if (io.MouseWheel != 0.f)
            {
                const float fixed = scroll + under_mouse / zoom;
                zoom   = std::clamp (zoom * std::pow (1.25f, io.MouseWheel), 1.f, 200.f);
                scroll = fixed - under_mouse / zoom;
            }

            if (ImGui::IsMouseDragging (ImGuiMouseButton_Left, 2.f))
            {
                scroll -= io.MouseDelta.x / width / zoom;
                ImGui::SetScrollY (ImGui::GetScrollY () - io.MouseDelta.y);
            }

            if (ImGui::IsMouseDoubleClicked (ImGuiMouseButton_Left)) zoom = 1.f;
        }

        scroll = std::clamp (scroll, 0.f, 1.f - 1.f / zoom);

        const auto x_of = [&] (std::int64_t time) { return left + (float(time - frame.begin) / length - scroll) * zoom * width; };

        ImDrawList & list = *ImGui::GetWindowDrawList ();

        const Profiler::Lane * hovered_lane = nullptr;
        const Profiler::Span * hovered_span = nullptr;

        float y = origin.y;

        // The card after the main thread, to see both without scrolling.

        std::vector< const Profiler::Lane * > lanes;
        for (const Profiler::Lane & lane : frame.lanes) lanes.push_back (&lane);
        if (has_card_times (frame)) std::rotate (lanes.begin () + 1, lanes.end () - 1, lanes.end ());

        for (const Profiler::Lane * const each : lanes)
        {
            const Profiler::Lane & lane = *each;

            int rows = 1;
            for (const Profiler::Span & span : lane.spans) rows = std::max (rows, span.depth + 1);

            const float height = float(rows) * row;

            list.AddRectFilled ({ origin.x, y }, { left + width, y + height }, ui::color (ui::theme ().text, &lane == &frame.lanes.front () || lane.name == "GPU" ? 0.07f : 0.03f));
            list.AddText       ({ origin.x + ui::px (4.f), y + ui::px (2.f) }, ui::color (ui::theme ().text, 0.85f), lane.name.c_str ());

            list.PushClipRect ({ left, y }, { left + width, y + height }, true);

            for (const Profiler::Span & span : lane.spans)
            {
                const ImVec2 from (std::max (x_of (span.begin), left), y + float(span.depth) * row);
                const ImVec2 to   (std::max (std::min (x_of (span.end), left + width), from.x + ui::px (1.f)), from.y + row - ui::px (1.f));

                if (to.x < left || from.x > left + width) continue;

                list.AddRectFilled (from, to, color_of (span.name.data ()), ui::px (3.f));

                if (to.x - from.x > ui::px (24.f))
                {
                    list.PushClipRect (from, to, true);
                    list.AddText ({ from.x + ui::px (3.f), from.y + ui::px (1.f) }, IM_COL32(18, 12, 32, 255), span.name.data ());
                    list.PopClipRect ();
                }

                if (ImGui::IsWindowHovered () && ImGui::IsMouseHoveringRect (from, to)) { hovered_lane = &lane; hovered_span = &span; }
            }

            list.PopClipRect ();

            y += height + 2.f;
        }

        // Where the frame of the processor ends.
        const float frame_end = x_of (frame.end);
        if (frame_end > left && frame_end < left + width) list.AddLine ({ frame_end, origin.y }, { frame_end, y }, ui::color (ui::theme ().text, 0.4f));

        ImGui::Dummy ({ labels + width, y - origin.y });

        if (hovered_span) draw_tooltip (*hovered_lane, *hovered_span);

        ImGui::EndChild ();
    }

    void Profiler_View::draw_tooltip (const Profiler::Lane & lane, const Profiler::Span & span) const
    {
        // Time of that name in that lane, per frame.

        float total = 0.f, longest = 0.f;
        int   count = 0;

        for (const Profiler::Frame & frame : Profiler::get ().get_frames ())
        {
            float in_frame = 0.f;
            bool  found    = false;

            for (const Profiler::Lane & other : frame.lanes)
            {
                if (other.name != lane.name) continue;

                for (const Profiler::Span & candidate : other.spans)
                {
                    if (candidate.name == span.name) { in_frame += candidate.get_milliseconds (); found = true; }
                }
            }

            if (!found) continue;

            total  += in_frame;
            longest = std::max (longest, in_frame);
            ++count;
        }

        ImGui::SetTooltip ("%s\n%.3f ms\n\nPer frame, in %d frames:\naverage %.3f ms, longest %.3f ms",
                           span.name.data (), double(span.get_milliseconds ()), count, double(total) / std::max (count, 1), double(longest));
    }

}
