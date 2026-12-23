// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "ecs/Registry.hpp"
#include "events/Event_Bus.hpp"

#include <string>
#include <vector>

namespace engine
{

    class Resource_Manager;
    class Type_Registry;

    /// Emitted when Scene::load has replaced every entity: handles kept from before are invalid.
    struct Scene_Loaded { };

    /// Saves and loads entities as JSON, using the types of a Type_Registry.
    ///
    /// - A scene file holds every entity except the Transient ones.
    /// - A prefab file has the same format; its first entity is the root of the rest.
    ///   instantiate() adds a copy to the scene.
    ///
    /// Files that cannot be read or are not valid throw std::runtime_error.
    class Scene
    {
        Registry            & registry;
        Event_Bus           & events;
        const Type_Registry & types;
        std::string           path;             // of the last load
        Resource_Manager    * resources;        // null in the unit tests: meshes and materials are skipped

    public:

        Scene (Registry & registry, Event_Bus & events, const Type_Registry & types, Resource_Manager * resources = nullptr);

    public:

        std::string to_text   () const;

        /// Replaces every entity. If the text is not valid JSON, the current ones stay.
        void        from_text (const std::string & text);

        void save (const std::string & path) const;
        void load (const std::string & path);

        /// Loads again the last file that was loaded.
        void reload () { load (path); }

        const std::string & get_path () const { return path; }

        /// For a scene that is saved with another name, or that has no file yet (empty).
        void                set_path (const std::string & new_path) { path = new_path; }

        /// Place of an entity in the file, or -1: a handle that survives saving and loading.
        int    position_of (Entity entity) const;
        Entity entity_at   (int position)  const;

        /// Copies an entity and its children, next to it in the hierarchy. References to
        /// other entities of the scene are kept.
        Entity duplicate   (Entity root);

        /// Saves an entity and its children as a prefab.
        void   save_prefab (Entity root, const std::string & path) const;

        /// Adds a copy of a prefab and returns its root.
        Entity instantiate (const std::string & path);

        /// One field of a component, or the whole component, as it would be in the file:
        /// get_property (player, "Transform.position") is "[0.0,1.0,0.0]".
        std::string get_property (Entity entity, const std::string & path) const;

        /// Changes one field. Vectors are numbers separated by spaces; a rotation can also be three
        /// angles in degrees. Throws if there is no such field or the value is of another kind.
        void        set_property (Entity entity, const std::string & path, const std::string & value);

        /// The first entity with that Name, or null_entity.
        Entity find (const std::string & name) const;

    private:

        std::vector< Entity > branch_of (Entity root) const;
        std::string full_path (const std::string & path) const;
    };

    /// Entities whose Transform has `parent` as its parent.
    std::vector< Entity > children_of    (Registry & registry, Entity parent);

    /// Changes the parent of an entity without moving it in the world (parents with a rotation
    /// and a non-uniform scale are approximated). Does nothing if it would make a loop.
    void                  set_parent     (Registry & registry, Entity child, Entity parent);

    /// Destroys an entity with its children, and theirs. Scripts do not get on_destroy.
    void                  destroy_branch (Registry & registry, Entity root);

}
