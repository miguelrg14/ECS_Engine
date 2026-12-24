// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Scene_File.hpp"

#include "components/Scene_Tags.hpp"
#include "components/Transform.hpp"
#include "core/Log.hpp"
#include "resources/Resource_Manager.hpp"
#include "scene/Scene.hpp"
#include "scene/Type_Registry.hpp"
#include "scripting/Script_Component.hpp"

#include <algorithm>
#include <map>
#include <stdexcept>
#include <system_error>

namespace engine
{

    namespace
    {

        const char * const scripts_key = "Scripts";

        std::string join (const std::string & instance, const std::string & part) { return instance.empty () ? part : instance + '/' + part; }

        /// The id seen from a nested copy, or an empty text if it is not inside it.
        std::string id_inside (const std::string & instance, const std::string & id)
        {
            if (instance.empty ()) return id;

            return id.size () > instance.size () + 1 && id.starts_with (instance) && id[instance.size ()] == '/' ? id.substr (instance.size () + 1) : "";
        }

        Json script_to_json (const Scene_Context & context, Script & script, const Type_Registry::Script_Type & type, const std::function< int (Entity) > & id_of, const Json * only = nullptr)
        {
            Json object = { { "type", type.name } };
            Json_Writer writer (object, context.resources, id_of);
            writer.write_only (only);
            type.visit (script, writer);
            return object;
        }

        Json scripts_to_json (const Scene_Context & context, Script_Component & component, const std::function< int (Entity) > & id_of)
        {
            Json list = Json::array ();

            for (const auto & script : component.scripts)
            {
                // One that is not registered cannot be loaded back.
                if (const auto * type = script ? context.types.find_script (*script) : nullptr) list.push_back (script_to_json (context, *script, *type, id_of));
            }

            return list;
        }

        /// Whether scripts_to_json would give the same.
        bool are_equal (const Scene_Context & context, Script_Component & component, const Json & list, const std::function< int (Entity) > & id_of)
        {
            std::size_t count = 0;

            for (const auto & script : component.scripts)
            {
                const auto * type = script ? context.types.find_script (*script) : nullptr;

                if (!type) continue;

                if (count == list.size () || list[count].at ("type") != type->name) return false;

                Json_Comparer comparer (list[count++], context.resources, id_of, 1);
                type->visit (*script, comparer);
                if (!comparer.is_equal ()) return false;
            }

            return count == list.size ();
        }

        bool same_scripts (const Json & a, const Json & b)
        {
            return std::ranges::equal (a, b, [] (const Json & x, const Json & y) { return x.at ("type") == y.at ("type"); });
        }

    }

    Json changed_fields (const Json & now, const Json & before)
    {
        Json names = Json::object ();

        for (const auto & [name, value] : now   .items ()) if (!before.contains (name) || before[name] != value) names[name] = true;
        for (const auto & [name, value] : before.items ()) if (!now   .contains (name))                          names[name] = true;

        return names;
    }

    Json take_fields (const Json & object, const Json & names)
    {
        Json result = Json::object ();
        for (const auto & [name, unused] : names.items ()) result[name] = object.contains (name) ? object[name] : Json(nullptr);
        return result;
    }

    // ------------------------------------------------------------------------
    // Parts of a prefab

    bool is_prefab_part (const Registry & registry, Entity entity)
    {
        const Prefab_Part * part = registry.try_get< Prefab_Part >(entity);

        return part && registry.has< Prefab_Instance >(part->root);
    }

    Prefab_Place place_of (const Registry & registry, Entity entity)
    {
        if (!is_prefab_part (registry, entity)) return { entity, "" };

        const Prefab_Part & part = registry.get< Prefab_Part >(entity);

        return { part.root, part.id };
    }

