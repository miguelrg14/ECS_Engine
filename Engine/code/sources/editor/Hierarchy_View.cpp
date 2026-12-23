// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Hierarchy_View.hpp"

#include "Asset_Drag.hpp"
#include "Look.hpp"
#include "Widgets.hpp"
#include "components.hpp"
#include "core/Log.hpp"
#include "editor/Actions.hpp"
#include "editor/Editor.hpp"
#include "resources/Resource_Manager.hpp"
#include "scene/Scene.hpp"
#include "systems/Debug_UI_System.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <exception>
#include <filesystem>
#include <string>
#include <unordered_map>

namespace engine
{

    namespace
    {

        bool contains (std::string_view text, std::string_view part)
        {
            const auto same = [] (char a, char b) { return std::tolower (std::uint8_t(a)) == std::tolower (std::uint8_t(b)); };

            return !std::ranges::search (text, part, same).empty () || part.empty ();
        }

    }

    std::string find_free_prefab_path (const std::string & assets_folder, const std::string & name, const std::string & folder)
    {
        // Its name in lower case, without what a file cannot have.
        std::string file = name;
        for (char & c : file) c = std::isalnum (std::uint8_t(c)) ? char(std::tolower (std::uint8_t(c))) : '_';

        // A prefab that exists is not touched: other scenes can use it.
        const std::string base = folder + "/" + file;
        std::string       path = base + ".json";

        for (int i = 2; std::filesystem::exists (assets_folder + path); ++i) path = base + "_" + std::to_string (i) + ".json";

        return path;
    }

    std::span< const Create_Item > get_create_items ()
    {
        using Object = Editor::Object;

        static const std::vector< Create_Item > items = []
        {
            const auto of = [] (Object object, const char * id, const char * name, const char * component)
            {
                const Look look = look_of_component (component);

                return Create_Item{ object, id, name, look.icon, look.tint };
            };

            return std::vector< Create_Item >
            {
                { Object::empty, "empty", "Empty", Icon::empty, Tint::violet },
                of (Object::cube, "cube", "Cube", "Mesh_Renderer"),
                { Object::sphere,   "sphere",   "Sphere",   Icon::material, Tint::blue },
                { Object::capsule,  "capsule",  "Capsule",  Icon::body,     Tint::blue },
                { Object::cylinder, "cylinder", "Cylinder", Icon::bar,      Tint::blue },
                { Object::plane,    "plane",    "Plane",    Icon::layout,   Tint::blue },
                of (Object::character,   "character",   "Character",   "Character"),
                of (Object::light,       "light",       "Light",       "Light"),
                of (Object::sun,         "sun",         "Sun",         "Directional_Light"),
                of (Object::camera,      "camera",      "Camera",      "Camera"),
                of (Object::sound,       "sound",       "Sound",       "Audio_Source"),
                of (Object::particles,   "particles",   "Particles",   "Particle_Emitter"),
                of (Object::environment, "environment", "Environment", "Environment"),
                of (Object::canvas,      "canvas",      "Canvas",      "Ui_Canvas"),
                { Object::panel, "panel", "Panel", Icon::material, Tint::violet },
                of (Object::image,  "image",  "Image",  "Ui_Image"),
                of (Object::text,   "text",   "Text",   "Ui_Text"),
                of (Object::button, "button", "Button", "Ui_Button"),
                of (Object::bar,    "bar",    "Bar",    "Ui_Bar"),
                of (Object::list,   "list",   "List",   "Ui_List"),
            };
        } ();

        return items;
    }

    void draw_create_menu (Editor_Services & services, Entity parent)
    {
        using Object = Editor::Object;

        const auto show = [&] (const Create_Item & item)
        {
            if (ui::menu_item (item.icon, item.tint, item.name)) services.editor.create (item.object, parent);
        };

        bool in_interface = false;

        for (const Create_Item & item : get_create_items ())
        {
            if (item.object == Object::cube || item.object == Object::character) ImGui::Separator ();

            if (item.object == Object::canvas)
            {
                ImGui::Separator ();
                if (!(in_interface = ui::begin_menu (Icon::layout, Tint::violet, "Interface"))) break;
            }

            show (item);

            if (item.object == Object::canvas) ImGui::Separator ();
        }

        if (in_interface) ImGui::EndMenu ();

        if (ui::begin_menu (Icon::prefab, Tint::teal, "Prefab"))
        {
            for (const Asset & asset : list_assets (services.resources.get_root ()))
            {
                if (asset.type != Asset_Type::prefab || !ui::menu_item (Icon::prefab, Tint::teal, asset.get_name ().c_str ())) continue;

                services.editor.place_and_select (asset);

                if (services.registry.valid (parent)) set_parent (services.registry, services.debug_ui.get_selected (), parent);
            }

            ImGui::EndMenu ();
        }
    }

