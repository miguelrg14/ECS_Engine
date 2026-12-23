// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Project_View.hpp"

#include "Widgets.hpp"
#include "core/Input.hpp"
#include "core/Log.hpp"
#include "editor/Actions.hpp"
#include "core/Project.hpp"
#include "editor/Asset_List.hpp"
#include "resources/Resource_Manager.hpp"
#include "systems/Debug_UI_System.hpp"

#include <algorithm>
#include <filesystem>

namespace engine
{

    Project_View::Project_View (Editor_Services & given_services, Workspace & given_workspace)
    :
        services (given_services),
        workspace(given_workspace),
        saved    (given_services.project.to_text ())
    {
    }

    void Project_View::draw (bool & open)
    {
        if (ui::begin_panel ("Project", Icon::project, Tint::orange, &open))
        {
            draw_game     ();
            draw_window   ();
            draw_layers   ();
            draw_controls ();

            ImGui::Spacing ();
            if (ui::big_button ("Build game...", Icon::play, Tint::green, { -1.f, 0.f })) workspace.build_game ();
            ui::hint ("Writes a folder with the game, ready to be played without the editor.");

            draw_listener ();
        }

        ui::end_panel ();

        save_changes ();
    }

    void Project_View::draw_game ()
    {
        Project & project = services.project;

        if (ui::begin_card ("Game", Icon::project, Tint::orange))
        {
            ui::edit     ("Name", project.name);
            ui::property ("First scene");

            if (ImGui::BeginCombo ("##first scene", project.first_scene.empty () ? "None" : project.first_scene.c_str ()))
            {
                for (const Asset & asset : list_assets (services.resources.get_root ()))
                {
                    if (asset.type == Asset_Type::scene && ImGui::Selectable (asset.path.c_str (), asset.path == project.first_scene)) project.first_scene = asset.path;
                }

                ImGui::EndCombo ();
            }

            if (project.first_scene.empty ()) ui::hint ("The game needs a scene to start with.");
        }
        ui::end_card ();
    }

    void Project_View::draw_window ()
    {
        Project & project = services.project;

        if (ui::begin_card ("Window of the game", Icon::expand, Tint::blue))
        {
            int width = int(project.width), height = int(project.height);

            ImGui::BeginDisabled (project.maximized);
            if (ui::drag ("Width",  width))  project.width  = unsigned(std::clamp (width,  320, 16384));
            if (ui::drag ("Height", height)) project.height = unsigned(std::clamp (height, 240, 16384));
            ImGui::EndDisabled ();

            ui::toggle ("Maximized", project.maximized);
            ui::toggle ("Vsync",     project.vsync);
        }
        ui::end_card ();
    }

    void Project_View::draw_controls ()
    {
        std::vector< Input_Action > & actions = services.project.input.get_actions ();

        if (ui::begin_card ("Controls", Icon::target, Tint::violet))
        {
            std::size_t to_remove = actions.size ();

            for (std::size_t i = 0; i < actions.size (); ++i)
            {
                Input_Action & action = actions[i];

                ImGui::PushID (int(i));

                // The name is finished before it is used: two actions cannot have the same one.

                std::string name = action.name;

                ui::edit_text ("##name", name, "Name", ImGui::GetContentRegionAvail ().x - ui::em () * 2.2f);

                const bool is_free = !name.empty () && std::ranges::none_of (actions, [&] (const Input_Action & other) { return &other != &action && other.name == name; });
                if (is_free) action.name = name;

                ImGui::SameLine ();
                if (ui::icon_button ("remove", Icon::trash, Tint::red, "Remove the action")) to_remove = i;

                if (action.is_direction)
                {
                    draw_bindings (action, "Up",     &Input_Action::up);
                    draw_bindings (action, "Down",   &Input_Action::down);
                    draw_bindings (action, "Left",   &Input_Action::left);
                    draw_bindings (action, "Right",  &Input_Action::right);
                    draw_bindings (action, "Sticks", &Input_Action::sticks);
                }
                else draw_bindings (action, "Pressed with", &Input_Action::press);

                ImGui::Separator ();
                ImGui::PopID     ();
            }

            if (to_remove < actions.size ()) actions.erase (actions.begin () + std::ptrdiff_t(to_remove));

            const auto add = [&] (const char * base, bool is_direction)
            {
                std::string name = base;
                for (int i = 2; services.project.input.find (name); ++i) name = base + std::string(" ") + std::to_string (i);
                services.project.input.add (name, is_direction);
            };

            const float width = (ImGui::GetContentRegionAvail ().x - ImGui::GetStyle ().ItemSpacing.x) * 0.5f;

            if (ui::big_button ("Button", Icon::plus, Tint::violet, { width, 0.f })) add ("action", false);
            ImGui::SameLine ();
            if (ui::big_button ("Direction", Icon::plus, Tint::teal, { width, 0.f })) add ("direction", true);
        }
        ui::end_card ();
    }

