// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Material_View.hpp"

#include "Asset_Drag.hpp"
#include "Inspector_View.hpp"
#include "Look.hpp"
#include "Thumbnails.hpp"
#include "Widgets.hpp"
#include "components.hpp"
#include "core/Log.hpp"
#include "ecs/Registry.hpp"
#include "editor/Editor.hpp"
#include "editor/Ui_Archive.hpp"
#include "resources/Asset_Paths.hpp"
#include "resources/Resource_Manager.hpp"
#include "systems/Debug_UI_System.hpp"

#include <algorithm>
#include <cstdio>
#include <exception>

namespace engine
{

    namespace
    {

        constexpr const char * shape_names[] = { "Sphere", "Cube", "Plane", "Cylinder", "Selected" };

        bool has (const std::vector< std::string > & list, const std::string & name) { return std::ranges::find (list, name) != list.end (); }

        /// The picture of a material, or nothing while it cannot be drawn.
        void draw_picture (Thumbnails & thumbnails, const std::string & name, const ImVec2 & corner, float size)
        {
            try
            {
                if (const std::uint32_t picture = thumbnails.material (name))
                {
                    ImGui::GetWindowDrawList ()->AddImage (ImTextureRef(ImTextureID(picture)), corner, { corner.x + size, corner.y + size }, { 0.f, 1.f }, { 1.f, 0.f });
                }
            }
            catch (const std::exception & ) {}
        }

        /// A list of materials with their pictures. True when one is chosen.
        bool choose_material (const char * id, Thumbnails & thumbnails, const std::vector< std::string > & names, std::string & current, const std::vector< std::string > & without = {})
        {
            const float  height = ImGui::GetFrameHeight ();
            const ImVec2 corner = ImGui::GetCursorScreenPos ();

            draw_picture    (thumbnails, current, corner, height);
            ImGui::Dummy    ({ height, height });
            ImGui::SameLine (0.f, ui::em () * 0.3f);

            ImGui::SetNextItemWidth (-FLT_MIN);
            ImGui::SetNextWindowSizeConstraints ({ 0.f, 0.f }, { FLT_MAX, ui::em () * 22.f });

            bool changed = false;

            if (ImGui::BeginCombo (id, current.c_str (), ImGuiComboFlags_HeightLargest))
            {
                const float row = ui::em () * 2.f;

                for (const std::string & name : names)
                {
                    if (has (without, name)) continue;

                    ImGui::PushID (name.c_str ());

                    const ImVec2 at = ImGui::GetCursorScreenPos ();

                    if (ImGui::Selectable ("##material", name == current, 0, { 0.f, row })) { current = name; changed = true; }

                    if (ImGui::IsItemVisible ())
                    {
                        draw_picture (thumbnails, name, at, row);
                        ImGui::GetWindowDrawList ()->AddText ({ at.x + row + ui::em () * 0.4f, at.y + (row - ImGui::GetTextLineHeight ()) * 0.5f }, ui::color (ui::theme ().text), name.c_str ());
                    }

                    ImGui::PopID ();
                }

                ImGui::EndCombo ();
            }

            return changed;
        }

    }

    void Material_View::show (const std::string & name)
    {
        shown = name;
        workspace.set_open (Workspace::Panel::material, true);
        workspace.focus    (Workspace::Panel::material);
    }

    std::string Material_View::find_selected_material () const
    {
        const Entity selected = services.debug_ui.get_selected ();

        if (!services.registry.valid (selected)) return {};

        const Mesh_Renderer * renderer = services.registry.try_get< Mesh_Renderer >(selected);

        return renderer && renderer->material ? services.resources.name_of (*renderer->material) : std::string{};
    }