    std::vector< std::pair< std::string, Entity > > parts_of (Registry & registry, Entity instance)
    {
        const Prefab_Place place = place_of (registry, instance);

        std::vector< std::pair< std::string, Entity > > parts;

        registry.view< Prefab_Part >().each ([&] (Entity entity, const Prefab_Part & part)
        {
            if (part.root != place.root) return;

            if (std::string id = id_inside (place.id, part.id); !id.empty ()) parts.emplace_back (std::move(id), entity);
        });

        std::ranges::reverse (parts);           // views go from the last one to the first

        return parts;
    }

    bool comes_with (Registry & registry, const std::unordered_set< Entity > & instances, Entity entity)
    {
        if (!is_prefab_part (registry, entity)) return false;

        const Prefab_Part & part = registry.get< Prefab_Part >(entity);

        if (instances.contains (part.root)) return true;

        // Or with a nested one, which is above it.

        const Transform * transform = registry.try_get< Transform >(entity);

        for (int depth = 0; depth < 64 && transform; ++depth)
        {
            const Entity        above = transform->parent;
            const Prefab_Part * other = registry.try_get< Prefab_Part >(above);

            if (other && other->root == part.root && instances.contains (above) && !id_inside (other->id, part.id).empty ()) return true;

            transform = registry.try_get< Transform >(above);
        }

        return false;
    }

    void release_parts (Registry & registry, const std::vector< Entity > & group)
    {
        // The nested copies of the group, from the outside in: the first one that has a part inside keeps it.

        std::vector< std::pair< std::string, Entity > > nested;

        for (const Entity entity : group)
        {
            if (registry.has< Prefab_Part >(entity) && registry.has< Prefab_Instance >(entity)) nested.emplace_back (registry.get< Prefab_Part >(entity).id, entity);
        }

        std::ranges::sort (nested, {}, [] (const auto & entry) { return entry.first.size (); });

        for (const Entity entity : group)
        {
            Prefab_Part * part = registry.try_get< Prefab_Part >(entity);

            if (!part) continue;

            const auto owner = std::ranges::find_if (nested, [&] (const auto & entry) { return !id_inside (entry.first, part->id).empty (); });

            if (owner == nested.end ()) { registry.remove< Prefab_Part >(entity); continue; }

            part->root = owner->second;
            part->id   = id_inside (owner->first, part->id);
        }
    }

    // ------------------------------------------------------------------------
    // Saving

    Json components_to_json (const Scene_Context & context, Entity entity, const std::function< int (Entity) > & id_of)
    {
        Json components = Json::object ();

        for (const Type_Registry::Component_Type & type : context.types.components ())
        {
            if (!type.has (context.registry, entity)) continue;

            Json object = Json::object ();
            Json_Writer writer (object, context.resources, id_of);
            type.visit (context.registry, entity, writer);
            components[type.name] = std::move(object);
        }

        if (Script_Component * component = context.registry.try_get< Script_Component >(entity)) components[scripts_key] = scripts_to_json (context, *component, id_of);

        return components;
    }

