// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "editor/Ui_Archive.hpp"

#include "Asset_Drag.hpp"
#include "Curve_Editor.hpp"
#include "Look.hpp"
#include "Thumbnails.hpp"
#include "Widgets.hpp"
#include "components/Scene_Folder.hpp"
#include "core/Log.hpp"
#include "resources/Resource_Manager.hpp"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <exception>
#include <string_view>

namespace engine
{

    namespace
    {

        /// Faster for large values: a distance of 200 and a friction of 0.5 use the same widget.
        float speed_for (float value) { return std::clamp (std::abs (value) * 0.01f, 0.005f, 1.f); }

        /// The file may not be valid: then the old one stays.
        template< typename T, typename Function >
        void assign (std::shared_ptr< T > & value, const std::string & chosen, const Function & load)
        {
            if (chosen.empty ()) { value.reset (); return; }

            try                                      { value = load (chosen); }
            catch (const std::exception & exception) { log_error ("%s", exception.what ()); }
        }

        /// "models/Fox.glb" to "Fox".
        std::string short_name (const std::string & path, Asset_Type type) { return Asset{ path, type }.get_name (); }

    }

    void Ui_Archive::field (const char * name, bool        & value) { ui::toggle     (to_label (name).c_str (), value); }
    void Ui_Archive::field (const char * name, int         & value) { ui::drag       (to_label (name).c_str (), value); }
    void Ui_Archive::field (const char * name, float       & value) { ui::drag       (to_label (name).c_str (), value, speed_for (value)); }
    void Ui_Archive::field (const char * name, std::string & value) { ui::edit       (to_label (name).c_str (), value); }
    void Ui_Archive::field (const char * name, glm::vec2   & value) { ui::edit       (to_label (name).c_str (), value); }
    void Ui_Archive::field (const char * name, glm::vec3   & value) { ui::edit       (to_label (name).c_str (), value); }
    void Ui_Archive::color (const char * name, glm::vec3   & value) { ui::edit_color (to_label (name).c_str (), value); }

    void Ui_Archive::range (const char * name, float & value, float min, float max) { ui::slider (to_label (name).c_str (), value, min, max); }

    void Ui_Archive::asset (const char * name, std::string & path, Asset_Type type)
    {
        if (!resources) { ui::edit (to_label (name).c_str (), path); return; }

        // The materials are not files: their names are in a library.
        choose (name, type, path, type == Asset_Type::material ? resources->material_names () : std::vector< std::string >{});
    }

    void Ui_Archive::keep (Kept_Fields & ) { ui::hint ("This script is not available. Its values are kept as they are."); }

    void Ui_Archive::choice (const char * name, int & value, const std::vector< const char * > & names)
    {
        // "sphere" in the files, "Sphere" here.
        const auto text = [&] (int index) { return index >= 0 && index < int(names.size ()) ? to_label (names[std::size_t(index)]) : std::string("?"); };

        ui::property  (to_label (name).c_str ());
        ImGui::PushID (name);

        if (ImGui::BeginCombo ("##choice", text (value).c_str ()))
        {
            for (int i = 0; i < int(names.size ()); ++i) if (ImGui::Selectable (text (i).c_str (), i == value)) value = i;
            ImGui::EndCombo ();
        }

        ImGui::PopID ();
    }

    void Ui_Archive::field (const char * name, glm::quat & value)
    {
        // Edited as angles; written back only when they change, so it does not drift.
        glm::vec3 degrees = glm::degrees (glm::eulerAngles (value));

        if (ui::edit (to_label (name).c_str (), degrees, 0.5f)) value = glm::quat (glm::radians (degrees));
    }

    void Ui_Archive::field (const char * name, std::vector< glm::vec3 > & value)
    {
        ImGui::PushID (name);

        if (ImGui::TreeNodeEx ("list", ImGuiTreeNodeFlags_SpanAvailWidth, "%s (%zu)", to_label (name).c_str (), value.size ()))
        {
            for (std::size_t i = 0; i < value.size (); ++i)
            {
                ImGui::PushID (int(i));
                const bool removed = ui::icon_button ("remove", Icon::close, Tint::red, "Remove");
                ImGui::SameLine ();
                ui::edit (std::to_string (i + 1).c_str (), value[i]);
                ImGui::PopID ();

                if (removed) { value.erase (value.begin () + std::ptrdiff_t(i)); break; }
            }

            if (ui::icon_button ("add", Icon::plus, Tint::green, "Add another")) value.push_back (value.empty () ? glm::vec3(0.f) : value.back ());

            ImGui::TreePop ();
        }

        ImGui::PopID ();
    }

