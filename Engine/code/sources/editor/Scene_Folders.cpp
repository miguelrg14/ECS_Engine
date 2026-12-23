// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "editor/Scene_Folders.hpp"

#include "components.hpp"
#include "scene/Scene.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <tuple>
#include <unordered_map>

namespace engine
{

    namespace
    {

        constexpr int deepest = 64;                 // a broken file cannot make a loop that does not end

        /// The folder that is written in it, if it still exists.
        Entity folder_above (const Registry & registry, Entity entity)
        {
            const In_Folder * in = registry.try_get< In_Folder >(entity);

            return in && registry.has< Scene_Folder >(in->folder) ? in->folder : null_entity;
        }

        Entity root_of (const Registry & registry, Entity entity)
        {
            for (int depth = 0; depth < deepest; ++depth)
            {
                const Transform * transform = registry.try_get< Transform >(entity);

                if (!transform || transform->parent == entity || !registry.valid (transform->parent)) break;

                entity = transform->parent;
            }

            return entity;
        }

        bool is_inside (const Registry & registry, Entity entity, Entity folder)
        {
            for (int depth = 0; depth < deepest && entity != null_entity; ++depth)
            {
                entity = folder_above (registry, entity);

                if (entity == folder) return true;
            }

            return false;
        }

        std::string lower (std::string text)
        {
            for (char & letter : text) letter = char(std::tolower (std::uint8_t(letter)));

            return text;
        }

        std::string name_or_empty (const Registry & registry, Entity entity)
        {
            const Name * name = registry.try_get< Name >(entity);

            return name ? name->value : std::string{};
        }

        /// Adds or takes a tag so that the entities with it are the ones of the list.
        template< typename Tag >
        void leave_tagged (Registry & registry, const std::vector< Entity > & wanted)
        {
            std::vector< bool > is_wanted (registry.slot_count (), false);

            for (const Entity entity : wanted) is_wanted[entity::index_of (entity)] = true;

            // Not while its own view is walked.
            std::vector< Entity > left;

            registry.view< Tag >().each ([&] (Entity entity, const Tag & ) { if (!is_wanted[entity::index_of (entity)]) left.push_back (entity); });

            for (const Entity entity : left) registry.remove< Tag >(entity);

            for (const Entity entity : wanted) if (!registry.has< Tag >(entity)) registry.add< Tag >(entity);
        }

    }

    Entity folder_of (const Registry & registry, Entity entity)
    {
        return folder_above (registry, root_of (registry, entity));
    }

    std::vector< Entity > all_folders (const Registry & registry)
    {
        std::vector< Entity > folders;

        registry.each ([&] (Entity entity) { if (registry.has< Scene_Folder >(entity)) folders.push_back (entity); });

        return folders;
    }

    std::string folder_path (const Registry & registry, Entity folder)
    {
        std::string path = name_or_empty (registry, folder);

        for (int depth = 0; depth < deepest && (folder = folder_above (registry, folder)) != null_entity; ++depth)
        {
            path = name_or_empty (registry, folder) + '/' + path;
        }

        return path;
    }

    std::vector< Entity > objects_in (const Registry & registry, Entity folder)
    {
        std::vector< Entity > objects;

        registry.each ([&] (Entity entity)
        {
            if (registry.has< In_Folder >(entity) && !registry.has< Scene_Folder >(entity) && root_of (registry, entity) == entity && is_inside (registry, entity, folder))
            {
                objects.push_back (entity);
            }
        });

        return objects;
    }

    std::vector< Entity > folders_in (const Registry & registry, Entity folder)
    {
        std::vector< Entity > folders = all_folders (registry);

        std::erase_if (folders, [&] (Entity entity) { return folder_above (registry, entity) != folder; });

        std::ranges::stable_sort (folders, {}, [&] (Entity entity) { return lower (name_or_empty (registry, entity)); });

        return folders;
    }