    void Hierarchy_View::draw (bool & open)
    {
        if (!ui::begin_panel ("Hierarchy", Icon::hierarchy, Tint::teal, &open)) { ui::end_panel (); return; }

        if (ui::icon_button ("create", Icon::plus, Tint::teal, "Create an object")) ImGui::OpenPopup ("create");

        if (ImGui::BeginPopup ("create")) { draw_create_menu (services); ImGui::EndPopup (); }

        ImGui::SameLine         ();
        ImGui::SetNextItemWidth (-1.f);
        ui::search              ("filter", filter, sizeof(filter), "Search");

        const Entity selected = services.debug_ui.get_selected ();

        if (selected != revealed) { reveal (selected); revealed = selected; }

        gather_rows ();

        spacing = ImGui::GetStyle ().ItemSpacing.y;

        ImGui::PushStyleVar (ImGuiStyleVar_ItemSpacing, { 0.f, 0.f });
        ImGui::BeginChild   ("rows", { 0.f, 0.f }, ImGuiChildFlags_None, ImGuiWindowFlags_NoNav);

        const float height = std::floor (ui::em () * 1.55f);

        if (scrolls)
        {
            const auto place = std::ranges::find (rows, selected, &Row::entity);

            if (place != rows.end ())
            {
                const float y = float(place - rows.begin ()) * height;

                if (y < ImGui::GetScrollY () || y + height > ImGui::GetScrollY () + ImGui::GetWindowHeight ()) ImGui::SetScrollY (y - ImGui::GetWindowHeight () * 0.4f);
            }

            scrolls = false;
        }

        ImGuiListClipper clipper;
        clipper.Begin (int(rows.size ()), height);

        while (clipper.Step ()) for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) draw_row (rows[std::size_t(i)], height);

        // Under the last one: a click selects nothing, and what is dropped has no parent.

        const ImVec2 rest = ImGui::GetContentRegionAvail ();

        if (ImGui::InvisibleButton ("rest", { std::max (rest.x, 1.f), std::max (rest.y, height * 2.f) })) services.debug_ui.set_selected (null_entity);

        accept_drop (null_entity);

        if (ImGui::BeginPopupContextItem ("rest menu"))
        {
            ImGui::PushStyleVar (ImGuiStyleVar_ItemSpacing, { spacing, spacing });
            draw_create_menu    (services);
            ImGui::PopStyleVar  ();
            ImGui::EndPopup     ();
        }

        if (rows.empty ()) ui::hint (filter[0] ? "Nothing with that name." : "The scene is empty. Press + to create something.");

        move_with_keys ();

        ImGui::EndChild    ();
        ImGui::PopStyleVar ();

        for (const Entity child : moved) if (services.registry.valid (child)) { set_parent (services.registry, child, moved_to); services.editor.mark_changed (); }
        moved.clear ();