    void Material_View::draw (bool & open)
    {
        // The size it has the first time, when it is not docked: room for the preview beside the values.
        ImGui::SetNextWindowSize ({ ui::em () * 46.f, ui::em () * 34.f }, ImGuiCond_FirstUseEver);

        if (!ui::begin_panel ("Material", Icon::material, Tint::pink, &open)) { ui::end_panel (); return; }

        const std::vector< std::string > names = services.resources.material_names ();

        if (!has (names, shown))
        {
            shown = find_selected_material ();
            if (!has (names, shown)) shown = names.empty () ? std::string{} : names.front ();
        }

        const bool editing = services.editor.get_mode () == Editor::Mode::editing;

        draw_header (names, editing);

        if (!shown.empty ())
        {
            const std::shared_ptr< Material > material = services.resources.material (shown);

            if (!editing)
            {
                ImGui::PushStyleColor (ImGuiCol_Text, ui::color (Tint::orange));
                ImGui::TextWrapped    ("The game is running: these changes are lost when it stops.");
                ImGui::PopStyleColor  ();
            }

            const ImVec2 room = ImGui::GetContentRegionAvail ();

            if (room.x > ui::em () * 34.f)
            {
                const float side = std::min (room.x * 0.5f, std::max (room.y - ui::em () * 5.f, ui::em () * 14.f));

                ImGui::BeginChild ("shape", { side, 0.f });
                draw_preview      (*material, side, side);
                ImGui::EndChild   ();
                ImGui::SameLine   ();
                ImGui::BeginChild ("values");
                draw_values       (*material);
                draw_users        (*material);
                ImGui::EndChild   ();
            }
            else
            {
                ImGui::BeginChild ("values");

                const float width = ImGui::GetContentRegionAvail ().x;

                draw_preview    (*material, width, std::min (width, std::max (room.y * 0.5f, ui::em () * 10.f)));
                draw_values     (*material);
                draw_users      (*material);
                ImGui::EndChild ();
            }
        }

        ui::end_panel ();
    }

    void Material_View::draw_header (const std::vector< std::string > & names, bool editing)
    {
        const float side    = ImGui::GetFrameHeight ();
        const float buttons = (side + ui::px (2.f)) * 4.f + ImGui::GetStyle ().ItemSpacing.x;

        ImGui::BeginChild ("chosen", { std::max (ImGui::GetContentRegionAvail ().x - buttons, ui::em () * 6.f), side });
        choose_material   ("##material", thumbnails, names, shown);
        ImGui::EndChild   ();

        ImGui::SameLine      ();
        ImGui::BeginDisabled (!editing);

        if (ui::icon_button ("new", Icon::plus, Tint::green, "New material")) ask_name (Naming::create);
        ImGui::SameLine (0.f, ui::px (2.f));

        ImGui::BeginDisabled (shown.empty ());

        if (ui::icon_button ("duplicate", Icon::copy, Tint::blue, "Duplicate")) duplicate ();
        ImGui::SameLine (0.f, ui::px (2.f));
        if (ui::icon_button ("rename", Icon::pencil, Tint::violet, "Rename")) ask_name (Naming::rename);
        ImGui::SameLine (0.f, ui::px (2.f));
        if (ui::icon_button ("delete", Icon::trash, Tint::red, "Delete...")) ask_removal ({ shown });

        ImGui::EndDisabled ();
        ImGui::EndDisabled ();
    }

    void Material_View::draw_preview (Material & material, float width, float height)
    {
        const Entity          selected = services.debug_ui.get_selected ();
        const Mesh_Renderer * renderer = services.registry.valid (selected) ? services.registry.try_get< Mesh_Renderer >(selected) : nullptr;
        const Mesh          * mesh     = renderer ? renderer->mesh.get () : nullptr;

        preview.draw (services, material, mesh, { width, height });

        if (const auto asset = accept_asset (Asset_Type::texture))
        {
            try
            {
                material.albedo = services.resources.texture (asset->path, Texture_Use::color);
                ui::mark_touched ();
            }
            catch (const std::exception & exception) { log_error ("%s", exception.what ()); }
        }

        // The shapes, each with its colour.

        constexpr int  count = int(Material_Preview::Shape::count);
        constexpr Tint tints[count] = { Tint::pink, Tint::violet, Tint::blue, Tint::teal, Tint::yellow };

        // In a narrow window they take two rows, so that their names are whole.
        const float gap    = ui::px (3.f);
        const float widest = ImGui::CalcTextSize ("Selected").x + ImGui::GetStyle ().FramePadding.x * 2.f;
        const int   row    = width < (widest + gap) * float(count) ? 3 : count;
        const float each   = (width - gap * float(row - 1)) / float(row);

        for (int i = 0; i < count; ++i)
        {
            if (i % row) ImGui::SameLine (0.f, gap);

            const bool picked = preview.shape == Material_Preview::Shape(i);

            ImGui::BeginDisabled  (i == count - 1 && !mesh);
            ImGui::PushStyleColor (ImGuiCol_Button, ui::color (tints[i], picked ? 1.f : 0.16f));
            ImGui::PushStyleColor (ImGuiCol_Text,   ui::color (picked ? choose_text_color (ui::theme ().get (tints[i])) : ui::theme ().text));

            if (ImGui::Button (shape_names[i], { each, 0.f })) preview.shape = Material_Preview::Shape(i);

            ImGui::PopStyleColor (2);
            ImGui::EndDisabled   ();
        }

        ui::toggle ("Scene light", preview.light_of_scene);
        ImGui::Spacing ();
    }

