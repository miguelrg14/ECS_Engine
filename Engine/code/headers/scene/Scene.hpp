// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "ecs/Registry.hpp"
#include "events/Event_Bus.hpp"

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace engine
{

    class Resource_Manager;
    class Type_Registry;

    struct Prefab_Base;
    struct Prefab_Files;
    struct Scene_Context;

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

        /// The prefabs as their files say, to know what each copy has of its own.
        std::unique_ptr< std::unordered_map< std::string, std::shared_ptr< const Prefab_Base > > > bases;
        std::unique_ptr< Prefab_Files > files;             // what has been read of them

    public:

        Scene (Registry & registry, Event_Bus & events, const Type_Registry & types, Resource_Manager * resources = nullptr);
       ~Scene ();

    public:

        std::string to_text   () const;

        /// Replaces every entity. If the text is not valid JSON, the current ones stay.
        void        from_text (const std::string & text);

        void save (const std::string & path) const;
        void load (const std::string & path);

        /// Loads again the last file that was loaded.
        void reload () { load (path); }

        /// Reads the prefabs again the next time: the scripts have other fields now.
        void forget_prefabs () { bases->clear (); }

        const std::string & get_path () const { return path; }

        /// For a scene that is saved with another name, or that has no file yet (empty).
        void                set_path (const std::string & new_path) { path = new_path; }

        /// Place of an entity in the file, or an empty text: a handle that survives saving and loading.
        /// "12" is the entity 12; "12/3", the part 3 of the prefab whose copy is there.
        std::string address_of (Entity entity) const;
        Entity      entity_at  (const std::string & address) const;

        std::vector< std::string > addresses_of (const std::vector< Entity > & entities) const;

        /// Without the ones that are not there.
        std::vector< Entity >      entities_at  (const std::vector< std::string > & addresses) const;

        /// Copies an entity and its children, next to it in the hierarchy. References to
        /// other entities of the scene are kept.
        Entity duplicate   (Entity root);

        /// Saves an entity and its children as a prefab, and turns them into a copy of it. With the path of
        /// the prefab it is a copy of, its changes go to the prefab, and the other copies receive them
        /// where they have none of their own. That loads the scene again and returns true: every entity is
        /// another one, with the same address.
        bool   make_prefab      (Entity root, const std::string & path);

        /// The copy goes back to what the prefab says, except for its place and its name. Loads the scene again.
        void   revert_to_prefab (Entity instance);

        /// The copy becomes normal entities. The prefabs that it has inside go on being copies.
        void   unpack           (Entity instance);

        /// Components in which an entity of a copy is not like the prefab. "Scripts" is one of them.
        std::vector< std::string > differences_of (Entity entity) const;

        /// Brings back one component from the prefab.
        void   revert_component (Entity entity, const std::string & type);

        /// Saves an entity and its children as a prefab. They stay as they are.
        void   save_prefab (Entity root, const std::string & path) const;

        /// Adds a copy of a prefab and returns its root.
        Entity instantiate (const std::string & path);

        /// One field of a component, or the whole component, as it would be in the file:
        /// get_property (player, "Transform.position") is "[0.0,1.0,0.0]".
        std::string get_property (Entity entity, const std::string & path) const;

        /// Changes one field. Vectors are numbers separated by spaces; a rotation can also be three
        /// angles in degrees. Throws if there is no such field or the value is of another kind.
        void        set_property (Entity entity, const std::string & path, const std::string & value);

        /// Every value of an entity as text, to know later which ones have changed.
        std::string values_of (Entity entity) const;

        /// Gives to others the fields of an entity that are not as they were in `before`, a text from
        /// values_of. Of a vector, only the numbers that changed. The ones without that component stay as they are.
        void        share_changes (Entity entity, const std::string & before, const std::vector< Entity > & others);

        /// The first entity with that Name, or null_entity.
        Entity find (const std::string & name) const;

    private:

        Scene_Context         get_context () const;
        std::vector< Entity > branch_of   (Entity root, bool as_prefab) const;
        void                  write_prefab (Entity root, const std::string & path, std::unordered_map< Entity, int > & ids) const;
        std::string full_path (const std::string & path) const;
    };

    /// Entities whose Transform has `parent` as its parent.
    std::vector< Entity > children_of    (Registry & registry, Entity parent);

    /// The entity, its children, and theirs.
    std::vector< Entity > everything_under (Registry & registry, Entity root);

    /// Changes the parent of an entity without moving it in the world (parents with a rotation
    /// and a non-uniform scale are approximated). Does nothing if it would make a loop.
    void                  set_parent     (Registry & registry, Entity child, Entity parent);

    /// Destroys an entity with its children, and theirs. Scripts do not get on_destroy.
    void                  destroy_branch (Registry & registry, Entity root);

}
