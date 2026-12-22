// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "scene/Type_Registry.hpp"

#include "components.hpp"

#include <algorithm>

namespace engine
{

    // One description per type, used to save, load and edit it. What a system writes every
    // frame (Transform::world, Box_Collider::last_push) is not part of it.

    static void reflect (Archive & archive, Name & name)
    {
        archive.field ("value", name.value);
    }

    static void reflect (Archive & archive, Transform & transform)
    {
        archive.field  ("position", transform.position);
        archive.field  ("rotation", transform.rotation);
        archive.field  ("scale",    transform.scale   );
        archive.entity ("parent",   transform.parent  );
    }

    static void reflect (Archive & archive, Velocity & velocity)
    {
        archive.field ("linear",  velocity.linear );
        archive.field ("angular", velocity.angular);
    }

    static void reflect (Archive & archive, Mesh_Renderer & mesh_renderer)
    {
        archive.field ("mesh",     mesh_renderer.mesh    );
        archive.field ("material", mesh_renderer.material);
        archive.field ("visible",  mesh_renderer.visible );
    }

    static void reflect (Archive & archive, Camera_Component & camera)
    {
        archive.field ("fov_degrees", camera.fov_degrees);
        archive.field ("near_plane",  camera.near_plane );
        archive.field ("far_plane",   camera.far_plane  );
        archive.field ("active",      camera.active     );
    }

    static void reflect (Archive & archive, Light_Component & light)
    {
        archive.color ("color",     light.color    );
        archive.field ("intensity", light.intensity);
        archive.field ("radius",    light.radius   );
    }

    static void reflect (Archive & archive, Directional_Light & light)
    {
        archive.color ("color",     light.color    );
        archive.field ("intensity", light.intensity);
    }

    static void reflect (Archive & archive, Box_Collider & collider)
    {
        archive.field ("half_extents", collider.half_extents);
        archive.field ("offset",       collider.offset      );
        archive.field ("is_trigger",   collider.is_trigger  );
        archive.field ("is_static",    collider.is_static   );
    }

    static void reflect (Archive & archive, Rigid_Body & body)
    {
        archive.field ("mass",         body.mass        );
        archive.field ("friction",     body.friction    );
        archive.field ("restitution",  body.restitution );
        archive.field ("is_kinematic", body.is_kinematic);
    }

    static void reflect (Archive & archive, Animator & animator)
    {
        archive.field ("model",        animator.model       );
        archive.field ("clip",         animator.clip        );
        archive.field ("speed",        animator.speed       );
        archive.field ("fade_seconds", animator.fade_seconds);
    }

    static void reflect (Archive & archive, Audio_Source & source)
    {
        archive.field ("sound",    source.sound   );
        archive.field ("volume",   source.volume  );
        archive.field ("pitch",    source.pitch   );
        archive.field ("in_world", source.in_world);
        archive.field ("radius",   source.radius  );
    }

    static void reflect (Archive & archive, Particle_Emitter & emitter)
    {
        archive.field ("rate",              emitter.rate             );
        archive.field ("burst",             emitter.burst            );
        archive.field ("lifetime",          emitter.lifetime         );
        archive.field ("speed",             emitter.speed            );
        archive.field ("spread",            emitter.spread           );
        archive.field ("radius",            emitter.radius           );
        archive.field ("gravity",           emitter.gravity          );
        archive.field ("drag",              emitter.drag             );
        archive.field ("size_start",        emitter.size_start       );
        archive.field ("size_end",          emitter.size_end         );
        archive.color ("color_start",       emitter.color_start      );
        archive.color ("color_end",         emitter.color_end        );
        archive.field ("opacity",           emitter.opacity          );
        archive.field ("brightness",        emitter.brightness       );
        archive.field ("glow",              emitter.glow             );
        archive.field ("destroy_when_done", emitter.destroy_when_done);
    }

    void reflect (Archive & archive, Material & material)
    {
        archive.field ("shader",    material.shader   );
        archive.field ("albedo",    material.albedo   );
        archive.color ("color",     material.color    );
        archive.field ("uv_tiling", material.uv_tiling);
        archive.field ("metallic",  material.metallic );
        archive.field ("roughness", material.roughness);
        archive.field ("emission",  material.emission );
    }

    void register_engine_types (Type_Registry & types)
    {
        types.component< Name             >("Name");
        types.component< Transform        >("Transform");
        types.component< Velocity         >("Velocity");
        types.component< Mesh_Renderer    >("Mesh_Renderer");
        types.component< Animator         >("Animator");
        types.component< Audio_Source     >("Audio_Source");
        types.component< Particle_Emitter >("Particle_Emitter");
        types.component< Camera_Component >("Camera");
        types.component< Light_Component  >("Light");
        types.component< Directional_Light >("Directional_Light");
        types.component< Box_Collider     >("Box_Collider");
        types.component< Rigid_Body       >("Rigid_Body");
    }

    const Type_Registry::Component_Type * Type_Registry::find_component (const std::string & name) const
    {
        const auto found = std::ranges::find (component_types, name, &Component_Type::name);
        return found != component_types.end () ? &*found : nullptr;
    }

    const Type_Registry::Script_Type * Type_Registry::find_script (const std::string & name) const
    {
        const auto found = std::ranges::find (script_types, name, &Script_Type::name);
        return found != script_types.end () ? &*found : nullptr;
    }

    const Type_Registry::Script_Type * Type_Registry::find_script (const Script & script) const
    {
        const auto found = std::ranges::find (script_types, std::type_index(typeid(script)), &Script_Type::type);
        return found != script_types.end () ? &*found : nullptr;
    }

}