    Prefab_Difference find_difference (const Scene_Context & context, Entity entity, Entity instance, const Prefab_Base & base,
                                       const Prefab_Base::Part & part, const std::function< int (Entity) > & id_of)
    {
        Registry & registry = context.registry;

        const Prefab_Place place = place_of (registry, instance);

        // The same numbers as in the base, so that a part whose parent is the same does not look different.

        const auto compared_id = [&] (Entity other)
        {
            if (!registry.valid (other)) return -1;
            if (other == instance)       return 0;

            if (const Prefab_Part * other_part = registry.try_get< Prefab_Part >(other); other_part && other_part->root == place.root)
            {
                const auto found = base.places.find (id_inside (place.id, other_part->id));
                if (found != base.places.end ()) return found->second;
            }

            return 1'000'000 + int(entity::index_of (other));
        };

        const std::function< int (Entity) > id_in_base = compared_id;

        Prefab_Difference difference;

        // First it is compared, which is quick. Only what is different is written.

        for (const Type_Registry::Component_Type & type : context.types.components ())
        {
            const auto known  = part.components.find (type.name);
            const Json * before = known != part.components.end () ? &*known : nullptr;

            if (!type.has (registry, entity)) { if (before) difference.removed.push_back (type.name); continue; }

            Json names;

            if (before)
            {
                Json_Comparer comparer (*before, context.resources, id_in_base);
                type.visit (registry, entity, comparer);
                if (comparer.is_equal ()) continue;

                Json now = Json::object ();
                Json_Writer writer (now, context.resources, id_in_base);
                type.visit (registry, entity, writer);

                names = changed_fields (now, *before);
                if (names.empty ()) continue;
            }

            Json values = Json::object ();
            Json_Writer writer (values, context.resources, id_of);
            writer.write_only (before ? &names : nullptr);
            type.visit (registry, entity, writer);

            difference.components[type.name] = before ? take_fields (values, names) : std::move(values);
        }

        const auto         known_scripts = part.components.find (scripts_key);
        const Json *       before        = known_scripts != part.components.end () ? &*known_scripts : nullptr;
        Script_Component * scripts       = registry.try_get< Script_Component >(entity);

        if (!scripts)
        {
            if (before) difference.removed.push_back (scripts_key);
            return difference;
        }

        if (before && are_equal (context, *scripts, *before, id_in_base)) return difference;

        const Json now = scripts_to_json (context, *scripts, id_in_base);

        if (before && *before == now) return difference;

        Json values = scripts_to_json (context, *scripts, id_of);

        // The same ones: only the fields that change. The type is there to recognise them.
        if (before && same_scripts (now, *before))
        {
            for (std::size_t i = 0; i < values.size (); ++i)
            {
                Json names = { { "type", true } };
                names.update (changed_fields (now[i], (*before)[i]));
                values[i]  = take_fields (values[i], names);
            }
        }

        difference.components[scripts_key] = std::move(values);

        return difference;
    }

    namespace
    {

        /// Of a copy that goes back to the prefab, what stays is where it is, its name and its folder.
        void keep_place (Prefab_Difference & difference)
        {
            Json kept = Json::object ();

            for (const char * const own : { "Name", "In_Folder" }) if (difference.components.contains (own)) kept[own] = difference.components[own];

            if (difference.components.contains ("Transform"))
            {
                Json place = Json::object ();
                for (const char * const field : { "position", "rotation", "parent" }) if (difference.components["Transform"].contains (field)) place[field] = difference.components["Transform"][field];
                if (!place.empty ()) kept["Transform"] = std::move(place);
            }

            difference = { std::move(kept), Json::array () };
        }

        class Scene_Writer
        {
            const Scene_Context & context;
            const Write_Options & options;
            Registry            & registry;

            Entity_Ids                   ids;
            int                          next_id = 0;
            std::unordered_set< Entity > instances;                         // whose parts come with them

            std::unordered_map< Entity, std::map< std::string, Entity > > parts;        // of each outer copy, by id
            std::unordered_map< std::string, std::shared_ptr< const Prefab_Base > > used;

            struct Part
            {
                std::size_t       entry;
                std::string       id;
                Entity            entity;
                Prefab_Difference difference;
            };

            std::vector< Part > pending;

        public:

            Scene_Writer (const Scene_Context & given_context, const Write_Options & given_options)
            :
                context (given_context), options (given_options), registry (given_context.registry)
            {
            }

            Json write (const std::vector< Entity > & entities)
            {
                give_ids (entities);

                registry.view< Prefab_Part >().each ([&] (Entity entity, const Prefab_Part & part) { parts[part.root].emplace (part.id, entity); });

                Json list = Json::array ();

                for (const Entity entity : entities)
                {
                    Json entry = { { "id", ids[entity] } };

                    if (instances.contains (entity)) write_instance (entry, list.size (), entity);
                    else                             entry["components"] = components_to_json (context, entity, id_of ());

                    list.push_back (std::move(entry));
                }

                // At the end it is known which parts are referred to: those need an identifier.

                for (Part & part : pending)
                {
                    const auto id = ids.find (part.entity);

                    if (id == ids.end () && part.difference.components.empty () && part.difference.removed.empty ()) continue;

                    Json entry = { { "part", part.id } };
                    if (id != ids.end ())                    entry["id"]         = id->second;
                    if (!part.difference.removed.empty ())    entry["removed"]    = std::move(part.difference.removed);
                    if (!part.difference.components.empty ()) entry["components"] = std::move(part.difference.components);

                    list[part.entry]["parts"].push_back (std::move(entry));
                }

                if (options.ids) *options.ids = ids;

                return Json{ { "entities", std::move(list) } };
            }

