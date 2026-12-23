// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "ecs/Registry.hpp"

#include <string>
#include <vector>

/// What the folders of the hierarchy do, without anything of the window.
namespace engine
{

    /// The folder of the root it belongs to, or null_entity. A folder that no longer exists does not count.
    Entity folder_of (const Registry & registry, Entity entity);

    /// Every folder, in the order in which they are saved.
    std::vector< Entity > all_folders (const Registry & registry);

    /// "Level/Lights": its name after the ones of the folders above.
    std::string folder_path (const Registry & registry, Entity folder);

    /// The objects of a folder and of the ones inside it. Only roots: their children go with them.
    std::vector< Entity > objects_in (const Registry & registry, Entity folder);

    /// The ones directly inside, by name. null_entity: the first level.
    std::vector< Entity > folders_in (const Registry & registry, Entity folder);

    /// Without moving it in the world. null_entity takes it out. False, and nothing changes, if a folder would be
    /// inside itself, or if it is an element of an interface: its canvas is what can be in a folder.
    bool put_in_folder (Registry & registry, Entity entity, Entity folder);

    /// Without the content, what is inside goes to the folder above.
    void remove_folder (Registry & registry, Entity folder, bool with_content);

    /// Gives and takes Editor_Hidden and Editor_Locked. With `editing` false, takes all of them.
    void mark_folders (Registry & registry, bool editing);

    enum class Object_Kind { light, camera, physics, ui, count };          // not "interface": it is a macro of Windows

    bool is_of_kind (const Registry & registry, Entity entity, Object_Kind kind);

}
