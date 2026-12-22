// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "scene/Scene.hpp"

#include "Json_Archive.hpp"
#include "components/Name.hpp"
#include "components/Scene_Tags.hpp"
#include "components/Transform.hpp"
#include "core/Console.hpp"
#include "core/Log.hpp"
#include "resources/Resource_Manager.hpp"
#include "scene/Type_Registry.hpp"
#include "scripting/Script_Component.hpp"

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/matrix.hpp>

#include <algorithm>
#include <iterator>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace engine
{

    namespace
    {

        const char * const scripts_key = "Scripts";

        struct Context
        {
            Registry            & registry;
            const Type_Registry & types;
            Resource_Manager    * resources;
            std::string           root;             // assets folder
        };

        /// Entities outside the file that it can refer to, with identifiers no file uses.
        using Outside = std::unordered_map< Entity, int >;

        // ------------------------------------------------------------------ Saving

        Json components_to_json (const Context & context, Entity entity, const std::unordered_map< Entity, int > & ids)
        {
            const auto id_of = [&ids] (Entity other)
            {
                const auto found = ids.find (other);
                return found != ids.end () ? found->second : -1;
            };

            Json components = Json::object ();

            for (const Type_Registry::Component_Type & type : context.types.components ())
            {
                if (!type.has (context.registry, entity)) continue;

                Json object = Json::object ();
                Json_Writer writer (object, context.resources, id_of);
                type.visit (context.registry, entity, writer);
                components[type.name] = std::move(object);
            }

            if (const Script_Component * component = context.registry.try_get< Script_Component >(entity))
            {
                Json list = Json::array ();

                for (const auto & script : component->scripts)
                {
                    const Type_Registry::Script_Type * type = script ? context.types.find_script (*script) : nullptr;

                    if (!type) continue;                    // not registered: it cannot be loaded back

                    Json object = { { "type", type->name } };
                    Json_Writer writer (object, context.resources, id_of);
                    type->visit (*script, writer);
                    list.push_back (std::move(object));
                }

                components[scripts_key] = std::move(list);
            }

            return components;
        }

        /// Leaves in `components` only what is not the same in the prefab's root.
        void keep_overrides (Json & components, const Json & prefab)
        {
            const Json & original = prefab.at ("entities").at (0).at ("components");

            for (auto component = components.begin (); component != components.end (); )
            {
                if (!original.contains (component.key ())) { ++component; continue; }

                const Json & same = original[component.key ()];

                if (component->is_object ())
                {
                    for (auto field = component->begin (); field != component->end (); )
                    {
                        field = same.contains (field.key ()) && same[field.key ()] == field.value () ? component->erase (field) : std::next (field);
                    }
                }

                const bool nothing_left = component->is_object () ? component->empty () : *component == same;

                component = nothing_left ? components.erase (component) : std::next (component);
            }
        }

        Json entities_to_json (const Context & context, const std::vector< Entity > & entities, bool as_prefab, const Outside & outside = {})
        {
            std::unordered_map< Entity, int > ids;

            for (const Entity entity : entities) ids.emplace (entity, int(ids.size ()));

            ids.insert (outside.begin (), outside.end ());

            Json list = Json::array ();

            for (const Entity entity : entities)
            {
                Json entry = { { "id", ids[entity] } };
                Json components = components_to_json (context, entity, ids);

                // The root of the prefab being saved is not a copy of itself.
                const Prefab_Instance * instance = as_prefab && list.empty () ? nullptr : context.registry.try_get< Prefab_Instance >(entity);

                if (instance)
                {
                    keep_overrides (components, read_json_file (context.root + instance->path));
                    entry["prefab"] = instance->path;
                }

                entry["components"] = std::move(components);
                list.push_back (std::move(entry));
            }

            return Json{ { "entities", std::move(list) } };
        }

        /// Entities in the file: skips Transient ones and what comes from inside a prefab.
        std::vector< Entity > entities_to_save (Registry & registry)
        {
            std::vector< Entity > result;

            const auto is_left_out = [&registry] (Entity entity)
            {
                if (registry.has< Transient >(entity)) return true;

                const Transform * transform = registry.try_get< Transform >(entity);

                for (int depth = 0; depth < 64 && transform && registry.valid (transform->parent); ++depth)
                {
                    const Entity parent = transform->parent;

                    if (registry.has< Transient >(parent) || registry.has< Prefab_Instance >(parent)) return true;

                    transform = registry.try_get< Transform >(parent);
                }

                return false;
            };

            registry.each ([&] (Entity entity) { if (!is_left_out (entity)) result.push_back (entity); });

            return result;
        }

        // ------------------------------------------------------------------ Loading

        std::vector< Entity > create_from_json (const Context & context, const Json & file, int depth, const Outside & outside = {});

        void read_components (const Context & context, Entity entity, const Json & components, const std::unordered_map< int, Entity > & ids)
        {
            const auto entity_of = [&ids] (int id)
            {
                const auto found = ids.find (id);
                return found != ids.end () ? found->second : null_entity;
            };

            for (const auto & [name, object] : components.items ())
            {
                if (name == scripts_key)
                {
                    if (!context.registry.has< Script_Component >(entity)) context.registry.add< Script_Component >(entity);

                    std::vector< std::unique_ptr< Script > > scripts;

                    for (const Json & item : object)
                    {
                        const std::string script_name = item.at ("type").get< std::string >();

                        const Type_Registry::Script_Type * type = context.types.find_script (script_name);

                        if (!type) { log_warning ("Scene: unknown script '%s'", script_name.c_str ()); continue; }

                        Json_Reader reader (item, context.resources, entity_of);
                        type->visit (*scripts.emplace_back (type->make ()), reader);
                    }

                    context.registry.get< Script_Component >(entity).scripts = std::move(scripts);
                    continue;
                }

                const Type_Registry::Component_Type * type = context.types.find_component (name);

                if (!type) { log_warning ("Scene: unknown component '%s'", name.c_str ()); continue; }

                Json_Reader reader (object, context.resources, entity_of);
                type->add   (context.registry, entity);
                type->visit (context.registry, entity, reader);
            }
        }

        Entity create_prefab (const Context & context, const std::string & path, int depth)
        {
            if (depth > 8) throw std::runtime_error ("Scene: prefab '" + path + "' contains itself");

            const std::vector< Entity > entities = create_from_json (context, read_json_file (context.root + path), depth);

            if (entities.empty ()) throw std::runtime_error ("Scene: prefab '" + path + "' has no entities");

            context.registry.add< Prefab_Instance >(entities.front (), path);

            return entities.front ();
        }

        std::vector< Entity > create_from_json (const Context & context, const Json & file, int depth, const Outside & outside)
        {
            // Create first and fill later: an entity can refer to one that comes after it.

            std::unordered_map< int, Entity > ids;
            std::vector< Entity >             entities;

            for (const auto & [entity, id] : outside) ids.emplace (id, entity);

            for (const Json & entry : file.at ("entities"))
            {
                const Entity entity = entry.contains ("prefab") ? create_prefab (context, entry["prefab"].get< std::string >(), depth + 1)
                                                                : context.registry.create ();
                entities.push_back (entity);
                ids.emplace (entry.at ("id").get< int >(), entity);
            }

            std::size_t index = 0;

            for (const Json & entry : file.at ("entities"))
            {
                read_components (context, entities[index++], entry.at ("components"), ids);
            }

            return entities;
        }

    }

    Scene::Scene (Registry & given_registry, Event_Bus & given_events, const Type_Registry & given_types, Resource_Manager * given_resources)
    :
        registry (given_registry ),
        events   (given_events   ),
        types    (given_types    ),
        path     (),
        resources(given_resources)
    {
    }

    std::string Scene::full_path (const std::string & file) const
    {
        return resources ? resources->get_root () + file : file;
    }

    std::string Scene::to_text () const
    {
        return to_pretty_text (entities_to_json ({ registry, types, resources, full_path ("") }, entities_to_save (registry), false));
    }

    void Scene::from_text (const std::string & text)
    {
        Json json;

        try                                       { json = Json::parse (text); }
        catch (const Json::exception & exception) { throw std::runtime_error (std::string("Scene: ") + exception.what ()); }

        registry.clear ();
        events  .clear ();                          // they speak of entities that are gone

        try
        {
            create_from_json ({ registry, types, resources, full_path ("") }, json, 0);
        }
        catch (const Json::exception & exception)
        {
            throw std::runtime_error (std::string("Scene: ") + exception.what ());
        }

        events.emit (Scene_Loaded{});
    }

    void Scene::save (const std::string & given_path) const
    {
        write_json_file (full_path (given_path), entities_to_json ({ registry, types, resources, full_path ("") }, entities_to_save (registry), false));

        log_info ("Scene: saved %s", full_path (given_path).c_str ());
    }

    void Scene::load (const std::string & given_path)
    {
        const std::string file = given_path;             // it can be a reference to `path`

        from_text (read_json_file (full_path (file)).dump ());

        path = file;

        log_info ("Scene: loaded %s (%zu entities)", path.c_str (), registry.alive_count ());
    }

    int Scene::position_of (Entity entity) const
    {
        const std::vector< Entity > entities = entities_to_save (registry);
        const auto                  found    = std::ranges::find (entities, entity);

        return found != entities.end () ? int(found - entities.begin ()) : -1;
    }

    Entity Scene::entity_at (int position) const
    {
        const std::vector< Entity > entities = entities_to_save (registry);

        return position >= 0 && std::size_t(position) < entities.size () ? entities[std::size_t(position)] : null_entity;
    }

    std::vector< Entity > Scene::branch_of (Entity root) const
    {
        std::vector< Entity > branch { root };

        for (std::size_t i = 0; i < branch.size (); ++i)
        {
            // A copy of another prefab inside this one brings its own children.
            if (i > 0 && registry.has< Prefab_Instance >(branch[i])) continue;

            for (const Entity child : children_of (registry, branch[i])) branch.push_back (child);
        }

        return branch;
    }

    Entity Scene::duplicate (Entity root)
    {
        std::vector< Entity > branch { root };

        // The children of a prefab come with it.
        if (!registry.has< Prefab_Instance >(root)) branch = branch_of (root);

        Outside outside;

        registry.each ([&] (Entity entity)
        {
            if (std::ranges::find (branch, entity) == branch.end ()) outside.emplace (entity, 1'000'000 + int(outside.size ()));
        });

        const Context context { registry, types, resources, full_path ("") };

        return create_from_json (context, entities_to_json (context, branch, false, outside), 0, outside).front ();
    }

    void Scene::save_prefab (Entity root, const std::string & prefab_path) const
    {
        write_json_file (full_path (prefab_path), entities_to_json ({ registry, types, resources, full_path ("") }, branch_of (root), true));

        log_info ("Scene: saved prefab %s", prefab_path.c_str ());
    }

    Entity Scene::instantiate (const std::string & prefab)
    {
        try
        {
            return create_prefab ({ registry, types, resources, full_path ("") }, prefab, 0);
        }
        catch (const Json::exception & exception)
        {
            throw std::runtime_error ("Scene: prefab '" + prefab + "': " + exception.what ());
        }
    }

    namespace
    {

        /// Visits a component of the entity, or one of its scripts. False if it has none with that name.
        bool visit_type (const Context & context, Entity entity, const std::string & name, Archive & archive)
        {
            const Type_Registry::Component_Type * component = context.types.find_component (name);

            if (component && component->has (context.registry, entity))
            {
                component->visit (context.registry, entity, archive);
                return true;
            }

            const Type_Registry::Script_Type * script  = context.types.find_script (name);
            Script_Component                 * scripts = script ? context.registry.try_get< Script_Component >(entity) : nullptr;

            if (!scripts) return false;

            for (const auto & item : scripts->scripts)
            {
                if (item && context.types.find_script (*item) == script) { script->visit (*item, archive); return true; }
            }

            return false;
        }

        /// Its fields. The entities it refers to are written as their index.
        Json fields_of (const Context & context, Entity entity, const std::string & type)
        {
            Json object = Json::object ();
            Json_Writer writer (object, context.resources, [&context] (Entity other) { return context.registry.valid (other) ? int(entity::index_of (other)) : -1; });

            if (!context.registry.valid (entity))           throw std::runtime_error ("the entity does not exist");
            if (!visit_type (context, entity, type, writer)) throw std::runtime_error ("the entity has no " + type);

            return object;
        }

        const Json & field_of (const Json & object, const std::string & name)
        {
            if (object.contains (name)) return object[name];

            std::string names;
            for (const auto & [key, value] : object.items ()) names += (names.empty () ? "" : ", ") + key;

            throw std::runtime_error ("there is no field '" + name + "'. There are: " + names);
        }

        /// The text as a value of the same kind as the current one.
        Json parse_like (const Json & current, const std::string & text)
        {
            if (current.is_string  ()) return text;
            if (current.is_boolean ()) return Console::to_bool (text);

            std::string spaced = text;
            for (char & c : spaced) if (c == ',' || c == '[' || c == ']') c = ' ';

            Json numbers = Json::array ();
            for (const std::string & word : Console::split (spaced)) numbers.push_back (Console::to_float (word));

            if (current.is_number () && numbers.size () == 1)
            {
                if (current.is_number_integer ()) return int(numbers[0].get< float >());
                return numbers[0];
            }

            const bool of_numbers = current.is_array () && !current.empty () && current[0].is_number ();

            if (of_numbers && numbers.size () == current.size ()) return numbers;

            if (of_numbers && current.size () == 4 && numbers.size () == 3)
            {
                const glm::quat q (glm::radians (glm::vec3(numbers[0].get< float >(), numbers[1].get< float >(), numbers[2].get< float >())));
                return Json::array ({ q.x, q.y, q.z, q.w });
            }

            throw std::runtime_error ("'" + text + "' does not fit in a value such as " + current.dump ());
        }

        std::pair< std::string, std::string > split_path (const std::string & path)
        {
            const std::size_t dot = path.find ('.');

            return { path.substr (0, dot), dot == std::string::npos ? "" : path.substr (dot + 1) };
        }

    }

    std::string Scene::get_property (Entity entity, const std::string & property) const
    {
        const auto [type, field] = split_path (property);

        const Json object = fields_of ({ registry, types, resources, full_path ("") }, entity, type);

        return field.empty () ? object.dump () : field_of (object, field).dump ();
    }

    void Scene::set_property (Entity entity, const std::string & property, const std::string & value)
    {
        const Context context { registry, types, resources, full_path ("") };

        const auto [type, field] = split_path (property);

        const Json object = fields_of (context, entity, type);
        const Json change = { { field, parse_like (field_of (object, field), value) } };

        // Only the field that changes is there: the rest keep their value.
        Json_Reader reader (change, resources, [this] (int index)
        {
            Entity found = null_entity;
            registry.each ([&] (Entity other) { if (int(entity::index_of (other)) == index) found = other; });
            return found;
        });

        visit_type (context, entity, type, reader);
    }

    Entity Scene::find (const std::string & name) const
    {
        Entity found = null_entity;

        registry.each ([&] (Entity entity)
        {
            const Name * label = registry.try_get< Name >(entity);

            if (found == null_entity && label && label->value == name) found = entity;
        });

        return found;
    }

    std::vector< Entity > children_of (Registry & registry, Entity parent)
    {
        std::vector< Entity > children;

        registry.view< Transform >().each ([&] (Entity entity, const Transform & transform)
        {
            if (transform.parent == parent && entity != parent) children.push_back (entity);
        });

        std::sort (children.begin (), children.end ());

        return children;
    }

    void set_parent (Registry & registry, Entity child, Entity parent)
    {
        Transform * transform = registry.try_get< Transform >(child);

        if (!transform) return;

        // The new parent cannot be the child or one of its descendants.
        for (Entity ancestor = parent; registry.has< Transform >(ancestor); ancestor = registry.get< Transform >(ancestor).parent)
        {
            if (ancestor == child) return;
        }

        const Transform * new_parent = registry.try_get< Transform >(parent);
        const glm::mat4   matrix     = new_parent ? glm::inverse (new_parent->world) * transform->world : transform->world;

        transform->parent   = new_parent ? parent : null_entity;
        transform->position = glm::vec3(matrix[3]);
        transform->scale    = { glm::length (glm::vec3(matrix[0])), glm::length (glm::vec3(matrix[1])), glm::length (glm::vec3(matrix[2])) };

        for (int axis = 0; axis < 3; ++axis) if (transform->scale[axis] <= 0.f) return;

        transform->rotation = glm::normalize (glm::quat_cast (glm::mat3(glm::vec3(matrix[0]) / transform->scale.x,
                                                                        glm::vec3(matrix[1]) / transform->scale.y,
                                                                        glm::vec3(matrix[2]) / transform->scale.z)));
    }

    void destroy_branch (Registry & registry, Entity root)
    {
        std::vector< Entity         > branch { root };
        std::unordered_set< Entity  > seen   { root };

        for (std::size_t i = 0; i < branch.size (); ++i)
        {
            for (const Entity child : children_of (registry, branch[i])) if (seen.insert (child).second) branch.push_back (child);
        }

        for (const Entity entity : branch) if (registry.valid (entity)) registry.destroy (entity);
    }

}