        private:

            void give_ids (const std::vector< Entity > & entities)
            {
                if (entities.empty ()) return;

                const Entity root = entities.front ();

                // A prefab that is saved again keeps its identifiers: other copies refer to them.

                if (options.as_prefab && registry.has< Prefab_Instance >(root))
                {
                    const auto         base  = find_base (context, registry.get< Prefab_Instance >(root).path);
                    const Prefab_Place place = place_of (registry, root);

                    ids[root] = base->first_id;
                    next_id   = base->last_id + 1;

                    for (const Entity entity : entities)
                    {
                        const Prefab_Place other = place_of (registry, entity);

                        if (entity == root || other.root != place.root) continue;

                        const std::string id = id_inside (place.id, other.id);

                        if (!id.empty () && id.find ('/') == std::string::npos) ids[entity] = std::stoi (id);
                    }
                }

                for (const Entity entity : entities)
                {
                    if (!ids.contains (entity)) ids[entity] = next_id++;

                    if (registry.has< Prefab_Instance >(entity) && !(options.as_prefab && entity == root)) instances.insert (entity);
                }

                ids.insert (options.outside.begin (), options.outside.end ());
            }

            std::function< int (Entity) > id_of ()
            {
                return [this] (Entity entity)
                {
                    if (const auto found = ids.find (entity); found != ids.end ()) return found->second;

                    if (!comes_with (registry, instances, entity)) return -1;

                    return ids[entity] = next_id++;
                };
            }

            std::shared_ptr< const Prefab_Base > base_of (Entity entity, const std::string & path)
            {
                if (options.pinned && entity != options.fresh)
                {
                    if (const auto found = options.pinned->find (path); found != options.pinned->end ()) return found->second;
                }

                auto & base = used[path];
                if (!base) base = find_base (context, path);
                return base;
            }

            void write_instance (Json & entry, std::size_t index, Entity instance)
            {
                const std::string  path     = registry.get< Prefab_Instance >(instance).path;
                const auto         base     = base_of (instance, path);
                const Prefab_Place place    = place_of (registry, instance);
                const auto       & members  = parts[place.root];
                const Prefab_Place reverted = place_of (registry, options.reverted);

                const auto find_part = [&] (const std::string & id)
                {
                    if (id.empty ()) return instance;

                    const auto found = members.find (join (place.id, id));
                    return found != members.end () ? found->second : null_entity;
                };

                const auto is_reverted = [&] (const std::string & id)
                {
                    return registry.valid (options.reverted) && reverted.root == place.root && !id_inside (reverted.id, join (place.id, id)).empty ();
                };

                Prefab_Difference difference = find_difference (context, instance, instance, *base, base->parts.front (), id_of ());

                if (instance == options.reverted) keep_place (difference);

                Json missing = Json::array ();

                for (std::size_t i = 1; i < base->parts.size (); ++i)
                {
                    const Prefab_Base::Part & part   = base->parts[i];
                    const Entity              entity = find_part (part.id);

                    if (entity == null_entity)
                    {
                        // Without its parent, it is not there either.
                        if (find_part (part.parent) != null_entity && !is_reverted (part.id)) missing.push_back (part.id);
                        continue;
                    }

                    Prefab_Difference changes;

                    if (!is_reverted (part.id))     changes = find_difference (context, entity, instance, *base, part, id_of ());
                    if (entity == options.reverted) keep_place (changes);

                    pending.push_back ({ index, part.id, entity, std::move(changes) });
                }

                entry["prefab"] = path;
                if (!difference.removed.empty ()) entry["removed"]       = std::move(difference.removed);
                if (!missing.empty ())            entry["removed_parts"] = std::move(missing);
                entry["components"] = std::move(difference.components);
            }
        };

    }