    bool put_in_folder (Registry & registry, Entity entity, Entity folder)
    {
        if (!registry.valid (entity) || registry.has< Ui_Element >(entity)) return false;

        if (folder != null_entity)
        {
            if (!registry.has< Scene_Folder >(folder) || folder == entity || is_inside (registry, folder, entity)) return false;
        }

        // It keeps its place in the world, and a part of a prefab that goes out stops being one.
        if (const Transform * transform = registry.try_get< Transform >(entity); transform && registry.valid (transform->parent))
        {
            set_parent (registry, entity, null_entity);
        }

        if      (folder == null_entity)               { if (registry.has< In_Folder >(entity)) registry.remove< In_Folder >(entity); }
        else if (registry.has< In_Folder >(entity))     registry.get< In_Folder >(entity).folder = folder;
        else                                            registry.add< In_Folder >(entity, folder);

        return true;
    }

    void remove_folder (Registry & registry, Entity folder, bool with_content)
    {
        if (!registry.has< Scene_Folder >(folder)) return;

        if (with_content)
        {
            for (const Entity object : objects_in (registry, folder)) if (registry.valid (object)) destroy_branch (registry, object);

            std::vector< Entity > inside = all_folders (registry);
            std::erase_if (inside, [&] (Entity entity) { return !is_inside (registry, entity, folder); });

            for (const Entity entity : inside) registry.destroy (entity);
        }
        else
        {
            const Entity above = folder_above (registry, folder);

            std::vector< Entity > inside;
            registry.view< In_Folder >().each ([&] (Entity entity, const In_Folder & in) { if (in.folder == folder) inside.push_back (entity); });

            for (const Entity entity : inside)
            {
                if (above == null_entity) registry.remove< In_Folder >(entity);
                else                      registry.get< In_Folder >(entity).folder = above;
            }
        }

        registry.destroy (folder);
    }

    void mark_folders (Registry & registry, bool editing)
    {
        constexpr unsigned hidden = 1, locked = 2;

        bool any = false;

        if (editing) registry.view< Scene_Folder >().each ([&] (const Scene_Folder & folder) { any |= folder.hidden || folder.locked; });

        if (!any)
        {
            // Nothing to mark: only take what is left of before.
            registry.view< Editor_Hidden >().each ([&] (const Editor_Hidden & ) { any = true; });
            registry.view< Editor_Locked >().each ([&] (const Editor_Locked & ) { any = true; });

            if (!any) return;
        }

        std::unordered_map< Entity, unsigned > states;          // of each folder, with what comes from the ones above

        const auto state_of = [&] (Entity folder)
        {
            if (const auto found = states.find (folder); found != states.end ()) return found->second;

            unsigned state = 0;
            Entity   above = folder;

            for (int depth = 0; depth < deepest && above != null_entity; ++depth, above = folder_above (registry, above))
            {
                const Scene_Folder & data = registry.get< Scene_Folder >(above);

                state |= (data.hidden ? hidden : 0u) | (data.locked ? locked : 0u);
            }

            return states.emplace (folder, state).first->second;
        };

        std::vector< Entity > to_hide, to_lock;

        // One pass: looking for the children of each object would take too long in a big scene.
        if (editing) registry.view< Transform >().each ([&] (Entity entity, const Transform & )
        {
            const Entity folder = folder_of (registry, entity);

            if (folder == null_entity) return;

            const unsigned state = state_of (folder);

            if (state & hidden) to_hide.push_back (entity);
            if (state & locked) to_lock.push_back (entity);
        });

        leave_tagged< Editor_Hidden >(registry, to_hide);
        leave_tagged< Editor_Locked >(registry, to_lock);
    }

    bool is_of_kind (const Registry & registry, Entity entity, Object_Kind kind)
    {
        switch (kind)
        {
            case Object_Kind::light:   return registry.has< Light_Component  >(entity) || registry.has< Directional_Light >(entity);
            case Object_Kind::camera:  return registry.has< Camera_Component >(entity);
            case Object_Kind::physics: return registry.has< Rigid_Body >(entity) || registry.has< Box_Collider >(entity) || registry.has< Shape_Collider >(entity)
                                           || registry.has< Character  >(entity) || registry.has< Joint >(entity);
            case Object_Kind::ui:      return registry.has< Ui_Canvas >(entity) || registry.has< Ui_Element >(entity);
            case Object_Kind::count:   break;
        }

        return false;
    }

}
