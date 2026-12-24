// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Look.hpp"

#include "components.hpp"

#include <cstdint>
#include <iterator>
#include <utility>

namespace engine
{

    namespace
    {

        const std::pair< std::string_view, Look > component_looks[]
        {
            { "Name",              { Icon::tag,       Tint::yellow } },
            { "Transform",         { Icon::axes,      Tint::orange } },
            { "Velocity",          { Icon::velocity,  Tint::teal   } },
            { "Mesh_Renderer",     { Icon::cube,      Tint::blue   } },
            { "Animator",          { Icon::animation, Tint::pink   } },
            { "Audio_Source",      { Icon::sound,     Tint::teal   } },
            { "Particle_Emitter",  { Icon::particles, Tint::pink   } },
            { "Camera",            { Icon::camera,    Tint::violet } },
            { "Light",             { Icon::light,     Tint::yellow } },
            { "Directional_Light", { Icon::sun,       Tint::orange } },
            { "Environment",       { Icon::world,     Tint::teal   } },
            { "Box_Collider",      { Icon::collider,  Tint::green  } },
            { "Shape_Collider",    { Icon::collider,  Tint::teal   } },
            { "Character",         { Icon::person,    Tint::orange } },
            { "Joint",             { Icon::link,      Tint::violet } },
            { "Rigid_Body",        { Icon::body,      Tint::red    } },
            { "Ui_Canvas",         { Icon::layout,    Tint::violet } },
            { "Ui_Element",        { Icon::expand,    Tint::orange } },
            { "Ui_Image",          { Icon::texture,   Tint::green  } },
            { "Ui_Text",           { Icon::text,      Tint::yellow } },
            { "Ui_Bar",            { Icon::bar,       Tint::teal   } },
            { "Ui_Button",         { Icon::button,    Tint::pink   } },
            { "Ui_List",           { Icon::list,      Tint::blue   } },
            { "Ui_Follow",         { Icon::target,    Tint::red    } },
        };

    }

    Look look_of_component (std::string_view type)
    {
        for (const auto & [name, look] : component_looks) if (name == type) return look;

        return { Icon::inspector, look_of_script (type).tint };
    }

    Look look_of_script (std::string_view type)
    {
        std::uint32_t hash = 2166136261u;
        for (const char c : type) hash = (hash ^ std::uint8_t(c)) * 16777619u;

        return { Icon::script, Tint(hash % tint_count) };
    }

    Look look_of (const Scene_Folder & folder)
    {
        // Same order as Folder_Icon.
        static constexpr Icon icons[] =
        {
            Icon::folder, Icon::tag, Icon::cube, Icon::light, Icon::camera, Icon::body,
            Icon::person, Icon::layout, Icon::sound, Icon::particles, Icon::script, Icon::world,
        };

        static_assert(std::size(icons) == std::size_t(Folder_Icon::globe) + 1);
        static_assert(tint_count == std::size_t(Folder_Color::pink) + 1);

        return { icons[std::size_t(folder.icon) % std::size(icons)], Tint(int(folder.color)) };
    }

    Look look_of (const Registry & registry, Entity entity)
    {
        if (const Scene_Folder * folder = registry.try_get< Scene_Folder >(entity)) return look_of (*folder);

        if (registry.has< Environment_Component >(entity)) return look_of_component ("Environment");
        if (registry.has< Ui_Canvas             >(entity)) return look_of_component ("Ui_Canvas");
        if (registry.has< Ui_Button             >(entity)) return look_of_component ("Ui_Button");
        if (registry.has< Ui_Bar                >(entity)) return look_of_component ("Ui_Bar");
        if (registry.has< Ui_List               >(entity)) return look_of_component ("Ui_List");
        if (registry.has< Ui_Text               >(entity)) return look_of_component ("Ui_Text");
        if (registry.has< Ui_Image              >(entity)) return look_of_component ("Ui_Image");
        if (registry.has< Ui_Element            >(entity)) return look_of_component ("Ui_Element");
        if (registry.has< Directional_Light     >(entity)) return look_of_component ("Directional_Light");
        if (registry.has< Camera_Component      >(entity)) return look_of_component ("Camera");
        if (registry.has< Particle_Emitter      >(entity)) return look_of_component ("Particle_Emitter");
        if (registry.has< Light_Component       >(entity)) return look_of_component ("Light");
        if (registry.has< Audio_Source          >(entity)) return look_of_component ("Audio_Source");
        if (registry.has< Prefab_Instance       >(entity)) return look_of (Asset_Type::prefab);
        if (registry.has< Animator              >(entity)) return look_of_component ("Animator");
        if (registry.has< Character             >(entity)) return look_of_component ("Character");
        if (registry.has< Rigid_Body            >(entity)) return look_of_component ("Rigid_Body");
        if (registry.has< Mesh_Renderer         >(entity)) return look_of_component ("Mesh_Renderer");
        if (registry.has< Script_Component      >(entity)) return { Icon::script,   Tint::violet };
        if (registry.has< Box_Collider          >(entity)) return look_of_component ("Box_Collider");
        if (registry.has< Shape_Collider        >(entity)) return look_of_component ("Shape_Collider");

        return { Icon::empty, Tint::violet };
    }

    Look look_of (Asset_Type type)
    {
        switch (type)
        {
            case Asset_Type::texture:  return { Icon::texture,  Tint::green  };
            case Asset_Type::model:    return { Icon::cube,     Tint::blue   };
            case Asset_Type::material: return { Icon::material, Tint::pink   };
            case Asset_Type::prefab:   return { Icon::prefab,   Tint::teal   };
            case Asset_Type::scene:    return { Icon::scene,    Tint::orange };
            case Asset_Type::sound:    return { Icon::sound,    Tint::yellow };
            case Asset_Type::shader:   return { Icon::shader,   Tint::violet };
            case Asset_Type::font:     return { Icon::text,     Tint::yellow };
            case Asset_Type::script:   return { Icon::script,   Tint::red    };
            case Asset_Type::animation: return { Icon::animation, Tint::pink };
            case Asset_Type::other:    break;
        }

        return { Icon::assets, Tint::orange };
    }

    std::string to_label (std::string_view name)
    {
        // The prefix is for the code: an Ui_Image is an image.
        if (name.starts_with ("Ui_")) name.remove_prefix (3);

        std::string text (name);

        for (std::size_t i = 0; i < text.size (); ++i)
        {
            char & c = text[i];

            if (c == '_') c = ' ';
            else if (i == 0 && c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
            else if (i > 0 && text[i - 1] == ' ' && c >= 'A' && c <= 'Z' && !(i + 1 < text.size () && text[i + 1] >= 'A' && text[i + 1] <= 'Z')) c = char(c - 'A' + 'a');
        }

        return text;
    }

    std::string name_of (const Registry & registry, Entity entity)
    {
        const Name * name = registry.try_get< Name >(entity);

        return name && !name->value.empty () ? name->value : "Entity " + std::to_string (entity::index_of (entity));
    }

}
