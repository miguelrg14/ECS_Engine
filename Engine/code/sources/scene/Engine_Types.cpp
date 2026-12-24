// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "scene/Type_Registry.hpp"

#include "../scripting/Kept_Script.hpp"

#include "components.hpp"
#include "events/Animation_Events.hpp"
#include "events/Collision_Events.hpp"
#include "events/Ui_Events.hpp"
#include "renderer/Material.hpp"

#include <algorithm>

namespace engine
{

    // One description per type, used to save, load and edit it. What a system writes every
    // frame (Transform::world, Box_Collider::last_push) is not part of it.

    static void reflect (Archive & archive, Scene_Folder & folder)
    {
        choose (archive, "color", folder.color, { "red", "orange", "yellow", "green", "teal", "blue", "violet", "pink" });
        choose (archive, "icon",  folder.icon,  { "folder", "tag", "cube", "light", "camera", "body", "person", "layout", "sound", "particles", "script", "globe" });

        archive.field ("hidden", folder.hidden);
        archive.field ("locked", folder.locked);
    }

    static void reflect (Archive & archive, In_Folder & in)
    {
        archive.entity ("folder", in.folder);
    }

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
        archive.field ("layer",        collider.layer       );
    }

    static void reflect (Archive & archive, Shape_Collider & collider)
    {
        choose (archive, "shape", collider.shape, { "sphere", "capsule", "cylinder", "hull", "mesh" });
        archive.field ("radius",     collider.radius    );
        archive.field ("height",     collider.height    );
        archive.field ("offset",     collider.offset    );
        archive.field ("mesh",       collider.mesh      );
        archive.field ("is_trigger", collider.is_trigger);
        archive.field ("layer",      collider.layer     );
    }

    static void reflect (Archive & archive, Character & character)
    {
        archive.field ("radius",      character.radius     );
        archive.field ("height",      character.height     );
        archive.field ("step_height", character.step_height);
        archive.field ("max_slope",   character.max_slope  );
        archive.field ("gravity",     character.gravity    );
        archive.field ("push_force",  character.push_force );
        archive.field ("layer",       character.layer      );
    }

    static void reflect (Archive & archive, Joint & joint)
    {
        choose (archive, "type", joint.type, { "fixed", "ball", "hinge", "slider", "spring" });
        archive.entity ("other",      joint.other      );
        archive.field ("anchor",      joint.anchor     );
        archive.field ("axis",        joint.axis       );
        archive.field ("has_limits",  joint.has_limits );
        archive.field ("min",         joint.min        );
        archive.field ("max",         joint.max        );
        archive.field ("motor_speed", joint.motor_speed);
        archive.field ("motor_force", joint.motor_force);
        archive.field ("stiffness",   joint.stiffness  );
        archive.field ("damping",     joint.damping    );
        archive.field ("break_force", joint.break_force);
        archive.field ("collide",     joint.collide    );
    }

    static void reflect (Archive & archive, Rigid_Body & body)
    {
        archive.field ("mass",         body.mass        );
        archive.field ("friction",     body.friction    );
        archive.field ("restitution",  body.restitution );
        archive.field ("is_kinematic", body.is_kinematic);
        archive.field ("damping",      body.damping     );
        archive.field ("is_upright",   body.is_upright  );
        archive.field ("is_fast",      body.is_fast     );
    }

    static void reflect (Archive & archive, Animator & animator)
    {
        archive.field ("model",        animator.model       );
        archive.field ("graph",        animator.graph       );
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
        archive.field ("size",              emitter.size             );
        archive.field ("color",             emitter.color            );
        archive.field ("opacity",           emitter.opacity          );
        archive.field ("brightness",        emitter.brightness       );
        archive.field ("glow",              emitter.glow             );
        archive.field ("destroy_when_done", emitter.destroy_when_done);

        // Files from before there were curves have a first and a last value. Both are asked for: a copy of
        // a prefab may have changed only one, and keeps the other.

        float size_start = emitter.size.get_keys ().front ().value;
        float size_end   = emitter.size.get_keys ().back  ().value;

        const bool had_size_start = archive.old_field ("size_start", size_start);
        const bool had_size_end   = archive.old_field ("size_end",   size_end  );

        if (had_size_start || had_size_end) emitter.size.set_ends (size_start, size_end);

        glm::vec3 color_start = emitter.color.get_colors ().front ().color;
        glm::vec3 color_end   = emitter.color.get_colors ().back  ().color;

        const bool had_color_start = archive.old_field ("color_start", color_start);
        const bool had_color_end   = archive.old_field ("color_end",   color_end  );

        if (had_color_start || had_color_end) emitter.color.set_end_colors (color_start, color_end);
    }

    static void reflect (Archive & archive, Environment_Component & component)
    {
        auto & [environment, fog, clear_color] = component;

        archive.field ("physical_sky",       environment.physical_sky      );
        archive.field ("sky_brightness",     environment.sky_brightness    );
        archive.color ("sky_color",          environment.sky_color         );
        archive.color ("ground_color",       environment.ground_color      );
        archive.field ("ambient",            environment.ambient           );
        archive.field ("exposure",           environment.exposure          );
        archive.field ("bloom",              environment.bloom             );
        archive.field ("shadows",            environment.shadows           );
        archive.field ("shadow_distance",    environment.shadow_distance   );
        archive.field ("occlusion",          environment.occlusion         );
        archive.field ("occlusion_radius",   environment.occlusion_radius  );
        archive.field ("occlusion_strength", environment.occlusion_strength);
        archive.field ("fog",                fog.enabled                   );
        archive.field ("fog_start",          fog.start                     );
        archive.field ("fog_end",            fog.end                       );
        archive.color ("fog_color",          fog.color                     );
        archive.color ("clear_color",        clear_color                   );
    }

    static void reflect (Archive & archive, Ui_Canvas & canvas)
    {
        archive.field ("reference", canvas.reference);
        archive.field ("order",     canvas.order    );
        archive.field ("visible",   canvas.visible  );
        archive.field ("menu",      canvas.menu     );
    }

    static void reflect (Archive & archive, Ui_Element & element)
    {
        archive.field ("anchor_min", element.anchor_min);
        archive.field ("anchor_max", element.anchor_max);
        archive.field ("pivot",      element.pivot     );
        archive.field ("position",   element.position  );
        archive.field ("size",       element.size      );
        archive.field ("opacity",    element.opacity   );
        archive.field ("order",      element.order     );
        archive.field ("visible",    element.visible   );
    }

    static void reflect (Archive & archive, Ui_Image & image)
    {
        archive.field ("texture",      image.texture, Texture_Use::color);
        archive.color ("color",        image.color       );
        archive.field ("gradient",     image.gradient    );
        archive.color ("color_end",    image.color_end   );
        archive.field ("opacity",      image.opacity     );
        archive.field ("rounding",     image.rounding    );
        archive.field ("border",       image.border      );
        archive.color ("border_color", image.border_color);
        archive.field ("keep_aspect",  image.keep_aspect );
        archive.field ("slice",        image.slice       );
    }

    static void reflect (Archive & archive, Ui_Text & text)
    {
        archive.field ("text",          text.text         );
        archive.field ("font",          text.font         );
        archive.field ("size",          text.size         );
        archive.color ("color",         text.color        );
        archive.field ("alignment",     text.alignment    );
        archive.field ("wrap",          text.wrap         );
        archive.field ("outline",       text.outline      );
        archive.color ("outline_color", text.outline_color);
    }

    static void reflect (Archive & archive, Ui_Bar & bar)
    {
        archive.field ("value",     bar.value    );
        archive.color ("color",     bar.color    );
        archive.color ("color_end", bar.color_end);
        archive.field ("padding",   bar.padding  );
        archive.field ("rounding",  bar.rounding );
        archive.field ("vertical",  bar.vertical );
    }

    static void reflect (Archive & archive, Ui_Button & button)
    {
        archive.field ("action",  button.action );
        archive.field ("sound",   button.sound  );
        archive.field ("enabled", button.enabled);
    }

    static void reflect (Archive & archive, Ui_List & list)
    {
        archive.field ("vertical", list.vertical);
        archive.field ("stretch",  list.stretch );
        archive.field ("fit",      list.fit     );
        archive.field ("spacing",  list.spacing );
        archive.field ("padding",  list.padding );
    }

    static void reflect (Archive & archive, Ui_Follow & follow)
    {
        archive.entity ("target", follow.target);
        archive.field  ("offset", follow.offset);
    }

    void reflect (Archive & archive, Material & material)
    {
        archive.field ("shader",          material.shader         );
        archive.field ("albedo",          material.albedo,       Texture_Use::color   );
        archive.field ("normal_map",      material.normal_map,   Texture_Use::normal  );
        archive.field ("surface_map",     material.surface_map,  Texture_Use::surface );
        archive.field ("emission_map",    material.emission_map, Texture_Use::emission);
        archive.color ("color",           material.color          );
        archive.field ("uv_tiling",       material.uv_tiling      );
        archive.field ("normal_strength", material.normal_strength);
        archive.field ("metallic",        material.metallic       );
        archive.field ("roughness",       material.roughness      );
        archive.field ("emission",        material.emission       );
    }

    // What the components have that is not saved, but that scripts need.

    static void reflect_state (Archive & archive, Character & character)
    {
        archive.field  ("velocity",      character.velocity);
        archive.field  ("is_grounded",   character.is_grounded);
        archive.field  ("ground_normal", character.ground_normal);
        archive.entity ("ground",        character.ground);
        archive.field  ("landing_speed", character.landing_speed);
    }

    // The events of the engine.

    static void reflect (Archive & archive, Trigger_Enter & event)
    {
        archive.entity ("trigger", event.trigger);
        archive.entity ("other",   event.other);
    }

    static void reflect (Archive & archive, Trigger_Exit & event)
    {
        archive.entity ("trigger", event.trigger);
        archive.entity ("other",   event.other);
    }

    static void reflect (Archive & archive, Collision_Enter & event)
    {
        archive.entity ("a",            event.a);
        archive.entity ("b",            event.b);
        archive.field  ("normal",       event.normal);
        archive.field  ("impact_speed", event.impact_speed);
    }

    static void reflect (Archive & archive, Joint_Broken & event)
    {
        archive.entity ("entity", event.entity);
        archive.entity ("other",  event.other);
    }

    static void reflect (Archive & archive, Ui_Clicked & event)
    {
        archive.entity ("button", event.button);
        archive.field  ("action", event.action);
    }

    static void reflect (Archive & archive, Ui_Changed & event)
    {
        archive.entity ("bar",   event.bar);
        archive.field  ("value", event.value);
    }

    static void reflect (Archive & archive, Animation_Event & event)
    {
        archive.entity ("entity", event.entity);
        archive.field  ("name",   event.name);
        archive.field  ("state",  event.state);
    }

    void register_engine_types (Type_Registry & types)
    {
        types.event< Trigger_Enter   > ("trigger_enter");
        types.event< Trigger_Exit    > ("trigger_exit");
        types.event< Collision_Enter > ("collision_enter");
        types.event< Joint_Broken    > ("joint_broken");
        types.event< Ui_Clicked      > ("ui_clicked");
        types.event< Ui_Changed      > ("ui_changed");
        types.event< Animation_Event > ("animation_event");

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
        types.component< Environment_Component >("Environment");
        types.component< Box_Collider     >("Box_Collider");
        types.component< Shape_Collider   >("Shape_Collider");
        types.component< Rigid_Body       >("Rigid_Body");
        types.component< Joint            >("Joint");
        types.component< Character        >("Character");
        types.component< Ui_Canvas        >("Ui_Canvas");
        types.component< Ui_Element       >("Ui_Element");
        types.component< Ui_Image         >("Ui_Image");
        types.component< Ui_Text          >("Ui_Text");
        types.component< Ui_Bar           >("Ui_Bar");
        types.component< Ui_Button        >("Ui_Button");
        types.component< Ui_List          >("Ui_List");
        types.component< Ui_Follow        >("Ui_Follow");

        // The hierarchy shows them in its own way.
        types.component< Scene_Folder     >("Scene_Folder", false);
        types.component< In_Folder        >("In_Folder",    false);

        types.with_state< Character > ("Character", reflect_state);
    }

    const Type_Registry::Event_Type * Type_Registry::find_event (const std::string & name) const
    {
        const auto found = std::ranges::find (event_types, name, &Event_Type::name);
        return found != event_types.end () ? &*found : nullptr;
    }

    const Type_Registry::Component_Type * Type_Registry::find_component (const std::string & name) const
    {
        const auto found = std::ranges::find (component_types, name, &Component_Type::name);
        return found != component_types.end () ? &*found : nullptr;
    }

    void Type_Registry::set_script_files (std::string extension, std::function< std::unique_ptr< Script > (const std::string &) > make,
                                          std::function< void (Script &, Archive &) > visit, std::function< std::string (const std::string &) > find)
    {
        script_files = { std::move(extension), std::move(make), std::move(visit), std::move(find) };
        file_types.clear ();
    }

    const Type_Registry::Script_Type & Type_Registry::file_script (const std::string & file) const
    {
        if (const auto found = file_types.find (file); found != file_types.end ()) return found->second;

        return file_types.emplace (file, Script_Type
        {
            file, typeid(Script),
            [make = script_files.make, file] () { return make (file); },
            script_files.visit
        })
        .first->second;
    }

    const Type_Registry::Script_Type & Type_Registry::kept_script (const std::string & name) const
    {
        if (const auto found = kept_types.find (name); found != kept_types.end ()) return found->second;

        return kept_types.emplace (name, Script_Type
        {
            name, typeid(Kept_Script),
            [name] () -> std::unique_ptr< Script > { return std::make_unique< Kept_Script >(name); },
            [] (Script & script, Archive & archive) { archive.keep (static_cast< Kept_Script & >(script).fields); }
        })
        .first->second;
    }

    const Type_Registry::Script_Type * Type_Registry::find_script (const std::string & name) const
    {
        const auto found = std::ranges::find (script_types, name, &Script_Type::name);

        if (found != script_types.end ()) return &*found;

        if (script_files.extension.empty () || !name.ends_with (script_files.extension)) return nullptr;

        return &file_script (script_files.find ? script_files.find (name) : name);
    }

    const Type_Registry::Script_Type * Type_Registry::find_script (const Script & script) const
    {
        if (const auto * kept = dynamic_cast< const Kept_Script * >(&script)) return &kept_script (kept->name);

        // All the files are of one class of C++: the file says which one it is.
        if (const std::string & file = script.get_file (); !file.empty ())
        {
            return script_files.extension.empty () ? nullptr : &file_script (file);
        }

        const auto found = std::ranges::find (script_types, std::type_index(typeid(script)), &Script_Type::type);
        return found != script_types.end () ? &*found : nullptr;
    }

}