    void Project_View::draw_layers ()
    {
        Collision_Layers & layers = services.project.layers;

        if (ui::begin_card ("Layers", Icon::collider, Tint::green))
        {
            ui::hint ("A collider is in one of them. The squares say which ones touch.");

            std::vector< int > used;
            int                unused = -1;

            for (int i = 0; i < Collision_Layers::count; ++i)
            {
                if (!layers.names[std::size_t(i)].empty ()) used.push_back (i);
                else if (unused < 0)                        unused = i;
            }

            const float side = ui::em () * 1.35f, gap = ui::em () * 0.2f;

            int to_remove = -1;

            for (std::size_t row = 0; row < used.size (); ++row)
            {
                const int     layer = used[row];
                std::string & name  = layers.names[std::size_t(layer)];

                ImGui::PushID (layer);

                // Its colour is the one of its row and of its column.
                const Tint tint = Tint(std::size_t(layer) % tint_count);

                std::string text = name;
                ui::edit_text ("##name", text, "Name", std::max (ImGui::GetContentRegionAvail ().x - ui::em () * 2.4f - float(used.size ()) * (side + gap), ui::em () * 5.f));
                if (!text.empty () && layers.find (text) < 0) name = text;

                // Half of the table: the other half would say the same.

                for (std::size_t column = 0; column <= row; ++column)
                {
                    const int  other   = used[column];
                    const bool touches = layers.collide (layer, other);

                    ImGui::SameLine (0.f, gap * (column == 0 ? 2.f : 1.f));
                    ImGui::PushID   (other);

                    const ImVec2 corner = ImGui::GetCursorScreenPos ();
                    if (ImGui::InvisibleButton ("touches", { side, side })) layers.set_collide (layer, other, !touches);

                    const bool    is_hovered = ImGui::IsItemHovered ();
                    ImDrawList  & list       = *ImGui::GetWindowDrawList ();
                    const ImVec2  end        { corner.x + side, corner.y + side };

                    list.AddRectFilled (corner, end, touches ? ui::color (Tint(std::size_t(other) % tint_count), is_hovered ? 1.f : 0.8f) : ui::color (ui::theme ().deep), ui::em () * 0.3f);
                    list.AddRect       (corner, end, ui::color (tint, is_hovered ? 1.f : 0.35f), ui::em () * 0.3f);

                    if (is_hovered) ImGui::SetTooltip ("%s and %s %s", name.c_str (), layer == other ? "itself" : layers.names[std::size_t(other)].c_str (), touches ? "touch" : "do not touch");

                    ImGui::PopID ();
                }

                if (layer != 0)
                {
                    ImGui::SameLine ();
                    if (ui::icon_button ("remove", Icon::close, Tint::red, "Remove the layer")) to_remove = layer;
                }

                ImGui::PopID ();
            }

            if (to_remove > 0)
            {
                layers.names[std::size_t(to_remove)].clear ();
                for (int i = 0; i < Collision_Layers::count; ++i) layers.set_collide (to_remove, i, true);
            }

            if (unused >= 0 && ui::big_button ("Layer", Icon::plus, Tint::green, { -1.f, 0.f }))
            {
                std::string name = "Layer " + std::to_string (unused);
                while (layers.find (name) >= 0) name += "'";
                layers.names[std::size_t(unused)] = name;
            }
        }
        ui::end_card ();
    }

