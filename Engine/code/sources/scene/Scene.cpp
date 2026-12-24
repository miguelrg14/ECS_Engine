// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "scene/Scene.hpp"

#include "Scene_File.hpp"
#include "components/Name.hpp"
#include "components/Scene_Folder.hpp"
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
#include <cctype>
#include <charconv>
#include <optional>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace engine
{

    Scene::Scene (Registry & given_registry, Event_Bus & given_events, const Type_Registry & given_types, Resource_Manager * given_resources)
    :
        registry (given_registry ),
        events   (given_events   ),
        types    (given_types    ),
        path     (),
        resources(given_resources),
        bases    (std::make_unique< Prefab_Bases >()),
        files    (std::make_unique< Prefab_Files >())
    {
    }

    Scene::~Scene () = default;

    Scene_Context Scene::get_context () const
    {
        return { registry, types, resources, full_path (""), *bases, *files };
    }

    std::string Scene::full_path (const std::string & file) const
    {
        return resources ? resources->get_root () + file : file;
    }

    std::string Scene::to_text () const
    {
        return to_pretty_text (entities_to_json (get_context (), entities_to_save (registry)));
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
            create_from_json (get_context (), json, 0);
        }
        catch (const Json::exception & exception)
        {
            throw std::runtime_error (std::string("Scene: ") + exception.what ());
        }

        events.emit (Scene_Loaded{});
    }

    void Scene::save (const std::string & given_path) const
    {
        write_json_file (full_path (given_path), entities_to_json (get_context (), entities_to_save (registry)));

        log_info ("Scene: saved %s", full_path (given_path).c_str ());
    }

    void Scene::load (const std::string & given_path)
    {
        const std::string file = resources ? resources->find_file (given_path) : given_path;

        from_text (read_json_file (full_path (file)).dump ());

        path = file;

        log_info ("Scene: loaded %s (%zu entities)", path.c_str (), registry.alive_count ());
    }

    std::vector< std::string > Scene::addresses_of (const std::vector< Entity > & entities) const
    {
        std::unordered_map< Entity, std::size_t > places;
        for (const Entity entity : entities_to_save (registry)) places.emplace (entity, places.size ());

        std::vector< std::string > addresses;

        for (const Entity entity : entities)
        {
            const Prefab_Place place = place_of (registry, entity);
            const auto         found = places.find (place.root);

            addresses.push_back (found == places.end () ? "" : std::to_string (found->second) + (place.id.empty () ? "" : "/" + place.id));
        }

        return addresses;
    }

    std::vector< Entity > Scene::entities_at (const std::vector< std::string > & addresses) const
    {
        const std::vector< Entity > entities = entities_to_save (registry);

        std::vector< Entity > result;

        for (const std::string & address : addresses)
        {
            std::size_t position = 0;
            const auto  read     = std::from_chars (address.data (), address.data () + address.size (), position);

            if (read.ec != std::errc{} || position >= entities.size ()) continue;

            const std::string rest (read.ptr, address.data () + address.size ());

            if (rest.empty ()) { result.push_back (entities[position]); continue; }

            for (const auto & [id, entity] : parts_of (registry, entities[position])) if ("/" + id == rest) result.push_back (entity);
        }

        return result;
    }

    std::string Scene::address_of (Entity entity) const { return addresses_of ({ entity }).front (); }

    Entity Scene::entity_at (const std::string & address) const
    {
        const std::vector< Entity > found = entities_at ({ address });

        return found.empty () ? null_entity : found.front ();
    }

    std::vector< Entity > Scene::branch_of (Entity root, bool as_prefab) const
    {
        std::unordered_map< Entity, std::vector< Entity > > children;

        registry.view< Transform >().each ([&] (Entity entity, const Transform & transform)
        {
            if (transform.parent != entity && !registry.has< Transient >(entity)) children[transform.parent].push_back (entity);
        });

        // Everything under it, except what comes with a copy of a prefab.

        std::vector< Entity >        all { root }, branch { root };
        std::unordered_set< Entity > instances;

        if (!as_prefab && registry.has< Prefab_Instance >(root)) instances.insert (root);

        for (std::size_t i = 0; i < all.size (); ++i)
        {
            auto & below = children[all[i]];
            std::ranges::sort (below);

            for (const Entity child : below)
            {
                all.push_back (child);

                if (comes_with (registry, instances, child)) continue;

                branch.push_back (child);
                if (registry.has< Prefab_Instance >(child)) instances.insert (child);
            }
        }

        return branch;
    }

    Entity Scene::duplicate (Entity root)
    {
        const std::vector< Entity > branch = branch_of (root, false);

        std::unordered_set< Entity > inside (branch.begin (), branch.end ());

        Write_Options options;

        registry.each ([&] (Entity entity)
        {
            if (!inside.contains (entity) && !comes_with (registry, inside, entity)) options.outside.emplace (entity, 1'000'000 + int(options.outside.size ()));
        });

        const Scene_Context context = get_context ();

        return create_from_json (context, entities_to_json (context, branch, options), 0, options.outside).front ();
    }

    void Scene::write_prefab (Entity root, const std::string & prefab_path, Entity_Ids & ids) const
    {
        const Scene_Context         context = get_context ();
        const std::vector< Entity > branch  = branch_of (root, true);

        for (const Entity entity : branch)
        {
            const Prefab_Instance * inner = entity != root ? registry.try_get< Prefab_Instance >(entity) : nullptr;

            if (inner && std::ranges::any_of (find_base (context, inner->path)->files, [&] (const auto & file) { return file.first == prefab_path; }))
            {
                throw std::runtime_error ("Scene: " + prefab_path + " cannot be inside itself");
            }
        }

        Write_Options options;
        options.as_prefab = true;
        options.ids       = &ids;

        Json file = entities_to_json (context, branch, options);

        // The folder is of the object in this scene, not of the prefab.
        for (Json & entry : file["entities"]) if (entry.contains ("components")) entry["components"].erase ("In_Folder");

        // Where a copy is and what it is called is its own: saving it does not change the ones of the prefab.

        if (const Prefab_Instance * instance = registry.try_get< Prefab_Instance >(root); instance && instance->path == prefab_path)
        {
            const Json & before = find_base (context, prefab_path)->parts.front ().components;
            Json       & now    = file["entities"][0]["components"];

            if (before.contains ("Name")) now["Name"] = before["Name"];

            if (before.contains ("Transform") && now.contains ("Transform"))
            {
                for (const char * const field : { "position", "rotation" }) now["Transform"][field] = before["Transform"][field];
            }
        }

        write_json_file (full_path (prefab_path), file);

        log_info ("Scene: saved prefab %s", prefab_path.c_str ());
    }

    void Scene::save_prefab (Entity root, const std::string & prefab_path) const
    {
        Entity_Ids ids;
        write_prefab (root, prefab_path, ids);
    }

    bool Scene::make_prefab (Entity root, const std::string & prefab_path)
    {
        const Scene_Context context = get_context ();

        // What the other copies had of their own is what was not the same as in the prefab before this change.

        Prefab_Bases before;

        registry.view< Prefab_Instance >().each ([&] (const Prefab_Instance & instance)
        {
            if (!before.contains (instance.path)) before.emplace (instance.path, find_base (context, instance.path));
        });

        const bool is_used = std::ranges::any_of (before, [&] (const auto & entry)
        {
            return std::ranges::any_of (entry.second->files, [&] (const auto & file) { return file.first == prefab_path; });
        });

        const std::vector< Entity > branch = branch_of (root, true);

        Entity_Ids ids;
        write_prefab (root, prefab_path, ids);

        const Prefab_Place place = place_of (registry, root);

        // Inside a copy of another prefab, only what is already a prefab can go on being one.

        if (!place.id.empty () && !registry.has< Prefab_Instance >(root)) return false;

        std::vector< std::pair< Entity, std::string > > parts;

        for (const Entity entity : branch)
        {
            if (entity == root) continue;

            const std::string key = (place.id.empty () ? "" : place.id + "/") + std::to_string (ids.at (entity));

            parts.emplace_back (entity, key);

            if (!registry.has< Prefab_Instance >(entity)) continue;

            for (const auto & [inner, part] : parts_of (registry, entity)) parts.emplace_back (part, key + "/" + inner);
        }

        for (const auto & [entity, id] : parts)
        {
            if (Prefab_Part * part = registry.try_get< Prefab_Part >(entity)) *part = { place.root, id };
            else                                                               registry.add< Prefab_Part >(entity, place.root, id);
        }

        if (Prefab_Instance * instance = registry.try_get< Prefab_Instance >(root)) instance->path = prefab_path;
        else                                                                         registry.add< Prefab_Instance >(root, prefab_path);

        if (!is_used) return false;

        Write_Options options;
        options.pinned = &before;
        options.fresh  = root;

        from_text (to_pretty_text (entities_to_json (context, entities_to_save (registry), options)));
        return true;
    }

    void Scene::revert_to_prefab (Entity instance)
    {
        if (!registry.has< Prefab_Instance >(instance)) return;

        // What was added to it goes away with the rest of the changes.

        std::unordered_set< Entity > added;
        const Prefab_Place           place = place_of (registry, instance);

        for (const Entity entity : branch_of (instance, false))
        {
            if (entity != instance && place_of (registry, entity).root != place.root) added.insert (entity);
        }

        std::vector< Entity > entities = entities_to_save (registry);
        std::erase_if (entities, [&] (Entity entity) { return added.contains (entity); });

        Write_Options options;
        options.reverted = instance;

        from_text (to_pretty_text (entities_to_json (get_context (), entities, options)));
    }

    void Scene::unpack (Entity instance)
    {
        // A nested one belongs to the prefab that has it.
        if (!registry.has< Prefab_Instance >(instance) || is_prefab_part (registry, instance)) return;

        std::vector< Entity > group;
        for (const auto & [id, entity] : parts_of (registry, instance)) group.push_back (entity);

        release_parts (registry, group);
        registry.remove< Prefab_Instance >(instance);
    }

    namespace
    {

        /// The part of the outer prefab that an entity is, and the copy where it is.
        struct Origin
        {
            Entity                               instance = null_entity;
            std::shared_ptr< const Prefab_Base > base;
            const Prefab_Base::Part            * part     = nullptr;           // null if it does not come from a prefab
        };

        Origin find_origin (const Scene_Context & context, Entity entity)
        {
            const Prefab_Place      place    = place_of (context.registry, entity);
            const Prefab_Instance * instance = context.registry.try_get< Prefab_Instance >(place.root);

            if (!instance) return {};

            Origin origin { place.root, find_base (context, instance->path), nullptr };

            if (const auto found = origin.base->places.find (place.id); found != origin.base->places.end ()) origin.part = &origin.base->parts[std::size_t(found->second)];

            return origin;
        }

    }

    std::vector< std::string > Scene::differences_of (Entity entity) const
    {
        const Scene_Context context = get_context ();
        const Origin        origin  = find_origin (context, entity);

        if (!origin.part) return {};

        Prefab_Difference difference = find_difference (context, entity, origin.instance, *origin.base, *origin.part, [] (Entity ) { return 0; });

        // Every copy is in its own folder, and in a different place.
        if (entity == origin.instance) difference.components.erase ("In_Folder");

        if (entity == origin.instance && difference.components.contains ("Transform"))
        {
            Json & transform = difference.components["Transform"];
            for (const char * const field : { "position", "rotation", "parent" }) transform.erase (field);
            if (transform.empty ()) difference.components.erase ("Transform");
        }

        std::vector< std::string > names;
        for (const auto & [name, object] : difference.components.items ()) names.push_back (name);
        for (const Json & name : difference.removed)                       names.push_back (name.get< std::string >());

        return names;
    }

    void Scene::revert_component (Entity entity, const std::string & type)
    {
        const Scene_Context context = get_context ();
        const Origin        origin  = find_origin (context, entity);

        if (!origin.part) return;

        const Type_Registry::Component_Type * component = types.find_component (type);

        const std::optional< Transform > before = entity == origin.instance && type == "Transform" ? std::optional(registry.get< Transform >(entity)) : std::nullopt;

        if (component && component->has (registry, entity))                  component->remove (registry, entity);
        if (!component && registry.has< Script_Component >(entity))         registry.remove< Script_Component >(entity);

        if (origin.part->components.contains (type))
        {
            std::unordered_map< int, Entity > parts { { 0, origin.instance } };

            for (const auto & [id, part] : parts_of (registry, origin.instance))
            {
                if (const auto found = origin.base->places.find (id); found != origin.base->places.end ()) parts.emplace (found->second, part);
            }

            read_components (context, entity, Json{ { type, origin.part->components[type] } }, [&] (int place)
            {
                const auto found = parts.find (place);
                return found != parts.end () ? found->second : null_entity;
            });
        }

        if (!before) return;

        Transform & transform = registry.get< Transform >(entity);
        transform.position = before->position;
        transform.rotation = before->rotation;
        transform.parent   = before->parent;
    }

    Entity Scene::instantiate (const std::string & prefab)
    {
        try
        {
            return create_prefab (get_context (), prefab, 0);
        }
        catch (const Json::exception & exception)
        {
            throw std::runtime_error ("Scene: prefab '" + prefab + "': " + exception.what ());
        }
    }

    namespace
    {

        /// Visits a component of the entity, or one of its scripts. False if it has none with that name.
        bool visit_type (const Scene_Context & context, Entity entity, const std::string & name, Archive & archive)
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
        Json fields_of (const Scene_Context & context, Entity entity, const std::string & type)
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

        /// The console takes the quotes away: the words of a list or an object get them back.
        std::string quote_words (const std::string & text)
        {
            std::string result;
            bool        in_quotes = false;

            for (std::size_t i = 0; i < text.size ();)
            {
                const auto is_letter = [&] (std::size_t at) { return at < text.size () && (std::isalpha (static_cast< unsigned char >(text[at])) || text[at] == '_'); };

                const bool after_number = i > 0 && (std::isdigit (static_cast< unsigned char >(text[i - 1])) || text[i - 1] == '.');     // 1e-5

                if (text[i] == '"') in_quotes = !in_quotes;

                if (in_quotes || !is_letter (i) || after_number) { result += text[i++]; continue; }

                std::size_t end = i;
                while (is_letter (end)) ++end;

                const std::string word = text.substr (i, end - i);

                result += word == "true" || word == "false" || word == "null" ? word : '"' + word + '"';
                i = end;
            }

            return result;
        }

        /// The text as a value of the same kind as the current one.
        Json parse_like (const Json & current, const std::string & text)
        {
            if (current.is_string  ()) return text;

            // A link to an entity, or a material: an object with one value, written without the braces.
            if (current.is_object () && current.size () == 1 && !text.starts_with ('{'))
            {
                return Json{ { current.begin ().key (), parse_like (current.begin ().value (), text) } };
            }
            if (current.is_boolean ()) return Console::to_bool (text);

            // Curves and gradients are written as they are in the files.
            if (current.is_object () || (current.is_array () && !current.empty () && current[0].is_array ())) return Json::parse (quote_words (text));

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
            std::size_t dot = path.find ('.');

            // A script that is a file has a dot in its name: "scripts/door.lua.speed".
            const std::string_view extension = ".lua";
            const std::size_t      found     = path.find (extension);
            const std::size_t      end       = found == std::string::npos ? std::string::npos : found + extension.size ();

            if (end == path.size () || (end != std::string::npos && path[end] == '.')) dot = end < path.size () ? end : std::string::npos;

            return { path.substr (0, dot), dot == std::string::npos ? "" : path.substr (dot + 1) };
        }

    }

    std::string Scene::get_property (Entity entity, const std::string & property) const
    {
        const auto [type, field] = split_path (property);

        const Json object = fields_of (get_context (), entity, type);

        return field.empty () ? object.dump () : field_of (object, field).dump ();
    }

    void Scene::set_property (Entity entity, const std::string & property, const std::string & value)
    {
        const Scene_Context context = get_context ();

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

    std::string Scene::values_of (Entity entity) const
    {
        return components_to_json (get_context (), entity, [this] (Entity other) { return registry.valid (other) ? int(entity::index_of (other)) : -1; }).dump ();
    }

    void Scene::share_changes (Entity entity, const std::string & before_text, const std::vector< Entity > & others)
    {
        const std::string now_text = values_of (entity);

        if (now_text == before_text) return;

        const Scene_Context context = get_context ();
        const Json          now     = Json::parse (now_text), before = Json::parse (before_text);

        std::unordered_map< int, Entity > by_index;
        registry.each ([&] (Entity other) { by_index.emplace (int(entity::index_of (other)), other); });

        const auto share = [&] (const std::string & type, const Json & values, const Json & old)
        {
            const Json names = changed_fields (values, old);

            if (names.empty ()) return;

            for (const Entity other : others)
            {
                if (other == entity || !registry.valid (other)) continue;

                Json        theirs = Json::object ();
                Json_Writer writer (theirs, resources);

                if (!visit_type (context, other, type, writer)) continue;

                Json change = take_fields (values, names);

                for (auto & [name, value] : change.items ())
                {
                    // One axis of a position. Not of a rotation: its four numbers go together.
                    const bool by_parts = value.is_array () && (value.size () == 2 || value.size () == 3) && value[0].is_number ()
                                       && old   .contains (name) && old   [name].size () == value.size ()
                                       && theirs.contains (name) && theirs[name].size () == value.size ();

                    if (by_parts) for (std::size_t i = 0; i < value.size (); ++i) if (value[i] == old[name][i]) value[i] = theirs[name][i];
                }

                Json_Reader reader (change, resources, [&] (int index)
                {
                    const auto found = by_index.find (index);
                    return found != by_index.end () ? found->second : null_entity;
                });

                visit_type (context, other, type, reader);
            }
        };

        for (const auto & [name, values] : now.items ())
        {
            if (!before.contains (name)) continue;

            if (!values.is_array ()) { share (name, values, before[name]); continue; }

            // The scripts.
            for (std::size_t i = 0; i < std::min (values.size (), before[name].size ()); ++i)
            {
                if (values[i]["type"] == before[name][i]["type"]) share (values[i]["type"].get< std::string >(), values[i], before[name][i]);
            }
        }
    }

    Entity Scene::find (const std::string & name) const
    {
        Entity found = null_entity;

        registry.each ([&] (Entity entity)
        {
            const Name * label = registry.try_get< Name >(entity);

            // A folder called as an object would be found instead of it.
            if (found == null_entity && label && label->value == name && !registry.has< Scene_Folder >(entity)) found = entity;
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

    std::vector< Entity > everything_under (Registry & registry, Entity root)
    {
        std::unordered_map< Entity, std::vector< Entity > > children;

        registry.view< Transform >().each ([&] (Entity entity, const Transform & transform) { if (transform.parent != null_entity) children[transform.parent].push_back (entity); });

        std::vector< Entity        > branch { root };
        std::unordered_set< Entity > seen   { root };

        for (std::size_t i = 0; i < branch.size (); ++i)
        {
            for (const Entity child : children[branch[i]]) if (seen.insert (child).second) branch.push_back (child);
        }

        return branch;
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

        // The parts of a prefab are always under its root: one that goes out is no longer a part.

        if (is_prefab_part (registry, child))
        {
            const Entity root  = place_of (registry, child).root;
            Entity       above = parent;

            for (int depth = 0; depth < 64 && above != root && registry.has< Transform >(above); ++depth) above = registry.get< Transform >(above).parent;

            if (above != root) release_parts (registry, everything_under (registry, child));
        }

        const Transform * new_parent = registry.try_get< Transform >(parent);
        const glm::mat4   matrix     = new_parent ? glm::inverse (new_parent->world) * transform->world : transform->world;

        transform->parent   = new_parent ? parent : null_entity;
        transform->position = glm::vec3(matrix[3]);
        transform->scale    = { glm::length (glm::vec3(matrix[0])), glm::length (glm::vec3(matrix[1])), glm::length (glm::vec3(matrix[2])) };

        // What is inside another object goes where that one is, and not in a folder of its own.
        if (new_parent && registry.has< In_Folder >(child)) registry.remove< In_Folder >(child);

        for (int axis = 0; axis < 3; ++axis) if (transform->scale[axis] <= 0.f) return;

        transform->rotation = glm::normalize (glm::quat_cast (glm::mat3(glm::vec3(matrix[0]) / transform->scale.x,
                                                                        glm::vec3(matrix[1]) / transform->scale.y,
                                                                        glm::vec3(matrix[2]) / transform->scale.z)));
    }

    void destroy_branch (Registry & registry, Entity root)
    {
        for (const Entity entity : everything_under (registry, root)) if (registry.valid (entity)) registry.destroy (entity);
    }

}
