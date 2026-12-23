// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "First_Steps_View.hpp"

#include "Widgets.hpp"
#include "editor/Actions.hpp"
#include "editor/Asset_List.hpp"
#include "resources/Resource_Manager.hpp"
#include "scene/Scene.hpp"

#include <cstdio>

namespace engine
{

    namespace
    {

        void title (const char * text)
        {
            ImGui::PushFont        (ui::bold (), ImGui::GetStyle ().FontSizeBase * 1.15f);
            ImGui::TextUnformatted (text);
            ImGui::PopFont         ();

            const ImVec2 corner = ImGui::GetCursorScreenPos ();

            ui::draw_gradient (*ImGui::GetWindowDrawList (), corner, { corner.x + ui::em () * 3.f, corner.y + ui::px (3.f) });
            ImGui::Dummy      ({ 0.f, ui::em () * 0.4f });
        }

    }

    void First_Steps_View::draw ()
    {
        if (!shows) return;

        const float  em      = ui::em ();
        const ImVec2 screen  = ImGui::GetMainViewport ()->Size;
        const ImVec2 size    (std::min (em * 46.f, screen.x * 0.95f), std::min (em * 40.f, screen.y * 0.92f));

        ImGui::SetNextWindowPos      (ImGui::GetMainViewport ()->GetCenter (), ImGuiCond_Appearing, { 0.5f, 0.5f });
        ImGui::SetNextWindowSize     (size, ImGuiCond_Appearing);
        ImGui::SetNextWindowViewport (ImGui::GetMainViewport ()->ID);

        if (ImGui::Begin ("First steps###first steps", &shows, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings))
        {
            // Read once: folders of the network would stop every frame.
            if (ImGui::IsWindowAppearing ())
            {
                recent = workspace.read_recent (true);
                scenes.clear ();

                for (const Asset & asset : list_assets (services.resources.get_root ()))
                {
                    if (asset.type == Asset_Type::scene) scenes.push_back (asset.path);
                }
            }

            ImGui::BeginChild ("projects", { ImGui::GetContentRegionAvail ().x * 0.42f, 0.f });
            draw_projects     ();
            ImGui::EndChild   ();
            ImGui::SameLine   (0.f, em);
            ImGui::BeginChild ("steps");
            draw_steps        ();
            ImGui::EndChild   ();
        }

        ImGui::End ();
    }

    void First_Steps_View::draw_projects ()
    {
        title ("Recent projects");

        for (std::size_t i = 0; i < recent.size (); ++i)
        {
            const Workspace::Recent_Project & project = recent[i];

            ImGui::PushID (int(i));

            if (ui::menu_item (Icon::project, Tint(i % tint_count), project.name.c_str (), nullptr, project.is_here, project.exists && !project.is_here))
            {
                workspace.open_project (project.folder);
            }

            ImGui::SetItemTooltip ("%s", project.exists ? project.where.c_str () : "Not there now");
            ImGui::PopID ();
        }

        if (recent.empty ()) ui::hint ("The projects that you open will be here.");

        ImGui::Spacing ();

        if (ui::big_button ("New project...", Icon::plus, Tint::green, { -1.f, 0.f })) workspace.new_project ();
        if (ui::big_button ("Open a project...", Icon::folder, Tint::yellow, { -1.f, 0.f })) workspace.open_project ();
    }

    void First_Steps_View::draw_steps ()
    {
        title ("Scenes of this project");

        const std::string & current = services.scene.get_path ();

        for (const std::string & scene : scenes)
        {
            const std::string name = Asset{ scene, Asset_Type::scene }.get_name ();

            if (ui::menu_item (Icon::scene, Tint::orange, name.c_str (), nullptr, scene == current)) workspace.open_scene (scene);
        }

        ImGui::Spacing ();
        title ("Try these");

        First_Steps steps (workspace.get_preferences ().first_steps);

        const std::size_t done = steps.count_done (), all = std::size_t(First_Step::count);

        // How far it has got, with the gradient of the theme.

        const ImVec2 corner = ImGui::GetCursorScreenPos ();
        const float  width  = ImGui::GetContentRegionAvail ().x, height = ui::em () * 0.6f, round = height * 0.5f * ui::roundness ();
        ImDrawList & list   = *ImGui::GetWindowDrawList ();

        list.AddRectFilled (corner, { corner.x + width, corner.y + height }, ui::color (ui::theme ().raised), round);

        if (done) ui::draw_gradient (list, corner, { corner.x + width * float(done) / float(all), corner.y + height }, ui::theme ().gradient, 1.f, round);

        ImGui::Dummy ({ width, height });

        char count[32];
        std::snprintf (count, sizeof(count), "%zu of %zu done", done, all);
        ui::hint      (count);

        const float em = ui::em ();

        for (int i = 0; i < int(First_Step::count); ++i)
        {
            const First_Step_Info & info = get_info (First_Step(i));
            const bool              is_done = steps.is_done (First_Step(i));
            const ImVec2            from = ImGui::GetCursorScreenPos ();
            const float             row  = ImGui::GetContentRegionAvail ().x;
            const float             button = info.action[0] && !is_done ? em * 5.f : 0.f;

            ImGui::PushID (i);

            ui::icon_text  (is_done ? Icon::save : info.icon, is_done ? Tint::green : info.tint, info.name);

            if (button > 0.f)
            {
                ImGui::SameLine (row - button);
                if (ui::big_button ("Do it", Icon::play, info.tint, { button, 0.f })) services.actions.run (info.action);
            }

            ImGui::PushTextWrapPos (ImGui::GetCursorPosX () + row - em * 0.5f);
            ui::hint              (info.help);
            ImGui::PopTextWrapPos ();

            const ImVec2 to (from.x + row, ImGui::GetCursorScreenPos ().y);

            ui::draw_pulse (list, from, to, ui::pulse_id (info.id), em * 0.35f);
            ImGui::Spacing ();
            ImGui::PopID   ();
        }
    }

}