    void Ui_Archive::field (const char * name, Curve & value)
    {
        ui::edit_curve (to_label (name).c_str (), value, { objects, [this, name] { return is_different && is_different (name); } });
    }

    void Ui_Archive::field (const char * name, Gradient & value)
    {
        ui::edit_gradient (to_label (name).c_str (), value, { objects, [this, name] { return is_different && is_different (name); } });
    }

    bool Ui_Archive::choose (const char * name, Asset_Type type, std::string & current, const std::vector< std::string > & names) const
    {
        const Look  look   = look_of (type);
        const float height = ImGui::GetFrameHeight ();

        const auto picture_of = [&] (const std::string & path) -> std::uint32_t
        {
            if (!thumbnails || path.empty ()) return 0;

            try
            {
                if (type == Asset_Type::texture)                                    return thumbnails->texture (path);
                if (type == Asset_Type::material)                                   return thumbnails->material (path);
                if (type == Asset_Type::model && path.find ('.') < path.size ())    return thumbnails->model (path);        // not "cube"
            }
            catch (const std::exception & ) {}

            return 0;
        };

        // The image, or the icon of its type.

        const auto draw_picture = [&] (const std::string & path, const ImVec2 & corner, float size)
        {
            ImDrawList  & list  = *ImGui::GetWindowDrawList ();
            const float   round = ImGui::GetStyle ().FrameRounding;

            if (const std::uint32_t picture = picture_of (path)) list.AddImageRounded (ImTextureRef(ImTextureID(picture)), corner, { corner.x + size, corner.y + size }, { 0.f, 1.f }, { 1.f, 0.f }, IM_COL32_WHITE, round);
            else
            {
                list.AddRectFilled (corner, { corner.x + size, corner.y + size }, ui::color (look.tint, 0.18f), round);
                ui::draw_icon      (list, look.icon, { corner.x + size * 0.18f, corner.y + size * 0.18f }, size * 0.64f, ui::color (look.tint, path.empty () ? 0.45f : 1.f));
            }
        };

        ui::property  (to_label (name).c_str ());
        ImGui::PushID (name);

        draw_picture (current, ImGui::GetCursorScreenPos (), height);

        ImGui::Dummy            ({ height, height });
        ImGui::SameLine         (0.f, ui::em () * 0.3f);
        ImGui::SetNextItemWidth (-FLT_MIN);

        bool changed = false;

        ImGui::SetNextWindowSizeConstraints ({ ui::em () * 16.f, 0.f }, { FLT_MAX, ui::em () * 24.f });

        if (ImGui::BeginCombo ("##choice", current.empty () ? "None" : short_name (current, type).c_str (), ImGuiComboFlags_NoArrowButton | ImGuiComboFlags_HeightLargest))
        {
            // Only one list can be open: one filter and one list of names are enough for all.

            static char                       filter[64];
            static std::vector< std::string > options;

            if (ImGui::IsWindowAppearing ())
            {
                filter[0] = 0;
                ImGui::SetKeyboardFocusHere ();

                // What is loaded, what the engine has inside, and the files that nobody has used yet.
                options = names;

                if (std::string_view(name) == "mesh") options.insert (options.end (), { "cube", "sphere", "capsule", "cylinder", "plane" });
                for (const Asset & asset : list_assets (resources->get_root ())) if (asset.type == type) options.push_back (asset.path);

                std::ranges::sort (options);
                options.erase (std::unique (options.begin (), options.end ()), options.end ());
            }

            ImGui::SetNextItemWidth (-FLT_MIN);
            ui::search ("filter", filter, sizeof(filter), "Search");

            const float row = ui::em () * 2.f;

            const auto offer = [&] (const std::string & path, const char * label)
            {
                ImGui::PushID (path.c_str ());

                const ImVec2 corner = ImGui::GetCursorScreenPos ();

                if (ImGui::Selectable ("##option", path == current, 0, { 0.f, row })) { current = path; changed = true; }

                if (ImGui::IsItemVisible ())
                {
                    draw_picture (path, { corner.x, corner.y + ui::em () * 0.1f }, row - ui::em () * 0.2f);
                    ImGui::GetWindowDrawList ()->AddText ({ corner.x + row + ui::em () * 0.4f, corner.y + (row - ImGui::GetTextLineHeight ()) * 0.5f }, ui::color (ui::theme ().text), label);
                }

                ImGui::PopID ();
            };

            if (!filter[0]) offer ("", "None");

            for (const std::string & path : options)
            {
                if (path.find (filter) != std::string::npos) offer (path, short_name (path, type).c_str ());
            }

            ImGui::EndCombo ();
        }

        if (ImGui::IsItemHovered () && !current.empty ()) ImGui::SetTooltip ("%s", current.c_str ());

        if (const auto asset = accept_asset (type)) { current = asset->path; changed = true; }

        ImGui::PopID ();

        return changed;
    }

