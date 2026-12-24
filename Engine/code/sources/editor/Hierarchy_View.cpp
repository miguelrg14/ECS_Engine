// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Hierarchy_View.hpp"

#include "Inspector_View.hpp"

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
#include <cfloat>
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

        /// Also while a button on the row is held: or it would be gone before it is released.
        bool row_hovered ()
        {
            return ImGui::IsItemHovered (ImGuiHoveredFlags_AllowWhenOverlappedByItem | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
        }

        /// The button of the eye or of the padlock of a folder. What comes from a folder above is only shown.
        bool folder_switch (const char * id, Icon on_icon, Icon off_icon, Tint tint, const char * tooltip, const ImVec2 & corner, float size, bool on, bool inherited, bool hovered)
        {
            if (!hovered && !on)
            {
                const float picture = size * 0.62f, edge = (size - picture) * 0.5f;

                if (inherited) ui::draw_icon (*ImGui::GetWindowDrawList (), on_icon, { corner.x + edge, corner.y + edge }, picture, ui::color (ui::theme ().dim, 0.7f));
                return false;
            }

            ImGui::SetCursorScreenPos (corner);

            return ui::icon_button (id, on ? on_icon : off_icon, on ? Tint::orange : tint, tooltip, on, size);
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

                const Entity placed = services.debug_ui.get_selected ();

                if      (services.registry.has< Scene_Folder >(parent)) services.editor.put_in_folder ({ placed }, parent);
                else if (services.registry.valid (parent))              set_parent (services.registry, placed, parent);
            }

            ImGui::EndMenu ();
        }
    }

    void Hierarchy_View::draw (bool & open)
    {
        if (!ui::begin_panel ("Hierarchy", Icon::hierarchy, Tint::teal, &open)) { ui::end_panel (); return; }

        if (ui::icon_button ("create", Icon::plus, Tint::teal, "Create an object")) ImGui::OpenPopup ("create");

        if (ImGui::BeginPopup ("create"))
        {
            if (ui::menu_item (Icon::folder, Tint::yellow, "New folder")) start_new_folder (services.editor.create_folder ());

            ImGui::Separator ();
            draw_create_menu (services);
            ImGui::EndPopup  ();
        }

        ImGui::SameLine         ();
        ImGui::SetNextItemWidth (-1.f);
        ui::search              ("filter", filter, sizeof(filter), "Search");

        draw_filters ();

        // Something else was selected: the folder is no longer the chosen one.
        if (!services.registry.has< Scene_Folder >(chosen_folder) || services.debug_ui.get_selection_count () != chosen_at) chosen_folder = null_entity;

        const Entity selected = services.debug_ui.get_selected ();

        if (selected != revealed) { reveal (selected); revealed = selected; }

        gather_rows ();

        spacing = ImGui::GetStyle ().ItemSpacing.y;

        ImGui::PushStyleVar (ImGuiStyleVar_ItemSpacing, { 0.f, 0.f });
        ImGui::BeginChild   ("rows", { 0.f, 0.f }, ImGuiChildFlags_None, ImGuiWindowFlags_NoNav);

        const float height = std::floor (ui::em () * 1.55f);

        if (scrolls)
        {
            const auto place = std::ranges::find (rows, chosen_folder != null_entity ? chosen_folder : selected, &Row::entity);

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

            if (ui::menu_item (Icon::folder, Tint::yellow, "New folder")) start_new_folder (services.editor.create_folder ());

            ImGui::Separator    ();
            draw_create_menu    (services);
            ImGui::PopStyleVar  ();
            ImGui::EndPopup     ();
        }

        const bool of_a_kind = std::ranges::find (filters, true) != filters.end ();

        if (rows.empty ()) ui::hint (of_a_kind ? "Nothing of that kind." : filter[0] ? "Nothing with that name." : "The scene is empty. Press + to create something.");

        move_with_keys ();

        ImGui::EndChild    ();
        ImGui::PopStyleVar ();

        Registry & registry = services.registry;

        if (registry.has< Scene_Folder >(moved_to)) services.editor.put_in_folder (moved, moved_to);
        else for (const Entity child : moved)
        {
            if (!registry.valid (child)) continue;

            set_parent (registry, child, moved_to);

            // Dropped on the empty space: out of its folder too. A folder has no Transform, only this.
            if (moved_to == null_entity && registry.has< In_Folder >(child)) registry.remove< In_Folder >(child);

            services.editor.mark_changed ();
        }

        moved.clear ();

        ui::end_panel ();
    }

    void Hierarchy_View::gather_rows ()
    {
        rows.clear ();

        Registry & registry = services.registry;

        const bool of_a_kind = std::ranges::find (filters, true) != filters.end ();

        if (filter[0] || of_a_kind)
        {
            // A list, without the tree.
            registry.each ([&] (Entity entity)
            {
                const bool is_folder = registry.has< Scene_Folder >(entity);

                if (of_a_kind)
                {
                    bool is_wanted = false;

                    for (std::size_t i = 0; i < filters.size (); ++i) is_wanted |= filters[i] && is_of_kind (registry, entity, Object_Kind(i));

                    if (!is_wanted) return;
                }

                if (contains (name_of (registry, entity), filter)) rows.push_back ({ entity, 0, false, is_folder, is_folder ? int(objects_in (registry, entity).size ()) : 0 });
            });
            return;
        }

        std::unordered_map< Entity, std::vector< Entity > > children, objects, folders;
        std::vector< Entity > roots;

        registry.each ([&] (Entity entity)
        {
            const Transform * transform = registry.try_get< Transform >(entity);

            if      (registry.has< Scene_Folder >(entity))                                              folders[folder_of (registry, entity)].push_back (entity);
            else if (transform && registry.valid (transform->parent) && transform->parent != entity)   children[transform->parent].push_back (entity);
            else if (const Entity folder = folder_of (registry, entity); folder != null_entity)        objects[folder].push_back (entity);
            else                                                                                        roots.push_back (entity);
        });

        for (auto & [above, inside] : folders)
        {
            std::ranges::stable_sort (inside, [&] (Entity a, Entity b)
            {
                const std::string first = name_of (registry, a), second = name_of (registry, b);

                return std::ranges::lexicographical_compare (first, second, [] (char x, char y) { return std::tolower (std::uint8_t(x)) < std::tolower (std::uint8_t(y)); });
            });
        }

        const auto & unfolded = services.editor.get_unfolded ();

        const auto add = [&] (const auto & self, Entity entity, int depth) -> void
        {
            const auto found = children.find (entity);

            rows.push_back ({ entity, depth, found != children.end () });

            if (found == children.end () || !unfolded.contains (entity) || depth > 64) return;

            for (const Entity child : found->second) self (self, child, depth + 1);
        };

        const auto count = [&] (const auto & self, Entity folder, int depth) -> int
        {
            int total = objects.contains (folder) ? int(objects.at (folder).size ()) : 0;

            if (folders.contains (folder) && depth < 64) for (const Entity inside : folders.at (folder)) total += self (self, inside, depth + 1);

            return total;
        };

        const auto add_folder = [&] (const auto & self, Entity folder, int depth, bool hidden, bool locked) -> void
        {
            const bool has_children = objects.contains (folder) || folders.contains (folder);

            rows.push_back ({ folder, depth, has_children, true, count (count, folder, 0), hidden, locked });

            if (!has_children || !unfolded.contains (folder) || depth > 64) return;

            const Scene_Folder & data = registry.get< Scene_Folder >(folder);

            if (folders.contains (folder)) for (const Entity inside : folders.at (folder)) self (self, inside, depth + 1, hidden || data.hidden, locked || data.locked);
            if (objects.contains (folder)) for (const Entity object : objects.at (folder)) add (add, object, depth + 1);
        };

        if (folders.contains (null_entity)) for (const Entity folder : folders.at (null_entity)) add_folder (add_folder, folder, 0, false, false);

        for (const Entity root : roots) add (add, root, 0);
    }

    void Hierarchy_View::reveal (Entity entity)
    {
        Registry & registry = services.registry;

        scrolls = true;

        for (int i = 0; i < 64; ++i)
        {
            const Transform * transform = registry.try_get< Transform >(entity);

            if (!transform || !registry.valid (transform->parent)) break;

            entity = transform->parent;
            services.editor.get_unfolded ().insert (entity);
        }

        services.editor.unfold_folder (folder_of (registry, entity));
    }

    void Hierarchy_View::draw_row (const Row & row, float height)
    {
        Registry & registry = services.registry;

        if (!registry.valid (row.entity)) return;           // removed by the row above

        if (row.is_folder) { draw_folder_row (row, height); return; }

        auto & unfolded = services.editor.get_unfolded ();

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
        const bool hovered = row_hovered ();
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

        const float light = ui::animate (ImGui::GetID ("row"), hovered && !selected ? 0.07f : 0.f);

        if (selected)        list.AddRectFilled (corner, end, ui::color (look.tint, 0.28f), em * 0.35f);
        else if (light > 0.f) list.AddRectFilled (corner, end, ui::color (ui::theme ().text, light), em * 0.35f);

        ui::draw_pulse (list, corner, end, std::uint64_t(int(entity)), em * 0.35f);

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

        // What its folder hides or locks is seen in the soft colour.
        const bool away   = registry.has< Editor_Hidden >(entity);
        const bool locked = registry.has< Editor_Locked >(entity);

        ui::draw_icon (list, look.icon, { left + em * 0.95f, middle }, picture, ui::color (look.tint, hidden || away ? 0.4f : 1.f));

        if (renamed == entity)
        {
            draw_name_field (entity, text_x, corner.y, end.x, height);
        }
        else
        {
            // Its own things (a copy of a prefab, something that will not be saved) have a colour of their own.

            const glm::vec3 & tone = registry.has< Transient >(entity) || hidden || away || locked ? ui::theme ().dim : registry.has< Prefab_Instance >(entity) || registry.has< Prefab_Part >(entity) ? ui::theme ().get (Tint::teal) : ui::theme ().text;

            list.PushClipRect (corner, { end.x - (mesh_renderer ? height : 0.f), end.y }, true);
            list.AddText      ({ text_x, corner.y + (height - ImGui::GetTextLineHeight ()) * 0.5f }, ui::color (tone), name.c_str ());
            list.PopClipRect  ();
        }

        if (mesh_renderer && (hovered || hidden) && renamed != entity)
        {
            ImGui::SetCursorScreenPos ({ end.x - height, corner.y });

            if (ui::icon_button ("eye", hidden ? Icon::eye_off : Icon::eye, look.tint, hidden ? "Show, also in the game" : "Hide, also in the game", false, height)) mesh_renderer->visible = hidden;
        }

        ImGui::SetCursorScreenPos ({ corner.x, end.y });
        ImGui::PopID ();
    }

    void Hierarchy_View::draw_filters ()
    {
        struct Filter { const char * id; Icon icon; Tint tint; const char * tooltip; };

        // In the order of Object_Kind.
        static constexpr Filter kinds[] =
        {
            { "lights",    Icon::light,  Tint::yellow, "Only lights"            },
            { "cameras",   Icon::camera, Tint::violet, "Only cameras"           },
            { "physics",   Icon::body,   Tint::red,    "Only what has physics"  },
            { "interface", Icon::layout, Tint::pink,   "Only the interface"     },
        };

        static_assert(std::size(kinds) == std::size_t(Object_Kind::count));

        for (std::size_t i = 0; i < std::size(kinds); ++i)
        {
            if (i > 0) ImGui::SameLine (0.f, ui::px (4.f));

            if (ui::icon_button (kinds[i].id, kinds[i].icon, kinds[i].tint, kinds[i].tooltip, filters[i])) filters[i] = !filters[i];
        }
    }

    void Hierarchy_View::draw_name_field (Entity entity, float left, float top, float right, float height)
    {
        Registry & registry = services.registry;

        const float em = ui::em ();

        ImGui::SetCursorScreenPos ({ left - em * 0.3f, top });
        ImGui::SetNextItemWidth   (right - left);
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

    void Hierarchy_View::draw_folder_row (const Row & row, float height)
    {
        Registry & registry = services.registry;

        const Entity       folder = row.entity;
        const Scene_Folder data   = registry.get< Scene_Folder >(folder);          // a copy: the menu can change it
        const Look         look   = look_of (data);
        const std::string  name   = name_of (registry, folder);

        ImGui::PushID (int(folder));

        const ImVec2 corner = ImGui::GetCursorScreenPos ();
        const float  width  = ImGui::GetContentRegionAvail ().x;
        const float  em     = ui::em ();
        const float  left   = corner.x + em * 0.2f + float(row.depth) * em * 0.95f;
        const ImVec2 end (corner.x + width, corner.y + height);

        ImDrawList & list = *ImGui::GetWindowDrawList ();

        ImGui::SetNextItemAllowOverlap ();

        const bool pressed = ImGui::InvisibleButton ("row", { std::max (width, 1.f), height });
        const bool hovered = row_hovered ();

        if (ImGui::BeginPopupContextItem ("menu"))
        {
            ImGui::PushStyleVar (ImGuiStyleVar_ItemSpacing, { spacing, spacing });
            draw_folder_context (folder);
            ImGui::PopStyleVar  ();
            ImGui::EndPopup     ();
        }

        if (!registry.valid (folder)) { ImGui::PopID (); return; }            // deleted in its menu

        if (ImGui::BeginDragDropSource ())
        {
            ImGui::SetDragDropPayload ("folder", &folder, sizeof(folder));
            ui::icon_text             (look.icon, look.tint, name.c_str ());
            ImGui::EndDragDropSource  ();
        }

        accept_drop (folder);

        // ---- What is seen: a band of its colour.

        const bool chosen = chosen_folder == folder;

        const float light = ui::animate (ImGui::GetID ("folder row"), chosen ? 0.34f : hovered ? 0.18f : 0.09f);

        list.AddRectFilled (corner, end, ui::color (look.tint, light), em * 0.35f);
        ui::draw_pulse     (list, corner, end, std::uint64_t(int(folder)), em * 0.35f);

        if (chosen) list.AddRectFilled (corner, { corner.x + em * 0.2f, end.y }, ui::color (look.tint), em * 0.1f);

        for (int i = 0; i < row.depth; ++i)
        {
            const float x = corner.x + em * 0.65f + float(i) * em * 0.95f;
            list.AddLine ({ x, corner.y }, { x, end.y }, ui::color (ui::theme ().dim, 0.22f), 1.f);
        }

        const float arrow = em * 0.75f, picture = em * 1.05f;
        const bool  over_arrow = row.has_children && ImGui::GetIO ().MousePos.x < left + em * 1.1f && ImGui::GetIO ().MousePos.x >= left - em * 0.2f;

        auto & unfolded = services.editor.get_unfolded ();

        if (row.has_children) ui::draw_icon (list, unfolded.contains (folder) ? Icon::down : Icon::right, { left, corner.y + (height - arrow) * 0.5f }, arrow, ui::color (over_arrow && hovered ? ui::theme ().text : ui::theme ().dim));

        if (pressed && over_arrow)
        {
            if (!unfolded.erase (folder)) unfolded.insert (folder);
        }
        else if (pressed) choose_folder (folder);

        const bool hidden = data.hidden || row.hidden;

        const float text_x = left + em * 2.25f;
        const float text_y = corner.y + (height - ImGui::GetTextLineHeight ()) * 0.5f;

        ui::draw_icon (list, look.icon, { left + em * 0.95f, corner.y + (height - picture) * 0.5f }, picture, ui::color (look.tint, hidden ? 0.4f : 1.f));

        if (renamed == folder)
        {
            draw_name_field (folder, text_x, corner.y, end.x, height);
        }
        else
        {
            const float      size  = ImGui::GetFontSize ();
            const float      wide  = ui::bold ()->CalcTextSizeA (size, FLT_MAX, 0.f, name.c_str ()).x;
            const glm::vec3 & tone = hidden || data.locked || row.locked ? ui::theme ().dim : ui::theme ().text;

            list.PushClipRect (corner, { end.x - height * 2.f, end.y }, true);
            list.AddText      (ui::bold (), size, { text_x, text_y }, ui::color (tone), name.c_str ());
            list.AddText      ({ text_x + wide + em * 0.5f, text_y }, ui::color (ui::theme ().dim), std::to_string (row.count).c_str ());
            list.PopClipRect  ();

            if (folder_switch ("eye", Icon::eye_off, Icon::eye, look.tint, data.hidden ? "Show" : "Hide while editing", { end.x - height * 2.f, corner.y }, height, data.hidden, row.hidden, hovered))
            {
                registry.get< Scene_Folder >(folder).hidden = !data.hidden;
                services.editor.mark_changed ();
            }

            if (folder_switch ("lock", Icon::lock, Icon::unlock, look.tint, data.locked ? "Unlock" : "Lock in the scene", { end.x - height, corner.y }, height, data.locked, row.locked, hovered))
            {
                registry.get< Scene_Folder >(folder).locked = !data.locked;
                services.editor.mark_changed ();
            }
        }

        ImGui::SetCursorScreenPos ({ corner.x, end.y });
        ImGui::PopID ();
    }

    void Hierarchy_View::draw_folder_context (Entity folder)
    {
        Editor   & editor   = services.editor;
        Registry & registry = services.registry;

        const Scene_Folder data = registry.get< Scene_Folder >(folder);

        if (ui::menu_item (Icon::folder, Tint::yellow, "New folder inside")) start_new_folder (editor.create_folder (folder, false));

        if (ui::begin_menu (Icon::plus, Tint::teal, "Create inside")) { draw_create_menu (services, folder); ImGui::EndMenu (); }

        ImGui::Separator ();

        if (ui::menu_item (Icon::target, Tint::yellow, "Select what is inside")) choose_folder (folder);
        if (ui::menu_item (Icon::pencil, Tint::orange, "Rename"))                start_rename  (folder);

        const float em = ui::em ();

        if (ui::begin_menu (Icon::palette, Tint::pink, "Colour"))
        {
            static constexpr const char * names[] = { "Red", "Orange", "Yellow", "Green", "Teal", "Blue", "Violet", "Pink" };

            static_assert(std::size(names) == tint_count);

            for (int i = 0; i < int(tint_count); ++i)
            {
                if (i > 0) ImGui::SameLine ();

                const ImVec2 corner = ImGui::GetCursorScreenPos ();
                const ImVec2 center (corner.x + em * 0.75f, corner.y + em * 0.75f);

                ImGui::PushID (i);

                if (ImGui::InvisibleButton ("colour", { em * 1.5f, em * 1.5f }))
                {
                    registry.get< Scene_Folder >(folder).color = Folder_Color(i);
                    editor.mark_changed ();
                }

                ImDrawList & list = *ImGui::GetWindowDrawList ();

                list.AddCircleFilled (center, em * (ImGui::IsItemHovered () ? 0.68f : 0.55f), ui::color (Tint(i)));

                if (int(data.color) == i) list.AddCircle (center, em * 0.72f, ui::color (ui::theme ().text), 0, ui::px (2.f));

                ImGui::SetItemTooltip ("%s", names[i]);
                ImGui::PopID ();
            }

            ImGui::EndMenu ();
        }

        if (ui::begin_menu (look_of (data).icon, look_of (data).tint, "Icon"))
        {
            static constexpr const char * names[] = { "Folder", "Tag", "Cube", "Light", "Camera", "Body", "Person", "Layout", "Sound", "Particles", "Script", "World" };

            for (int i = 0; i < int(std::size(names)); ++i)
            {
                if (i % 4 != 0) ImGui::SameLine ();

                Scene_Folder shown = data;
                shown.icon = Folder_Icon(i);

                ImGui::PushID (i);

                if (ui::icon_button ("icon", look_of (shown).icon, look_of (shown).tint, names[i], int(data.icon) == i, em * 2.f))
                {
                    registry.get< Scene_Folder >(folder).icon = Folder_Icon(i);
                    editor.mark_changed ();
                }

                ImGui::PopID ();
            }

            ImGui::EndMenu ();
        }

        ImGui::Separator ();

        if (ui::menu_item (data.hidden ? Icon::eye : Icon::eye_off, Tint::teal, data.hidden ? "Show" : "Hide while editing"))
        {
            registry.get< Scene_Folder >(folder).hidden = !data.hidden;
            editor.mark_changed ();
        }

        if (ui::menu_item (data.locked ? Icon::unlock : Icon::lock, Tint::orange, data.locked ? "Unlock" : "Lock in the scene"))
        {
            registry.get< Scene_Folder >(folder).locked = !data.locked;
            editor.mark_changed ();
        }

        if (ui::menu_item (Icon::copy, Tint::blue, "Duplicate")) editor.duplicate_folder (folder);

        ImGui::Separator ();

        if (ui::menu_item (Icon::trash, Tint::orange, "Delete, keep what is inside")) editor.remove_folder (folder, false);
        if (ui::menu_item (Icon::trash, Tint::red,    "Delete with everything inside")) editor.remove_folder (folder, true);
    }

    void Hierarchy_View::draw_move_menu (Entity entity)
    {
        Editor   & editor   = services.editor;
        Registry & registry = services.registry;

        // An element of an interface is where its canvas is.
        if (!ui::begin_menu (Icon::folder, Tint::yellow, "Move to folder", !registry.has< Ui_Element >(entity))) return;

        if (ui::menu_item (Icon::plus, Tint::teal, "New folder")) start_new_folder (editor.create_folder ());

        ImGui::Separator ();

        const Entity current = folder_of (registry, entity);

        const auto add = [&] (const auto & self, Entity above, int depth) -> void
        {
            for (const Entity folder : folders_in (registry, above))
            {
                const Look        look = look_of (registry, folder);
                const std::string text = std::string(std::size_t(depth) * 4, ' ') + name_of (registry, folder);

                ImGui::PushID (int(folder));

                if (ui::menu_item (look.icon, look.tint, text.c_str (), nullptr, folder == current)) editor.put_in_folder (editor.get_selected_roots (), folder);

                ImGui::PopID ();

                if (depth < 64) self (self, folder, depth + 1);
            }
        };

        add (add, null_entity, 0);

        if (ui::menu_item (Icon::close, Tint::red, "None", nullptr, current == null_entity)) editor.put_in_folder (editor.get_selected_roots (), null_entity);

        ImGui::EndMenu ();
    }

    void Hierarchy_View::choose_folder (Entity folder)
    {
        services.editor.select_folder (folder, ImGui::GetIO ().KeyCtrl);

        chosen_folder = folder;
        chosen_at     = services.debug_ui.get_selection_count ();
        range_start   = folder;
        revealed      = services.debug_ui.get_selected ();          // or choosing it would open it
    }

    void Hierarchy_View::start_new_folder (Entity folder)
    {
        chosen_folder = folder;
        chosen_at     = services.debug_ui.get_selection_count ();
        scrolls       = true;

        start_rename (folder);
    }

    void Hierarchy_View::draw_context (Entity entity)
    {
        Editor & editor = services.editor;

        if (ui::begin_menu (Icon::plus, Tint::teal, "Create inside")) { draw_create_menu (services, entity); ImGui::EndMenu (); }

        draw_move_menu (entity);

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

            for (auto row = std::min (from, to); row <= std::max (from, to); ++row) if (row->entity != entity && !row->is_folder) chosen.push_back (row->entity);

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
        const bool takes_folders = parent == null_entity || services.registry.has< Scene_Folder >(parent);

        if (ImGui::BeginDragDropTarget ())
        {
            Entity child;

            if (const ImGuiPayload * payload = ImGui::AcceptDragDropPayload ("entity"))
            {
                std::memcpy (&child, payload->Data, sizeof(child));

                // One of several takes all of them. It is done after drawing the tree.
                moved    = services.debug_ui.is_selected (child) ? services.editor.get_selected_roots () : std::vector< Entity >{ child };
                moved_to = parent;
                services.editor.get_unfolded ().insert (parent);
            }

            if (const ImGuiPayload * payload = takes_folders ? ImGui::AcceptDragDropPayload ("folder") : nullptr)
            {
                std::memcpy (&child, payload->Data, sizeof(child));

                moved    = { child };
                moved_to = parent;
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

        if (services.registry.valid (parent))
        {
            if (const auto asset = accept_asset (Asset_Type::script))
            {
                if (!std::ranges::count (services.debug_ui.get_selection (), parent)) services.debug_ui.set_selected (parent);

                add_script_file (services, asset->path, services.debug_ui.get_selection ());
            }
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

        const auto place = std::ranges::find (rows, chosen_folder != null_entity ? chosen_folder : services.debug_ui.get_selected (), &Row::entity);

        const int current = place == rows.end () ? -1 : int(place - rows.begin ());
        int       next    = current;

        if (ImGui::IsKeyPressed (ImGuiKey_DownArrow)) next = std::min (current + 1, int(rows.size ()) - 1);
        if (ImGui::IsKeyPressed (ImGuiKey_UpArrow))   next = std::max (current - 1, 0);

        if (next != current)
        {
            const Entity entity    = rows[std::size_t(next)].entity;
            const bool   is_folder = rows[std::size_t(next)].is_folder;

            if      (is_folder)               choose_folder (entity);
            else if (ImGui::GetIO ().KeyShift) click (entity);
            else                             { services.debug_ui.set_selected (entity); range_start = entity; }

            if (!is_folder) { chosen_folder = null_entity; revealed = entity; }

            scrolls = true;
        }

        if (current < 0) return;

        if (ImGui::IsKeyPressed (ImGuiKey_RightArrow)) services.editor.get_unfolded ().insert (place->entity);
        if (ImGui::IsKeyPressed (ImGuiKey_LeftArrow))  services.editor.get_unfolded ().erase  (place->entity);
        if (ImGui::IsKeyPressed (ImGuiKey_Enter, false)) start_rename (place->entity);
    }

}