    Json entities_to_json (const Scene_Context & context, const std::vector< Entity > & entities, const Write_Options & options)
    {
        return Scene_Writer(context, options).write (entities);
    }

    std::vector< Entity > entities_to_save (Registry & registry)
    {
        std::vector< Entity > result;

        const auto is_left_out = [&registry] (Entity entity)
        {
            if (registry.has< Transient >(entity) || is_prefab_part (registry, entity)) return true;

            const Transform * transform = registry.try_get< Transform >(entity);

            for (int depth = 0; depth < 64 && transform && registry.valid (transform->parent); ++depth)
            {
                if (registry.has< Transient >(transform->parent)) return true;

                transform = registry.try_get< Transform >(transform->parent);
            }

            return false;
        };

        registry.each ([&] (Entity entity) { if (!is_left_out (entity)) result.push_back (entity); });

        return result;
    }

    // ------------------------------------------------------------------------
    // Loading

    void read_components (const Scene_Context & context, Entity entity, const Json & components, const std::function< Entity (int) > & entity_of)
    {
        for (const auto & [name, object] : components.items ())
        {
            if (name == scripts_key)
            {
                if (!context.registry.has< Script_Component >(entity)) context.registry.add< Script_Component >(entity);

                auto & current = context.registry.get< Script_Component >(entity).scripts;

                // One that nobody knows is loaded too, with its fields as they are: saving must not lose them.
                const auto type_of = [&] (const std::string & script_name) -> const Type_Registry::Script_Type &
                {
                    const Type_Registry::Script_Type * known = context.types.find_script (script_name);
                    return known ? *known : context.types.kept_script (script_name);
                };

                // In a copy of a prefab, the ones that are already there receive what is different.

                const bool are_the_same = !current.empty () && std::ranges::equal (current, object, [&] (const std::unique_ptr< Script > & script, const Json & item)
                {
                    return script && context.types.find_script (*script) == &type_of (item.at ("type").get< std::string >());
                });

                std::vector< std::unique_ptr< Script > > scripts;

                for (std::size_t i = 0; i < object.size (); ++i)
                {
                    const Json      & item        = object[i];
                    const std::string script_name = item.at ("type").get< std::string >();

                    const Type_Registry::Script_Type & type = type_of (script_name);

                    if (!context.types.find_script (script_name)) log_warning ("Scene: unknown script '%s': its values are kept", script_name.c_str ());

                    scripts.push_back (are_the_same ? std::move(current[i]) : type.make ());

                    Json_Reader reader (item, context.resources, entity_of);
                    type.visit (*scripts.back (), reader);
                }

                current = std::move(scripts);
                continue;
            }

            const Type_Registry::Component_Type * type = context.types.find_component (name);

            if (!type) { log_warning ("Scene: unknown component '%s'", name.c_str ()); continue; }

            Json_Reader reader (object, context.resources, entity_of);
            type->add   (context.registry, entity);
            type->visit (context.registry, entity, reader);
        }
    }

    namespace
    {

        void remove_components (const Scene_Context & context, Entity entity, const Json & entry)
        {
            if (!entry.contains ("removed")) return;

            for (const Json & name : entry["removed"])
            {
                if (name == scripts_key) { if (context.registry.has< Script_Component >(entity)) context.registry.remove< Script_Component >(entity); continue; }

                const Type_Registry::Component_Type * type = context.types.find_component (name.get< std::string >());

                if (type && type->has (context.registry, entity)) type->remove (context.registry, entity);
            }
        }

    }

    namespace
    {

        using Part_List = std::vector< std::pair< std::string, Entity > >;

