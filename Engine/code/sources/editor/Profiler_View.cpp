// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Profiler_View.hpp"

#include "core/Log.hpp"

#include <imgui.h>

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

            return ImColor::HSV (float(hash % 360u) / 360.f, 0.45f + float(hash / 360u % 20u) * 0.01f, 0.62f);
        }

        bool has_card_times (const Profiler::Frame & frame) { return !frame.lanes.empty () && frame.lanes.back ().name == "GPU"; }

    }

    void Profiler_View::draw ()
    {
        Profiler & profiler = Profiler::get ();

        if (!started) { started = true; profiler.set_recording (true); }

        const bool recording = profiler.is_recording ();

        if (ImGui::Button (recording ? "Pause###record" : "Record###record"))
        {
            profiler.set_recording (!recording);
            follow = true;
        }

        ImGui::SameLine ();
        ImGui::AlignTextToFramePadding ();
        ImGui::TextUnformatted ("at frames over");
        ImGui::SameLine ();
        ImGui::SetNextItemWidth (70.f);

        float limit = profiler.get_spike_limit ();
        if (ImGui::DragFloat ("##limit", &limit, 0.5f, 0.f, 1000.f, limit > 0.f ? "%.1f ms" : "never")) profiler.set_spike_limit (limit);
        if (ImGui::IsItemHovered ()) ImGui::SetTooltip ("Stops at the first frame that takes longer, to look at it.\n0: never. Drag, or double click to write.");

        ImGui::SameLine ();

        if (ImGui::Button ("Save trace"))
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
        const ImVec2 size (std::max (ImGui::GetContentRegionAvail ().x, 50.f), 44.f);

        ImGui::InvisibleButton ("history", size);

        ImDrawList & list = *ImGui::GetWindowDrawList ();
        list.AddRectFilled (corner, { corner.x + size.x, corner.y + size.y }, IM_COL32(20, 22, 26, 255));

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

            const ImU32 color = &frames[i] == shown      ? IM_COL32(255, 255, 255, 255)
                              : milliseconds > 1000.f/30 ? IM_COL32(230,  90,  80, 255)
                              : milliseconds > 1000.f/60 ? IM_COL32(230, 180,  80, 255)
                              :                            IM_COL32( 90, 170, 110, 255);

            list.AddRectFilled ({ x, corner.y + size.y - height }, { x + std::max (width - 0.5f, 1.f), corner.y + size.y }, color);
        }

        const float line = corner.y + size.y * (1.f - 1000.f / 60.f / top);
        list.AddLine ({ corner.x, line }, { corner.x + size.x, line }, IM_COL32(255, 255, 255, 60));
        list.AddText ({ corner.x + size.x - 52.f, line - 15.f }, IM_COL32(255, 255, 255, 110), "16.7 ms");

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
        constexpr float row = 18.f, labels = 78.f;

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

            list.AddRectFilled ({ origin.x, y }, { left + width, y + height }, IM_COL32(255, 255, 255, &lane == &frame.lanes.front () || lane.name == "GPU" ? 16 : 7));
            list.AddText       ({ origin.x + 4.f, y + 2.f }, IM_COL32(200, 200, 200, 255), lane.name.c_str ());

            list.PushClipRect ({ left, y }, { left + width, y + height }, true);

            for (const Profiler::Span & span : lane.spans)
            {
                const ImVec2 from (std::max (x_of (span.begin), left), y + float(span.depth) * row);
                const ImVec2 to   (std::max (std::min (x_of (span.end), left + width), from.x + 1.f), from.y + row - 1.f);

                if (to.x < left || from.x > left + width) continue;

                list.AddRectFilled (from, to, color_of (span.name.data ()));

                if (to.x - from.x > 24.f)
                {
                    list.PushClipRect (from, to, true);
                    list.AddText ({ from.x + 3.f, from.y + 1.f }, IM_COL32(255, 255, 255, 235), span.name.data ());
                    list.PopClipRect ();
                }

                if (ImGui::IsWindowHovered () && ImGui::IsMouseHoveringRect (from, to)) { hovered_lane = &lane; hovered_span = &span; }
            }

            list.PopClipRect ();

            y += height + 2.f;
        }

        // Where the frame of the processor ends.
        const float frame_end = x_of (frame.end);
        if (frame_end > left && frame_end < left + width) list.AddLine ({ frame_end, origin.y }, { frame_end, y }, IM_COL32(255, 255, 255, 90));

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