    void Material_View::draw_values (Material & material)
    {
        Ui_Archive archive (services.registry, &services.resources, &thumbnails);

        const auto card = [&] (const char * label, Icon icon, Tint tint, void (* draw_part) (Ui_Archive &, Material &))
        {
            if (ui::begin_card (label, icon, tint)) draw_part (archive, material);
            ui::end_card ();
        };

        card ("Colour",  Icon::palette, Tint::pink,   draw_material_colour );
        card ("Relief",  Icon::texture, Tint::violet, draw_material_relief );
        card ("Surface", Icon::material, Tint::teal,  draw_material_surface);
        card ("Light",   Icon::light,   Tint::yellow, draw_material_light  );
    }

    void Material_View::draw_users (const Material & material)
    {
        // Reading every file takes a while: not in every frame.
        if (files_of != shown || ImGui::GetTime () > files_until || ImGui::IsWindowAppearing ())
        {
            files       = services.resources.get_paths ().find_material_users (shown);
            files_of    = shown;
            files_until = ImGui::GetTime () + 3.0;
        }

        if (ui::begin_card ("Who uses it", Icon::link, Tint::blue))
        {
            std::size_t objects = 0;

            services.registry.view< Mesh_Renderer >().each ([&] (Entity entity, const Mesh_Renderer & renderer)
            {
                if (renderer.material.get () != &material || services.registry.has< Editor_Hidden >(entity)) return;

                ++objects;

                const Look look = look_of (services.registry, entity);

                ImGui::PushID (int(entity));

                if (ui::menu_item (look.icon, look.tint, name_of (services.registry, entity).c_str (), nullptr, services.debug_ui.get_selected () == entity))
                {
                    services.debug_ui.set_selected (entity);
                }

                ImGui::PopID ();
            });

            if (!objects) ui::hint ("No object of the open scene.");

            if (!files.empty ())
            {
                ImGui::SeparatorText ("Files");
                for (const std::string & file : files) ui::icon_text (look_of (asset_type_of (file)).icon, look_of (asset_type_of (file)).tint, file.c_str ());
            }
        }

        ui::end_card ();
    }

    void Material_View::duplicate ()
    {
        if (shown.empty () || services.editor.get_mode () != Editor::Mode::editing) return;

        const std::vector< std::string > names = services.resources.material_names ();

        if (!has (names, shown)) return;

        std::string name = shown + " 2";
        for (int i = 3; has (names, name); ++i) name = shown + " " + std::to_string (i);

        services.resources.add_material (name, std::make_shared< Material >(*services.resources.material (shown)));
        services.editor.mark_changed ();
        shown = name;
    }

    void Material_View::ask_name (Naming purpose)
    {
        naming     = purpose;
        opens_name = true;

        // A new one is offered a name that is free.
        std::string name = purpose == Naming::rename ? shown : "material";

        if (purpose == Naming::create)
        {
            const std::vector< std::string > names = services.resources.material_names ();

            for (int i = 2; has (names, name); ++i) name = "material " + std::to_string (i);
        }

        std::snprintf (new_name, sizeof(new_name), "%s", name.c_str ());
    }

    void Material_View::ask_removal (std::vector< std::string > names)
    {
        if (names.empty () || services.editor.get_mode () != Editor::Mode::editing) return;

        removing      = std::move(names);
        opens_removal = true;

        const std::vector< std::string > all = services.resources.material_names ();

        // What had it receives this one, unless the user chooses another.
        replacement = has (all, "plain") && !has (removing, "plain") ? "plain" : "";

        for (const std::string & name : all) if (replacement.empty () && !has (removing, name)) replacement = name;

        removing_users.clear ();

        for (const std::string & name : removing)
        {
            for (const std::string & file : services.resources.get_paths ().find_material_users (name))
            {
                if (!has (removing_users, file)) removing_users.push_back (file);
            }
        }
    }

    void Material_View::draw_dialogs ()
    {
        draw_name_dialog    ();
        draw_removal_dialog ();
    }

