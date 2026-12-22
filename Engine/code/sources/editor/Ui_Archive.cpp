// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "editor/Ui_Archive.hpp"

#include "Asset_Drag.hpp"
#include "components/Name.hpp"
#include "core/Log.hpp"
#include "resources/Resource_Manager.hpp"

#include <imgui.h>

#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cstdio>
#include <exception>
#include <optional>

namespace engine
{

    namespace
    {

        /// "walk_speed" to "Walk speed".
        std::string pretty (const char * name)
        {
            std::string text (name);
            std::ranges::replace (text, '_', ' ');
            if (!text.empty () && text[0] >= 'a' && text[0] <= 'z') text[0] = char(text[0] - 'a' + 'A');
            return text;
        }

        /// Faster for large values: a distance of 200 and a friction of 0.5 use the same widget.
        float speed_for (float value) { return std::clamp (std::abs (value) * 0.01f, 0.005f, 1.f); }

        /// Combo with names; true when `current` changed.
        bool choose (const std::string & label, std::string & current, const std::vector< std::string > & names)
        {
            bool changed = false;

            if (ImGui::BeginCombo (label.c_str (), current.empty () ? "(none)" : current.c_str ()))
            {
                for (const std::string & name : names)
                {
                    if (ImGui::Selectable (name.c_str (), name == current)) { current = name; changed = true; }
                }

                ImGui::EndCombo ();
            }

            return changed;
        }

        /// True when an asset of that type is dropped on the last widget.
        bool drop (Asset_Type type, std::string & current)
        {
            const std::optional< Asset > asset = accept_asset (type);

            if (asset) current = asset->path;

            return asset.has_value ();
        }

        /// The file may not be valid: then the old one stays.
        template< typename T, typename Function >
        void assign (std::shared_ptr< T > & value, const Function & load)
        {
            try                                      { value = load (); }
            catch (const std::exception & exception) { log_error ("%s", exception.what ()); }
        }

    }

    void Ui_Archive::field (const char * name, bool  & value) { ImGui::Checkbox  (pretty (name).c_str (), &value); }
    void Ui_Archive::field (const char * name, int   & value) { ImGui::DragInt   (pretty (name).c_str (), &value, 0.1f); }
    void Ui_Archive::field (const char * name, float & value) { ImGui::DragFloat (pretty (name).c_str (), &value, speed_for (value)); }

    void Ui_Archive::field (const char * name, std::string & value)
    {
        char buffer[128];
        std::snprintf (buffer, sizeof(buffer), "%s", value.c_str ());
        if (ImGui::InputText (pretty (name).c_str (), buffer, sizeof(buffer))) value = buffer;
    }

    void Ui_Archive::field (const char * name, glm::vec2 & value) { ImGui::DragFloat2 (pretty (name).c_str (), glm::value_ptr (value), 0.05f); }
    void Ui_Archive::field (const char * name, glm::vec3 & value) { ImGui::DragFloat3 (pretty (name).c_str (), glm::value_ptr (value), 0.05f); }
    void Ui_Archive::color (const char * name, glm::vec3 & value) { ImGui::ColorEdit3 (pretty (name).c_str (), glm::value_ptr (value)); }

    void Ui_Archive::field (const char * name, glm::quat & value)
    {
        glm::vec3 degrees = glm::degrees (glm::eulerAngles (value));

        if (ImGui::DragFloat3 (pretty (name).c_str (), glm::value_ptr (degrees), 0.5f)) value = glm::quat (glm::radians (degrees));
    }

    void Ui_Archive::field (const char * name, std::vector< glm::vec3 > & value)
    {
        if (!ImGui::TreeNodeEx (name, ImGuiTreeNodeFlags_None, "%s (%zu)", pretty (name).c_str (), value.size ())) return;

        for (std::size_t i = 0; i < value.size (); ++i)
        {
            ImGui::PushID (int(i));
            ImGui::DragFloat3 ("##item", glm::value_ptr (value[i]), 0.05f);
            ImGui::SameLine ();
            const bool removed = ImGui::SmallButton ("x");
            ImGui::PopID ();

            if (removed) { value.erase (value.begin () + std::ptrdiff_t(i)); break; }
        }

        if (ImGui::SmallButton ("Add")) value.push_back (value.empty () ? glm::vec3(0.f) : value.back ());

        ImGui::TreePop ();
    }

    void Ui_Archive::field (const char * name, std::shared_ptr< Mesh > & value)
    {
        if (!resources) return;
        std::string current = value ? resources->name_of (*value) : "";
        if (choose (pretty (name), current, resources->mesh_names ()) || drop (Asset_Type::model, current)) assign (value, [&] { return resources->mesh (current); });
    }

    void Ui_Archive::field (const char * name, std::shared_ptr< Material > & value)
    {
        if (!resources) return;
        std::string current = value ? resources->name_of (*value) : "";
        if (choose (pretty (name), current, resources->material_names ()) || drop (Asset_Type::material, current)) assign (value, [&] { return resources->material (current); });
    }

    void Ui_Archive::field (const char * name, std::shared_ptr< Model > & value)
    {
        if (!resources) return;
        std::string current = value ? resources->name_of (*value) : "";
        if (choose (pretty (name), current, resources->model_names ()) || drop (Asset_Type::model, current)) assign (value, [&] { return resources->model (current); });
    }

    void Ui_Archive::field (const char * name, std::shared_ptr< Sound > & value)
    {
        if (!resources) return;
        std::string current = value ? resources->name_of (*value) : "";
        if (choose (pretty (name), current, resources->sound_names ()) || drop (Asset_Type::sound, current)) assign (value, [&] { return resources->sound (current); });
    }

    void Ui_Archive::field (const char * , std::shared_ptr< Shader > & ) {}          // chosen in the material library

    void Ui_Archive::field (const char * name, std::shared_ptr< Texture > & value, Texture_Use use)
    {
        if (!resources) return;
        std::string current = value ? resources->name_of (*value) : "";
        if (choose (pretty (name), current, resources->texture_names (use)) || drop (Asset_Type::texture, current)) assign (value, [&] { return resources->texture (current, use); });
    }

    void Ui_Archive::entity (const char * name, Entity & value)
    {
        const auto label_of = [this] (Entity entity)
        {
            const Name * label = registry.try_get< Name >(entity);
            return (label ? label->value : std::string("Entity")) + "  #" + std::to_string (entity::index_of (entity));
        };

        if (!ImGui::BeginCombo (pretty (name).c_str (), registry.valid (value) ? label_of (value).c_str () : "(none)")) return;

        if (ImGui::Selectable ("(none)", !registry.valid (value))) value = null_entity;

        registry.each ([&] (Entity entity)
        {
            if (registry.has< Name >(entity) && ImGui::Selectable (label_of (entity).c_str (), entity == value)) value = entity;
        });

        ImGui::EndCombo ();
    }

}