        std::vector< Entity > create_all  (const Scene_Context & context, const Json & file, int depth, const Entity_Ids & outside, std::unordered_map< Entity, Part_List > & copies);
        Entity                create_copy (const Scene_Context & context, const std::string & given_path, int depth, Part_List & parts);

    }

    std::vector< Entity > create_from_json (const Scene_Context & context, const Json & file, int depth, const Entity_Ids & outside)
    {
        std::unordered_map< Entity, Part_List > copies;
        return create_all (context, file, depth, outside, copies);
    }

    Entity create_prefab (const Scene_Context & context, const std::string & path, int depth)
    {
        Part_List parts;
        return create_copy (context, path, depth, parts);
    }

    namespace
    {

    /// `copies` receives the parts of each copy of a prefab, so that nobody has to look for them among all the entities.
    std::vector< Entity > create_all (const Scene_Context & context, const Json & file, int depth, const Entity_Ids & outside, std::unordered_map< Entity, Part_List > & copies)
    {
        // Create first and fill later: an entity can refer to one that comes after it.

        std::unordered_map< int, Entity > ids;
        std::vector< Entity >             entities;

        std::vector< std::pair< Entity, const Json * > > to_read;

        for (const auto & [entity, id] : outside) ids.emplace (id, entity);

        for (const Json & entry : file.at ("entities"))
        {
            if (!entry.contains ("prefab"))
            {
                entities.push_back (context.registry.create ());
                ids.emplace        (entry.at ("id").get< int >(), entities.back ());
                to_read.emplace_back (entities.back (), &entry);
                continue;
            }

            Part_List    members;
            const Entity instance = create_copy (context, entry["prefab"].get< std::string >(), depth + 1, members);

            const Part_List & known = copies[instance] = std::move(members);

            entities.push_back (instance);
            ids.emplace        (entry.at ("id").get< int >(), instance);
            to_read.emplace_back (instance, &entry);

            if (!entry.contains ("parts") && !entry.contains ("removed_parts")) continue;

            std::unordered_map< std::string, Entity > parts;
            for (const auto & [id, entity] : known) parts.emplace (id, entity);

            if (entry.contains ("removed_parts"))
            {
                for (const Json & id : entry["removed_parts"])
                {
                    const auto found = parts.find (id.get< std::string >());
                    if (found != parts.end () && context.registry.valid (found->second)) destroy_branch (context.registry, found->second);
                }
            }

            if (!entry.contains ("parts")) continue;

            for (const Json & part : entry["parts"])
            {
                const std::string id    = part.at ("part").get< std::string >();
                const auto        found = parts.find (id);

                if (found == parts.end () || !context.registry.valid (found->second))
                {
                    log_warning ("Scene: %s no longer has the part %s, which was different here", entry["prefab"].get< std::string >().c_str (), id.c_str ());
                    continue;
                }

                if (part.contains ("id")) ids.emplace (part["id"].get< int >(), found->second);

                to_read.emplace_back (found->second, &part);
            }
        }

        const auto entity_of = [&ids] (int id)
        {
            const auto found = ids.find (id);
            return found != ids.end () ? found->second : null_entity;
        };

        for (const auto & [entity, entry] : to_read)
        {
            remove_components (context, entity, *entry);

            if (entry->contains ("components")) read_components (context, entity, (*entry)["components"], entity_of);
        }

        return entities;
    }