    void Material_View::draw_name_dialog ()
    {
        if (naming == Naming::none) return;

        const char * const title = naming == Naming::create ? "New material###name material" : "Rename the material###name material";

        if (std::exchange (opens_name, false))
        {
            ImGui::OpenPopup        (title);
            ImGui::SetNextWindowPos (ImGui::GetMainViewport ()->GetCenter (), ImGuiCond_Always, { 0.5f, 0.5f });
        }

        if (!ImGui::BeginPopupModal (title, nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            naming = Naming::none;
            return;
        }

        if (ImGui::IsWindowAppearing ()) ImGui::SetKeyboardFocusHere ();

        ImGui::SetNextItemWidth (ui::em () * 18.f);

        const bool entered = ImGui::InputText ("##name", new_name, sizeof(new_name), ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);

        const std::string name = new_name;
        const bool        same = naming == Naming::rename && name == shown;
        const bool        taken = !same && has (services.resources.material_names (), name);
        const char      * const problem = name.empty () ? "It needs a name" : taken ? "There is already a material with that name" : nullptr;

        ImGui::PushStyleColor (ImGuiCol_Text, ui::color (Tint::orange));
        ImGui::TextUnformatted (problem ? problem : " ");
        ImGui::PopStyleColor  ();

        ImGui::BeginDisabled (problem);
        const bool accepted = ui::big_button ("Accept", Icon::save, Tint::green) || (entered && !problem);
        ImGui::EndDisabled   ();

        ImGui::SameLine ();

        const bool cancelled = ui::big_button ("Cancel", Icon::close, Tint::violet) || ImGui::IsKeyPressed (ImGuiKey_Escape);

        if (accepted && !problem)
        {
            if (naming == Naming::create)
            {
                auto material = std::make_shared< Material >();

                try
                {
                    material->shader = services.resources.shader ("lit");
                    services.resources.add_material (name, std::move(material));
                    services.editor.mark_changed ();
                    shown = name;
                }
                catch (const std::exception & exception) { log_error ("%s", exception.what ()); }
            }
            else if (!same) services.editor.rename_material (shown, name, [this, name] { shown = name; });
        }

        if ((accepted && !problem) || cancelled)
        {
            naming = Naming::none;
            ImGui::CloseCurrentPopup ();
        }

        ImGui::EndPopup ();
    }

    void Material_View::draw_removal_dialog ()
    {
        if (removing.empty ()) return;

        constexpr const char * title = "Delete materials";

        if (std::exchange (opens_removal, false))
        {
            ImGui::OpenPopup        (title);
            ImGui::SetNextWindowPos (ImGui::GetMainViewport ()->GetCenter (), ImGuiCond_Always, { 0.5f, 0.5f });
        }

        if (!ImGui::BeginPopupModal (title, nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            removing.clear ();
            return;
        }

        const std::vector< std::string > names = services.resources.material_names ();

        for (const std::string & name : removing) ui::icon_text (Icon::material, Tint::pink, name.c_str ());

        ImGui::Spacing ();

        if (replacement.empty ())
        {
            ui::hint ("The library must keep one material.");
        }
        else
        {
            std::size_t objects = 0;

            services.registry.view< Mesh_Renderer >().each ([&] (Entity, const Mesh_Renderer & renderer)
            {
                if (renderer.material && has (removing, services.resources.name_of (*renderer.material))) ++objects;
            });

            ImGui::Text ("Used by %zu objects of the open scene and %zu files.", objects, removing_users.size ());

            if (!removing_users.empty ())
            {
                ImGui::BeginChild ("users", { ui::em () * 24.f, std::min (float(removing_users.size ()), 6.f) * ImGui::GetTextLineHeightWithSpacing () });
                for (const std::string & file : removing_users) ui::icon_text (look_of (asset_type_of (file)).icon, look_of (asset_type_of (file)).tint, file.c_str ());
                ImGui::EndChild   ();
            }

            ImGui::TextUnformatted ("What used them receives:");
            ImGui::BeginChild      ("replacement", { ui::em () * 24.f, ImGui::GetFrameHeight () });
            choose_material        ("##replacement", thumbnails, names, replacement, removing);
            ImGui::EndChild        ();

            ImGui::Spacing        ();
            ImGui::PushStyleColor (ImGuiCol_Text, ui::color (Tint::orange));
            ImGui::TextUnformatted ("This cannot be undone. The material library is saved,\nwith any other change that it has.");
            ImGui::PopStyleColor  ();
        }

        ImGui::Spacing ();

        ImGui::BeginDisabled (replacement.empty ());
        const bool accepted = ui::big_button ("Delete", Icon::trash, Tint::red);
        ImGui::EndDisabled   ();

        ImGui::SameLine ();

        const bool cancelled = ui::big_button ("Cancel", Icon::close, Tint::violet) || ImGui::IsKeyPressed (ImGuiKey_Escape);

        if (accepted)
        {
            const bool was_shown = has (removing, shown);

            services.editor.remove_materials (removing, replacement, [this, was_shown, next = replacement] { if (was_shown) shown = next; });
        }

        if (accepted || cancelled)
        {
            removing.clear ();
            ImGui::CloseCurrentPopup ();
        }

        ImGui::EndPopup ();
    }

}