    void Project_View::draw_bindings (Input_Action & action, const char * label, Bindings Input_Action::* list)
    {
        ImGui::PushID (label);
        ui::property  (label);

        const float right = ImGui::GetCursorScreenPos ().x + ImGui::GetContentRegionAvail ().x;
        const float left  = ImGui::GetCursorScreenPos ().x;

        Bindings  & bindings  = action.*list;
        std::size_t to_remove = bindings.size ();

        // Next to the last one, or in another line if it does not fit.
        const auto place = [&] (float width, bool first)
        {
            if (first) return;
            ImGui::SameLine (0.f, ui::px (4.f));
            if (ImGui::GetCursorScreenPos ().x + width > right) { ImGui::NewLine (); ImGui::SetCursorScreenPos ({ left, ImGui::GetCursorScreenPos ().y }); }
        };

        for (std::size_t i = 0; i < bindings.size (); ++i)
        {
            const std::string text      = bindings[i].to_label ();
            const auto        conflicts = services.project.input.find_conflicts (bindings[i], action.name);
            const Tint        tint      = conflicts.empty () ? Tint::violet : Tint::orange;

            ImGui::PushID (int(i));
            place         (ImGui::CalcTextSize (text.c_str ()).x + ImGui::GetStyle ().FramePadding.x * 2.f, i == 0);

            ImGui::PushStyleColor (ImGuiCol_Button,        ui::color (tint, 0.28f));
            ImGui::PushStyleColor (ImGuiCol_ButtonHovered, ui::color (Tint::red, 0.45f));
            if (ImGui::Button (text.c_str ())) to_remove = i;
            ImGui::PopStyleColor (2);

            if (ImGui::IsItemHovered ())
            {
                if (conflicts.empty ()) ImGui::SetTooltip ("Click to remove it");
                else                    ImGui::SetTooltip ("Also in %s. Click to remove it", conflicts.front ().c_str ());
            }

            ImGui::PopID ();
        }

        place (ui::em () * 2.f, bindings.empty ());

        if (ui::icon_button ("add", Icon::plus, Tint::green, "Add a key or a button"))
        {
            listening      = action.name;
            listening_list = list;
        }

        if (to_remove < bindings.size ()) bindings.erase (bindings.begin () + std::ptrdiff_t(to_remove));

        ImGui::PopID ();
    }

    void Project_View::draw_listener ()
    {
        constexpr const char * title = "Press a key, a button or a stick";

        if (!listening.empty () && !ImGui::IsPopupOpen (title))
        {
            ImGui::OpenPopup        (title);
            ImGui::SetNextWindowPos (ImGui::GetMainViewport ()->GetCenter (), ImGuiCond_Always, { 0.5f, 0.5f });
        }

        if (!ImGui::BeginPopupModal (title, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoNav)) return;

        services.actions.pause ();                                  // the key is for the game, not for the editor

        const bool is_stick = listening_list == &Input_Action::sticks;

        ui::icon_text (Icon::target, Tint::violet, is_stick ? "Move a stick of the gamepad" : "Keyboard, mouse or gamepad");
        ImGui::TextDisabled ("For %s", listening.c_str ());
        ImGui::Dummy        ({ 0.f, ui::em () * 0.4f });

        bool       done      = ImGui::Button ("Cancel", { ui::em () * 8.f, ui::em () * 2.f });
        const bool on_button = ImGui::IsItemHovered ();

        // The keyboard and the mouse belong to the editor now; the gamepad always reaches the game.

        std::optional< Binding > pressed = services.debug_ui.get_last_pressed ();

        if (pressed && pressed->device == Binding::Device::mouse && on_button) pressed.reset ();
        if (!pressed) pressed = services.input.find_pressed ();

        if (pressed && !done)
        {
            const bool is_escape = pressed->device == Binding::Device::key && pressed->code == SDL_SCANCODE_ESCAPE;

            if (is_escape) done = true;
            else if ((pressed->device == Binding::Device::stick) == is_stick)
            {
                auto & actions = services.project.input.get_actions ();

                if (const auto action = std::ranges::find (actions, listening, &Input_Action::name); action != actions.end ())
                {
                    Bindings & bindings = (*action).*listening_list;
                    if (std::ranges::find (bindings, *pressed) == bindings.end ()) bindings.push_back (*pressed);
                }

                done = true;
            }
        }

        if (done) { listening.clear (); ImGui::CloseCurrentPopup (); }

        ImGui::EndPopup ();
    }

    void Project_View::save_changes ()
    {
        // When the value is finished, and not in every step of a drag.
        if (ImGui::IsAnyItemActive ()) return;

        const std::string text = services.project.to_text ();

        if (text == saved || text == failed) return;

        try                                     { services.project.save (std::filesystem::current_path ()); saved = text; failed.clear (); }
        catch (const std::exception & exception) { log_error ("%s", exception.what ()); failed = text; }
    }

}