    Entity create_copy (const Scene_Context & context, const std::string & given_path, int depth, Part_List & parts)
    {
        const std::string path = context.resources ? context.resources->find_file (given_path) : given_path;

        if (depth > 8) throw std::runtime_error ("Scene: prefab '" + path + "' contains itself");

        if (context.files) context.files->push_back (path);

        const std::shared_ptr< const Json > read = context.prefab_files.read (context.root + path);
        const Json                        & file = *read;

        std::unordered_map< Entity, Part_List > copies;
        const std::vector< Entity >             entities = create_all (context, file, depth, {}, copies);

        if (entities.empty ()) throw std::runtime_error ("Scene: prefab '" + path + "' has no entities");

        Registry   & registry = context.registry;
        const Entity root     = entities.front ();

        // Each part remembers which one it is. The ones of a nested prefab, with the id of its root before.

        for (std::size_t i = 0; i < entities.size (); ++i)
        {
            const std::string id = std::to_string (file["entities"][i].at ("id").get< int >());

            if (i > 0)
            {
                registry.add< Prefab_Part >(entities[i], root, id);
                parts.emplace_back (id, entities[i]);
            }

            const auto copy = copies.find (entities[i]);

            if (copy == copies.end ()) continue;

            for (const auto & [inner, part] : copy->second)
            {
                if (!registry.valid (part)) continue;               // taken away in this one

                registry.get< Prefab_Part >(part) = { root, join (id, inner) };
                parts.emplace_back (join (id, inner), part);
            }
        }

        if (Prefab_Instance * instance = registry.try_get< Prefab_Instance >(root)) instance->path = path;
        else                                                                        registry.add< Prefab_Instance >(root, path);

        return root;
    }

    }

    // ------------------------------------------------------------------------

    std::shared_ptr< const Json > Prefab_Files::read (const std::string & full_path)
    {
        std::error_code error;
        const auto      time = std::filesystem::last_write_time (full_path, error);
        const auto      size = error ? 0 : std::filesystem::file_size (full_path, error);

        if (const auto found = known.find (full_path); !error && found != known.end () && found->second.time == time && found->second.size == size) return found->second.json;

        auto json = std::make_shared< const Json >(read_json_file (full_path));

        if (!error) known[full_path] = { time, size, json };

        return json;
    }

    std::shared_ptr< const Prefab_Base > find_base (const Scene_Context & context, const std::string & path)
    {
        const auto time_of = [&context] (const std::string & file)
        {
            std::error_code error;
            const auto time = std::filesystem::last_write_time (context.root + file, error);
            return error ? std::filesystem::file_time_type{} : time;
        };

        auto & known = context.bases[path];

        if (known && std::ranges::all_of (known->files, [&] (const auto & file) { return time_of (file.first) == file.second; })) return known;

        // A copy in a world of its own: what is not in the file has the value that any copy has.

        Registry                   apart;
        std::vector< std::string > files;

        const Scene_Context context_apart { apart, context.types, context.resources, context.root, context.bases, context.prefab_files, &files };

        const Entity root = create_prefab (context_apart, path, 0);

        auto base = std::make_shared< Prefab_Base >();

        std::vector< Entity > entities { root };
        base->parts.push_back ({});

        for (auto & [id, entity] : parts_of (apart, root)) { entities.push_back (entity); base->parts.push_back ({ std::move(id), {}, {} }); }

        for (std::size_t i = 0; i < entities.size (); ++i) base->places.emplace (base->parts[i].id, int(i));

        const auto place_in_base = [&] (Entity entity)
        {
            if (!apart.valid (entity)) return -1;
            const auto found = base->places.find (place_of (apart, entity).id);
            return found != base->places.end () ? found->second : -1;
        };

        for (std::size_t i = 0; i < entities.size (); ++i)
        {
            const Transform * transform = apart.try_get< Transform >(entities[i]);

            if (i > 0 && transform && apart.valid (transform->parent)) base->parts[i].parent = place_of (apart, transform->parent).id;

            base->parts[i].components = components_to_json (context_apart, entities[i], place_in_base);
        }

        const std::shared_ptr< const Json > read = context.prefab_files.read (context.root + path);
        const Json                        & file = *read;

        base->first_id = file["entities"][0].at ("id").get< int >();
        for (const Json & entry : file["entities"]) base->last_id = std::max (base->last_id, entry.at ("id").get< int >());

        std::ranges::sort (files);
        files.erase (std::unique (files.begin (), files.end ()), files.end ());
        for (const std::string & name : files) base->files.emplace_back (name, time_of (name));

        context.bases[path] = base;             // `known` may not be there any more
        return base;
    }

}