    void Ui_Archive::field (const char * name, std::shared_ptr< Mesh > & value)
    {
        if (!resources) return;
        std::string current = value ? resources->name_of (*value) : "";
        if (choose (name, Asset_Type::model, current, resources->mesh_names ())) assign (value, current, [&] (const std::string & path) { return resources->mesh (path); });
    }

    void Ui_Archive::field (const char * name, std::shared_ptr< Material > & value)
    {
        if (!resources) return;
        std::string current = value ? resources->name_of (*value) : "";
        if (choose (name, Asset_Type::material, current, resources->material_names ())) assign (value, current, [&] (const std::string & path) { return resources->material (path); });
    }

    void Ui_Archive::field (const char * name, std::shared_ptr< Model > & value)
    {
        if (!resources) return;
        std::string current = value ? resources->name_of (*value) : "";
        if (choose (name, Asset_Type::model, current, resources->model_names ())) assign (value, current, [&] (const std::string & path) { return resources->model (path); });
    }

    void Ui_Archive::field (const char * name, std::shared_ptr< Sound > & value)
    {
        if (!resources) return;
        std::string current = value ? resources->name_of (*value) : "";
        if (choose (name, Asset_Type::sound, current, resources->sound_names ())) assign (value, current, [&] (const std::string & path) { return resources->sound (path); });
    }

    void Ui_Archive::field (const char * name, std::shared_ptr< Font > & value)
    {
        if (!resources) return;
        std::string current = value ? resources->name_of (*value) : "";
        if (choose (name, Asset_Type::font, current, resources->font_names ())) assign (value, current, [&] (const std::string & path) { return resources->font (path); });
    }

    void Ui_Archive::field (const char * , std::shared_ptr< Shader > & ) {}          // chosen in the material library

    void Ui_Archive::field (const char * name, std::shared_ptr< Texture > & value, Texture_Use use)
    {
        if (!resources) return;
        std::string current = value ? resources->name_of (*value) : "";
        if (choose (name, Asset_Type::texture, current, resources->texture_names (use))) assign (value, current, [&] (const std::string & path) { return resources->texture (path, use); });
    }

    void Ui_Archive::field (const char * name, std::shared_ptr< Animation_Graph > & value)
    {
        if (!resources) return;
        std::string current = value ? resources->name_of (*value) : "";
        if (choose (name, Asset_Type::animation, current, resources->animation_names ())) assign (value, current, [&] (const std::string & path) { return resources->animation (path); });
    }

    void Ui_Archive::entity (const char * name, Entity & value)
    {
        ui::property  (to_label (name).c_str ());
        ImGui::PushID (name);

        if (ImGui::BeginCombo ("##choice", registry.valid (value) ? name_of (registry, value).c_str () : "None", ImGuiComboFlags_NoArrowButton | ImGuiComboFlags_HeightLarge))
        {
            if (ImGui::Selectable ("None", !registry.valid (value))) value = null_entity;

            registry.each ([&] (Entity entity)
            {
                if (registry.has< Scene_Folder >(entity)) return;           // nothing can point at a folder

                ImGui::PushID (int(entity));

                const Look look = look_of (registry, entity);

                if (ui::menu_item (look.icon, look.tint, name_of (registry, entity).c_str (), nullptr, entity == value)) value = entity;

                ImGui::PopID ();
            });

            ImGui::EndCombo ();
        }

        // From the hierarchy.

        if (ImGui::BeginDragDropTarget ())
        {
            if (const ImGuiPayload * payload = ImGui::AcceptDragDropPayload ("entity")) value = *static_cast< const Entity * >(payload->Data);
            ImGui::EndDragDropTarget ();
        }

        ImGui::PopID ();
    }

}