        ui::end_panel ();
    }

    void Hierarchy_View::gather_rows ()
    {
        rows.clear ();

        Registry & registry = services.registry;

        if (filter[0])
        {
            // A list, without the tree.
            registry.each ([&] (Entity entity) { if (contains (name_of (registry, entity), filter)) rows.push_back ({ entity, 0, false }); });
            return;
        }

        std::unordered_map< Entity, std::vector< Entity > > children;
        std::vector< Entity > roots;

        registry.each ([&] (Entity entity)
        {
            const Transform * transform = registry.try_get< Transform >(entity);

            if (transform && registry.valid (transform->parent) && transform->parent != entity) children[transform->parent].push_back (entity);
            else                                                                                roots.push_back (entity);
        });

        const auto add = [&] (const auto & self, Entity entity, int depth) -> void
        {
            const auto found = children.find (entity);

            rows.push_back ({ entity, depth, found != children.end () });

            if (found == children.end () || !unfolded.contains (entity) || depth > 64) return;

            for (const Entity child : found->second) self (self, child, depth + 1);
        };

        for (const Entity root : roots) add (add, root, 0);
    }

    void Hierarchy_View::reveal (Entity entity)
    {
        Registry & registry = services.registry;

        scrolls = true;

        for (int i = 0; i < 64; ++i)
        {
            const Transform * transform = registry.try_get< Transform >(entity);

            if (!transform || !registry.valid (transform->parent)) return;

            entity = transform->parent;
            unfolded.insert (entity);
        }
    }

    void Hierarchy_View::draw_row (const Row & row, float height)
    {
        Registry & registry = services.registry;

        if (!registry.valid (row.entity)) return;           // removed by the row above

        const Entity      entity   = row.entity;
        const bool        selected = services.debug_ui.is_selected (entity);
        const Look        look     = look_of (registry, entity);
        const std::string name     = name_of (registry, entity);

        ImGui::PushID (int(entity));

        const ImVec2 corner = ImGui::GetCursorScreenPos ();
        const float  width  = ImGui::GetContentRegionAvail ().x;
        const float  em     = ui::em ();
        const float  left   = corner.x + em * 0.2f + float(row.depth) * em * 0.95f;

        ImDrawList & list = *ImGui::GetWindowDrawList ();

        ImGui::SetNextItemAllowOverlap ();

        const bool pressed = ImGui::InvisibleButton ("row", { std::max (width, 1.f), height });
        const bool hovered = ImGui::IsItemHovered (ImGuiHoveredFlags_AllowWhenOverlappedByItem);
        const bool double_clicked = hovered && ImGui::IsMouseDoubleClicked (ImGuiMouseButton_Left);

        // The menu is for everything that is selected, if this is part of it.
        if (hovered && ImGui::IsMouseClicked (ImGuiMouseButton_Right) && !selected) { services.debug_ui.set_selected (entity); revealed = entity; }

        if (ImGui::BeginPopupContextItem ("menu"))
        {
            ImGui::PushStyleVar (ImGuiStyleVar_ItemSpacing, { spacing, spacing });
            draw_context        (entity);
            ImGui::PopStyleVar  ();
            ImGui::EndPopup     ();
        }

        if (ImGui::BeginDragDropSource ())
        {
            ImGui::SetDragDropPayload ("entity", &entity, sizeof(entity));

            const std::size_t count = selected ? services.editor.get_selected_roots ().size () : 1;
            ui::icon_text             (look.icon, look.tint, count > 1 ? (std::to_string (count) + " objects").c_str () : name.c_str ());
            ImGui::EndDragDropSource  ();
        }

        accept_drop (entity);

        // ---- What is seen.

        const ImVec2 end (corner.x + width, corner.y + height);

        if (selected)     list.AddRectFilled (corner, end, ui::color (look.tint, 0.28f), em * 0.35f);
        else if (hovered) list.AddRectFilled (corner, end, ui::color (ui::theme ().text, 0.07f), em * 0.35f);

        if (selected) list.AddRectFilled (corner, { corner.x + em * 0.2f, end.y }, ui::color (look.tint), em * 0.1f);

        // Lines that join it with its parents.
        for (int i = 0; i < row.depth; ++i)
        {
            const float x = corner.x + em * 0.65f + float(i) * em * 0.95f;
            list.AddLine ({ x, corner.y }, { x, end.y }, ui::color (ui::theme ().dim, 0.22f), 1.f);
        }

        const float arrow = em * 0.75f, picture = em * 1.05f;

        if (row.has_children)
        {
            const bool over_arrow = ImGui::GetIO ().MousePos.x < left + em * 1.1f && ImGui::GetIO ().MousePos.x >= left - em * 0.2f;

            ui::draw_icon (list, unfolded.contains (entity) ? Icon::down : Icon::right, { left, corner.y + (height - arrow) * 0.5f }, arrow, ui::color (over_arrow && hovered ? ui::theme ().text : ui::theme ().dim));

            if (pressed && over_arrow)
            {
                if (!unfolded.erase (entity)) unfolded.insert (entity);
            }
            else if (pressed) click (entity);
        }
        else if (pressed) click (entity);

        if (double_clicked && !ImGui::GetIO ().KeyCtrl && !ImGui::GetIO ().KeyShift) services.editor.focus ();

        Mesh_Renderer * mesh_renderer = registry.try_get< Mesh_Renderer >(entity);

        const bool  hidden = mesh_renderer && !mesh_renderer->visible;
        const float middle = corner.y + (height - picture) * 0.5f;
        const float text_x = left + em * 2.25f;

        ui::draw_icon (list, look.icon, { left + em * 0.95f, middle }, picture, ui::color (look.tint, hidden ? 0.4f : 1.f));

        if (renamed == entity)
        {
            ImGui::SetCursorScreenPos ({ text_x - em * 0.3f, corner.y });
            ImGui::SetNextItemWidth   (end.x - text_x);
            ImGui::PushStyleVar       (ImGuiStyleVar_FramePadding, { em * 0.3f, (height - ImGui::GetTextLineHeight ()) * 0.5f });

            if (rename_starts) ImGui::SetKeyboardFocusHere ();

            const bool entered = ImGui::InputText ("##name", new_name, sizeof(new_name), ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);

            if (entered || ImGui::IsItemDeactivatedAfterEdit ())
            {
                if (Name * component = registry.try_get< Name >(entity)) component->value = new_name;
                else                                                     registry.add< Name >(entity, new_name);

                services.editor.mark_changed ();
            }

            if (entered || (!rename_starts && ImGui::IsItemDeactivated ())) renamed = null_entity;

            rename_starts = false;

            ImGui::PopStyleVar ();
        }
        else
        {
            // Its own things (a copy of a prefab, something that will not be saved) have a colour of their own.

            const glm::vec3 & tone = registry.has< Transient >(entity) || hidden ? ui::theme ().dim : registry.has< Prefab_Instance >(entity) || registry.has< Prefab_Part >(entity) ? ui::theme ().get (Tint::teal) : ui::theme ().text;

            list.PushClipRect (corner, { end.x - (mesh_renderer ? height : 0.f), end.y }, true);
            list.AddText      ({ text_x, corner.y + (height - ImGui::GetTextLineHeight ()) * 0.5f }, ui::color (tone), name.c_str ());
            list.PopClipRect  ();
        }

        if (mesh_renderer && (hovered || hidden) && renamed != entity)
        {
            ImGui::SetCursorScreenPos ({ end.x - height, corner.y });

            if (ui::icon_button ("eye", hidden ? Icon::eye_off : Icon::eye, look.tint, hidden ? "Show" : "Hide", false, height)) mesh_renderer->visible = hidden;
        }

        ImGui::SetCursorScreenPos ({ corner.x, end.y });
        ImGui::PopID ();
    }

    void Hierarchy_View::draw_context (Entity entity)
    {
        Editor & editor = services.editor;

        if (ui::begin_menu (Icon::plus, Tint::teal, "Create inside")) { draw_create_menu (services, entity); ImGui::EndMenu (); }

        ImGui::Separator ();

        const auto keys = [this] (const char * id) { return services.actions.get_keys (id); };

        if (ui::menu_item (Icon::target, Tint::yellow, "Look at it", keys ("edit.focus").c_str ()))    editor.focus ();
        if (ui::menu_item (Icon::pencil, Tint::orange, "Rename"))                                       start_rename (entity);
        if (ui::menu_item (Icon::copy,   Tint::blue,   "Duplicate",  keys ("edit.duplicate").c_str ())) editor.duplicate ();
        if (ui::menu_item (Icon::folder, Tint::yellow, "Group",      keys ("edit.group").c_str ()))     editor.group ();

        const Transform * transform = services.registry.try_get< Transform >(entity);

        if (transform && services.registry.valid (transform->parent) && ui::menu_item (Icon::hierarchy, Tint::teal, "Take out of its parent")) { moved = editor.get_selected_roots (); moved_to = null_entity; }

        draw_prefab_menu (entity);

        ImGui::Separator ();

        if (ui::menu_item (Icon::trash, Tint::red, "Delete", services.actions.get_keys ("edit.delete").c_str ())) editor.remove_selected ();
    }

    void Hierarchy_View::draw_prefab_menu (Entity entity)
    {
        Editor   & editor   = services.editor;
        Registry & registry = services.registry;

        const Prefab_Instance * instance = registry.try_get< Prefab_Instance >(entity);

        if (ui::menu_item (Icon::prefab, Tint::teal, instance ? "Save as another prefab" : "Save as a prefab")) editor.make_prefab (entity, find_free_prefab_path (services.resources.get_root (), name_of (registry, entity)));

        if (!instance) return;

        const bool stopped = editor.get_mode () == Editor::Mode::editing;

        if (ui::menu_item (Icon::save, Tint::green,  "Change the prefab with this one", nullptr, false, stopped)) editor.apply_to_prefab  (entity);
        if (ui::menu_item (Icon::undo, Tint::orange, "Go back to the prefab",           nullptr, false, stopped)) editor.revert_to_prefab (entity);

        if (!registry.has< Prefab_Part >(entity) && ui::menu_item (Icon::hierarchy, Tint::violet, "Separate from the prefab")) editor.unpack (entity);
    }

    void Hierarchy_View::click (Entity entity)
    {
        const ImGuiIO & io = ImGui::GetIO ();

        revealed = entity;

        const auto from = std::ranges::find (rows, range_start, &Row::entity);
        const auto to   = std::ranges::find (rows, entity,      &Row::entity);

        if (io.KeyShift && from != rows.end () && to != rows.end ())
        {
            // From the last click to here, added to the rest with Ctrl.

            std::vector< Entity > chosen = io.KeyCtrl ? services.debug_ui.get_selection () : std::vector< Entity >{};

            for (auto row = std::min (from, to); row <= std::max (from, to); ++row) if (row->entity != entity) chosen.push_back (row->entity);

            std::erase       (chosen, entity);
            chosen.push_back (entity);
            services.debug_ui.set_selection (chosen);
            return;
        }

        range_start = entity;

        if (io.KeyCtrl) { services.debug_ui.toggle_selected (entity); revealed = services.debug_ui.get_selected (); }
        else            services.debug_ui.set_selected (entity);
    }

    void Hierarchy_View::accept_drop (Entity parent)
    {
        if (ImGui::BeginDragDropTarget ())
        {
            if (const ImGuiPayload * payload = ImGui::AcceptDragDropPayload ("entity"))
            {
                Entity child;
                std::memcpy (&child, payload->Data, sizeof(child));

                // One of several takes all of them. It is done after drawing the tree.
                moved    = services.debug_ui.is_selected (child) ? services.editor.get_selected_roots () : std::vector< Entity >{ child };
                moved_to = parent;
                unfolded.insert (parent);
            }

            ImGui::EndDragDropTarget ();
        }

        for (const Asset_Type type : { Asset_Type::model, Asset_Type::prefab, Asset_Type::sound })
        {
            const auto asset = accept_asset (type);

            if (!asset) continue;

            services.editor.place_and_select (*asset);

            if (services.registry.valid (parent)) { moved = { services.debug_ui.get_selected () }; moved_to = parent; }
        }

        if (!services.registry.has< Mesh_Renderer >(parent)) return;

        if (const auto asset = accept_asset (Asset_Type::material))
        {
            services.registry.get< Mesh_Renderer >(parent).material = services.resources.material (asset->path);
            services.editor.mark_changed ();
        }
    }

    void Hierarchy_View::start_rename (Entity entity)
    {
        renamed       = entity;
        rename_starts = true;
        std::snprintf (new_name, sizeof(new_name), "%s", name_of (services.registry, entity).c_str ());
    }

    void Hierarchy_View::move_with_keys ()
    {
        if (!ImGui::IsWindowFocused (ImGuiFocusedFlags_ChildWindows) || ImGui::GetIO ().WantTextInput || rows.empty ()) return;

        const auto place = std::ranges::find (rows, services.debug_ui.get_selected (), &Row::entity);

        const int current = place == rows.end () ? -1 : int(place - rows.begin ());
        int       next    = current;

        if (ImGui::IsKeyPressed (ImGuiKey_DownArrow)) next = std::min (current + 1, int(rows.size ()) - 1);
        if (ImGui::IsKeyPressed (ImGuiKey_UpArrow))   next = std::max (current - 1, 0);

        if (next != current)
        {
            const Entity entity = rows[std::size_t(next)].entity;

            if (ImGui::GetIO ().KeyShift) click (entity);
            else                        { services.debug_ui.set_selected (entity); range_start = entity; }

            revealed = entity;
            scrolls  = true;
        }

        if (current < 0) return;

        if (ImGui::IsKeyPressed (ImGuiKey_RightArrow)) unfolded.insert (place->entity);
        if (ImGui::IsKeyPressed (ImGuiKey_LeftArrow))  unfolded.erase  (place->entity);
        if (ImGui::IsKeyPressed (ImGuiKey_Enter, false)) start_rename (place->entity);
    }

}
