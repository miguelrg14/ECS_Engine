// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

// Private to the engine's sources: entities to JSON and back, with the prefabs.

#include "Json_Archive.hpp"
#include "ecs/Registry.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace engine
{

    class Resource_Manager;
    class Type_Registry;

    /// A prefab as its file says, to know what is different in a copy.
    struct Prefab_Base
    {
        struct Part
        {
            std::string id;                         // empty for the root
            std::string parent;
            Json        components;                 // references to other parts are their place in the list
        };

        std::vector< Part >                    parts;               // the root is the first one
        std::unordered_map< std::string, int > places;              // of each id in `parts`
        int                                    first_id = 0;        // identifier of the root in the file
        int                                    last_id  = 0;        // the highest one

        /// The ones it was made from, itself included, with their time.
        std::vector< std::pair< std::string, std::filesystem::file_time_type > > files;
    };

    using Prefab_Bases = std::unordered_map< std::string, std::shared_ptr< const Prefab_Base > >;

    /// The prefabs that have been read, to make many copies without going to the disk for each one.
    struct Prefab_Files
    {
        struct File
        {
            std::filesystem::file_time_type time;
            std::uintmax_t                  size = 0;
            std::shared_ptr< const Json >   json;
        };

        std::unordered_map< std::string, File > known;

        /// Read again if it has changed. Throws std::runtime_error if it cannot be read.
        std::shared_ptr< const Json > read (const std::string & full_path);
    };

    struct Scene_Context
        {
        Registry            & registry;
        const Type_Registry & types;
        Resource_Manager    * resources;
        std::string           root;                 // assets folder
        Prefab_Bases        & bases;                // the ones that have been needed
        Prefab_Files        & prefab_files;

        std::vector< std::string > * files = nullptr;       // every prefab that is read is added here
    };

    using Entity_Ids = std::unordered_map< Entity, int >;

    /// What entities_to_json does apart from the usual.
    struct Write_Options
    {
        /// The first entity is the root of a prefab, and it is written whole even if it is a copy.
        bool                  as_prefab = false;

        /// Entities that are not in the list but can be referred to, with identifiers no file uses.
        Entity_Ids            outside   = {};

        /// A copy of a prefab that is written without its differences, except its place.
        Entity                reverted  = null_entity;

        /// Compare the copies with these, except the one in `fresh`, which is compared with its file.
        const Prefab_Bases  * pinned    = nullptr;
        Entity                fresh     = null_entity;

        /// Receives the identifier of each entity of the list.
        Entity_Ids          * ids       = nullptr;
    };

    /// Where an entity comes from: a copy of a prefab, and which of its parts. An entity that is not
    /// a part is its own root, with an empty id.
    struct Prefab_Place
    {
        Entity      root;
        std::string id;
    };

    bool         is_prefab_part (const Registry & registry, Entity entity);
    Prefab_Place place_of       (const Registry & registry, Entity entity);

    /// Every part of a copy, nested ones too, with its id from `instance`.
    std::vector< std::pair< std::string, Entity > > parts_of (Registry & registry, Entity instance);

    /// Whether the entity comes with one of these copies.
    bool comes_with (Registry & registry, const std::unordered_set< Entity > & instances, Entity entity);

    /// These entities leave the copy they belong to. A nested prefab goes on being one.
    void release_parts (Registry & registry, const std::vector< Entity > & group);

    Json components_to_json (const Scene_Context & context, Entity entity, const std::function< int (Entity) > & id_of);

    Json entities_to_json (const Scene_Context & context, const std::vector< Entity > & entities, const Write_Options & options = {});

    /// Entities in a scene file: skips the Transient ones and the parts of prefabs, which come with their root.
    std::vector< Entity > entities_to_save (Registry & registry);

    void read_components (const Scene_Context & context, Entity entity, const Json & components, const std::function< Entity (int) > & entity_of);

    std::vector< Entity > create_from_json (const Scene_Context & context, const Json & file, int depth, const Entity_Ids & outside = {});

    /// Creates a copy and returns its root.
    Entity create_prefab (const Scene_Context & context, const std::string & path, int depth);

    /// Reads the file again if it, or one that it uses, has changed.
    std::shared_ptr< const Prefab_Base > find_base (const Scene_Context & context, const std::string & path);

    /// The names of the fields that are not the same, as the keys of an object. The ones that are missing count too.
    Json changed_fields (const Json & now, const Json & before);

    /// The fields with those names. What has no value (a texture that was taken away) is null.
    Json take_fields (const Json & object, const Json & names);

    struct Prefab_Difference
    {
        Json components = Json::object ();          // only the fields that are not the same
        Json removed    = Json::array  ();          // names of components
    };

    /// Between an entity of a copy and the same part of the prefab. References are written with `id_of`.
    Prefab_Difference find_difference (const Scene_Context & context, Entity entity, Entity instance, const Prefab_Base & base,
                                       const Prefab_Base::Part & part, const std::function< int (Entity) > & id_of);

}
