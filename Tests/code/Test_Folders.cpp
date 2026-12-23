// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Test_Framework.hpp"

#include <components.hpp>
#include <editor/Scene_Folders.hpp>
#include <scene/Scene.hpp>
#include <scene/Type_Registry.hpp>

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include <glm/gtc/quaternion.hpp>

using namespace engine;

namespace
{

    const char * const prefab_path = "test_folder_prefab.json";

    struct Folder_World
    {
        Registry      registry;
        Event_Bus     events;
        Type_Registry types;
        Scene         scene { registry, events, types };

        Folder_World () { register_engine_types (types); }

        Entity named (const std::string & name, Entity parent = null_entity)
        {
            const Entity entity = registry.create ();
            registry.add< Name      >(entity, name);
            registry.add< Transform >(entity).parent = parent;
            return entity;
        }

        Entity folder (const std::string & name, Entity inside = null_entity)
        {
            const Entity entity = registry.create ();
            registry.add< Name         >(entity, name);
            registry.add< Scene_Folder >(entity);
            put_in_folder (registry, entity, inside);
            return entity;
        }

        /// The first with that name, folders too.
        Entity find (const std::string & name) const
        {
            Entity found = null_entity;

            registry.each ([&] (Entity entity)
            {
                const Name * label = registry.try_get< Name >(entity);
                if (found == null_entity && label && label->value == name) found = entity;
            });

            return found;
        }

        void reload () { scene.from_text (scene.to_text ()); }
    };

    bool has_all (const std::vector< Entity > & found, std::vector< Entity > wanted)
    {
        return found.size () == wanted.size () && std::ranges::all_of (wanted, [&] (Entity entity) { return std::ranges::find (found, entity) != found.end (); });
    }

}

TEST (folders_are_saved_with_the_scene)
{
    Folder_World world;

    const Entity level  = world.folder ("Level");
    const Entity lights = world.folder ("Lights", level);
    const Entity lamp   = world.named ("Lamp");

    Scene_Folder & data = world.registry.get< Scene_Folder >(lights);
    data.color  = Folder_Color::teal;
    data.icon   = Folder_Icon::light;
    data.hidden = true;
    data.locked = true;

    put_in_folder (world.registry, lamp, lights);
    world.reload ();

    const Entity read = world.find ("Lights");

    CHECK (world.registry.has< Scene_Folder >(read));
    CHECK (world.registry.get< Scene_Folder >(read).color == Folder_Color::teal);
    CHECK (world.registry.get< Scene_Folder >(read).icon  == Folder_Icon::light);
    CHECK (world.registry.get< Scene_Folder >(read).hidden && world.registry.get< Scene_Folder >(read).locked);
    CHECK (folder_of (world.registry, world.find ("Lamp")) == read);
    CHECK (folder_of (world.registry, read) == world.find ("Level"));
    CHECK (folder_path (world.registry, read) == "Level/Lights");
}

TEST (a_scene_without_folders_loads_as_before)
{
    Folder_World world;
    world.named ("Box");

    const std::string before = world.scene.to_text ();

    CHECK (before.find ("Folder") == std::string::npos);

    world.reload ();

    CHECK (world.scene.to_text () == before);
    CHECK (all_folders (world.registry).empty ());
}

TEST (putting_something_in_a_folder_does_not_move_it)
{
    Folder_World world;

    const Entity folder = world.folder ("Props");
    const Entity group  = world.named ("Group");
    const Entity box    = world.named ("Box", group);

    world.registry.get< Transform >(group).position = { 1.f, 2.f, 3.f };
    world.registry.get< Transform >(group).world    = world.registry.get< Transform >(group).get_local_matrix ();
    world.registry.get< Transform >(box).position   = { 1.f, 0.f, 0.f };
    world.registry.get< Transform >(box).world      = world.registry.get< Transform >(group).world * world.registry.get< Transform >(box).get_local_matrix ();

    CHECK (put_in_folder (world.registry, box, folder));

    const Transform & transform = world.registry.get< Transform >(box);

    CHECK (transform.parent == null_entity);
    CHECK (glm::distance (transform.position, glm::vec3(2.f, 2.f, 3.f)) < 0.001f);

    // Taking it out leaves it where it is too.
    CHECK (put_in_folder (world.registry, box, null_entity));
    CHECK (folder_of (world.registry, box) == null_entity);
    CHECK (glm::distance (world.registry.get< Transform >(box).position, glm::vec3(2.f, 2.f, 3.f)) < 0.001f);
}

TEST (a_folder_cannot_be_inside_itself)
{
    Folder_World world;

    const Entity outer = world.folder ("Outer");
    const Entity inner = world.folder ("Inner", outer);
    const Entity box   = world.named  ("Box");

    CHECK (!put_in_folder (world.registry, outer, outer));
    CHECK (!put_in_folder (world.registry, outer, inner));
    CHECK (!put_in_folder (world.registry, box, box));                  // not a folder
    CHECK (folder_of (world.registry, inner) == outer);
    CHECK (folder_of (world.registry, outer) == null_entity);
}

TEST (what_has_a_parent_goes_with_it_and_not_in_a_folder)
{
    Folder_World world;

    const Entity props  = world.folder ("Props");
    const Entity others = world.folder ("Others");
    const Entity group  = world.named ("Group");
    const Entity box    = world.named ("Box");

    put_in_folder (world.registry, group, props);
    put_in_folder (world.registry, box,   others);
    set_parent    (world.registry, box,   group);

    CHECK (!world.registry.has< In_Folder >(box));
    CHECK (folder_of (world.registry, box) == props);
    CHECK (has_all (objects_in (world.registry, props), { group }));
    CHECK (objects_in (world.registry, others).empty ());
}

TEST (an_element_of_an_interface_stays_in_its_canvas)
{
    Folder_World world;

    const Entity folder = world.folder ("Menus");
    const Entity canvas = world.named ("Canvas");
    const Entity text   = world.named ("Text", canvas);

    world.registry.add< Ui_Canvas  >(canvas);
    world.registry.add< Ui_Element >(text);

    CHECK (!put_in_folder (world.registry, text, folder));
    CHECK (world.registry.get< Transform >(text).parent == canvas);
    CHECK (put_in_folder (world.registry, canvas, folder));
    CHECK (folder_of (world.registry, text) == folder);
}

TEST (a_folder_that_is_removed_leaves_its_content_in_the_one_above)
{
    Folder_World world;

    const Entity level  = world.folder ("Level");
    const Entity props  = world.folder ("Props", level);
    const Entity crates = world.folder ("Crates", props);
    const Entity box    = world.named ("Box");

    put_in_folder (world.registry, box, props);
    remove_folder (world.registry, props, false);

    CHECK (!world.registry.valid (props));
    CHECK (folder_of (world.registry, box)    == level);
    CHECK (folder_of (world.registry, crates) == level);

    remove_folder (world.registry, level, false);

    CHECK (folder_of (world.registry, box) == null_entity);
    CHECK (!world.registry.has< In_Folder >(box));
    CHECK (has_all (folders_in (world.registry, null_entity), { crates }));
}

TEST (a_folder_is_removed_with_everything_inside)
{
    Folder_World world;

    const Entity props  = world.folder ("Props");
    const Entity crates = world.folder ("Crates", props);
    const Entity group  = world.named ("Group");
    const Entity child  = world.named ("Child", group);
    const Entity box    = world.named ("Box");
    const Entity out    = world.named ("Out");

    put_in_folder (world.registry, group, props);
    put_in_folder (world.registry, box,   crates);
    remove_folder (world.registry, props, true);

    CHECK (!world.registry.valid (props) && !world.registry.valid (crates));
    CHECK (!world.registry.valid (group) && !world.registry.valid (child) && !world.registry.valid (box));
    CHECK (world.registry.valid (out));
}

TEST (hiding_a_folder_marks_everything_under_it)
{
    Folder_World world;

    const Entity level  = world.folder ("Level");
    const Entity floors = world.folder ("Floors", level);
    const Entity group  = world.named ("Group");
    const Entity child  = world.named ("Child", group);
    const Entity floor  = world.named ("Floor");
    const Entity out    = world.named ("Out");

    put_in_folder (world.registry, group, level);
    put_in_folder (world.registry, floor, floors);

    world.registry.get< Scene_Folder >(level ).hidden = true;          // inherited by the one inside
    world.registry.get< Scene_Folder >(floors).locked = true;
    mark_folders (world.registry, true);

    for (const Entity entity : { group, child, floor }) CHECK (world.registry.has< Editor_Hidden >(entity));

    CHECK (world.registry.has< Editor_Locked >(floor));
    CHECK (!world.registry.has< Editor_Locked >(group));
    CHECK (!world.registry.has< Editor_Hidden >(out));

    world.registry.get< Scene_Folder >(level).hidden = false;
    mark_folders (world.registry, true);

    CHECK (!world.registry.has< Editor_Hidden >(floor) && !world.registry.has< Editor_Hidden >(child));
    CHECK (world.registry.has< Editor_Locked >(floor));
}

TEST (folder_marks_are_not_saved_and_go_away_when_playing)
{
    Folder_World world;

    const Entity folder = world.folder ("Props");
    const Entity box    = world.named ("Box");

    put_in_folder (world.registry, box, folder);
    world.registry.get< Scene_Folder >(folder).hidden = true;
    world.registry.get< Scene_Folder >(folder).locked = true;

    const std::string before = world.scene.to_text ();

    mark_folders (world.registry, true);

    CHECK (world.scene.to_text () == before);

    mark_folders (world.registry, false);

    CHECK (!world.registry.has< Editor_Hidden >(box) && !world.registry.has< Editor_Locked >(box));
}

TEST (a_copy_stays_in_the_folder_of_the_original)
{
    Folder_World world;

    const Entity folder = world.folder ("Props");
    const Entity box    = world.named ("Box");

    put_in_folder (world.registry, box, folder);

    CHECK (folder_of (world.registry, world.scene.duplicate (box)) == folder);
}

TEST (a_prefab_does_not_keep_the_folder_of_its_object)
{
    Folder_World world;

    const Entity folder = world.folder ("Props");
    const Entity box    = world.named ("Box");

    put_in_folder (world.registry, box, folder);
    world.scene.make_prefab (box, prefab_path);

    const Entity copy = world.scene.instantiate (prefab_path);

    CHECK (folder_of (world.registry, copy) == null_entity);
    CHECK (folder_of (world.registry, box)  == folder);
    CHECK (std::ranges::count (world.scene.differences_of (box), "In_Folder") == 0);

    std::remove (prefab_path);
}

TEST (a_copy_of_a_prefab_keeps_its_folder_when_it_goes_back)
{
    Folder_World world;

    const Entity box = world.named ("Box");
    world.scene.make_prefab (box, prefab_path);

    const Entity folder = world.folder ("Props");

    put_in_folder (world.registry, box, folder);
    world.reload ();

    CHECK (folder_of (world.registry, world.find ("Box")) == world.find ("Props"));

    world.scene.revert_to_prefab (world.find ("Box"));

    CHECK (folder_of (world.registry, world.find ("Box")) == world.find ("Props"));

    std::remove (prefab_path);
}

TEST (a_folder_is_not_found_by_the_name_of_an_object)
{
    Folder_World world;

    world.folder ("Player");

    const Entity player = world.named ("Player");

    CHECK (world.scene.find ("Player") == player);
}

TEST (objects_are_told_apart_by_kind)
{
    Folder_World world;

    const Entity lamp = world.named ("Lamp"), eye = world.named ("Eye"), crate = world.named ("Crate"), panel = world.named ("Panel");

    world.registry.add< Light_Component  >(lamp);
    world.registry.add< Camera_Component >(eye);
    world.registry.add< Box_Collider     >(crate);
    world.registry.add< Ui_Element       >(panel);

    const Entity all[] = { lamp, eye, crate, panel };

    for (std::size_t kind = 0; kind < std::size_t(Object_Kind::count); ++kind)
    {
        for (std::size_t i = 0; i < 4; ++i) CHECK (is_of_kind (world.registry, all[i], Object_Kind(kind)) == (i == kind));
    }
}
