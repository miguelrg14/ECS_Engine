// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

// The components of an object, seen through the reflect of each type.

#include "Lua_State.hpp"
#include "../scene/Json_Archive.hpp"

#include "components/Name.hpp"
#include "components/Transform.hpp"
#include "ecs/Registry.hpp"
#include "resources/Resource_Manager.hpp"
#include "scene/Scene.hpp"
#include "scene/Type_Registry.hpp"
#include "scripting/Lua_Script.hpp"
#include "scripting/Script_Component.hpp"

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

namespace engine
{

    namespace
    {

        /// Reads or writes, between Lua and a reflect, one field by its name or all of them.
        class Lua_Archive final : public Archive
        {
        public:

            enum class Mode
            {
                get,            // pushes the field called `wanted`
                set,            // takes it from the value at `index`
                get_all,        // puts every field in the table at `index`
                set_all,        // takes from the table at `index` the ones that it has
                list            // only the names
            };

            lua_State                * lua;
            Mode                       mode;
            std::string                wanted;
            std::string                owner;       // of the fields, for the messages
            int                        index = 0;
            bool                       found = false;
            std::vector< std::string > names;

            Lua_Archive (lua_State * given_lua, Mode given_mode, std::string given_owner, int given_index = 0, std::string given_wanted = {})
            :
                lua   (given_lua),
                mode  (given_mode),
                wanted(std::move(given_wanted)),
                owner (std::move(given_owner)),
                index (given_index ? lua_absindex (given_lua, given_index) : 0)
            {
            }

            void field (const char * name, bool & value) override
            {
                visit (name, [&] { lua_pushboolean (lua, value); },
                             [&] (int at) { require (name, lua_type (lua, at) == LUA_TBOOLEAN, "true or false"); value = lua_toboolean (lua, at) != 0; });
            }

            void field (const char * name, int & value) override
            {
                visit (name, [&] { lua_pushinteger (lua, value); },
                             [&] (int at) { value = int(std::llround (number (name, at))); });
            }

            void field (const char * name, float & value) override
            {
                visit (name, [&] { lua_pushnumber (lua, value); },
                             [&] (int at) { value = float(number (name, at)); });
            }

            void field (const char * name, std::string & value) override
            {
                visit (name, [&] { lua_pushlstring (lua, value.data (), value.size ()); },
                             [&] (int at) { value = text (name, at); });
            }

            void field (const char * name, glm::vec2 & value) override
            {
                visit (name, [&] { push_vec2 (lua, value.x, value.y); },
                             [&] (int at)
                             {
                                 const Lua_Box & boxed = box (name, at, Lua_Box::Kind::vec2, "a vec2");
                                 value = { boxed.v[0], boxed.v[1] };
                             });
            }

            void field (const char * name, glm::vec3 & value) override
            {
                visit (name, [&] { push_vec3 (lua, value.x, value.y, value.z); },
                             [&] (int at)
                             {
                                 const Lua_Box & boxed = box (name, at, Lua_Box::Kind::vec3, "a vec3");
                                 value = { boxed.v[0], boxed.v[1], boxed.v[2] };
                             });
            }

            void field (const char * name, glm::quat & value) override
            {
                visit (name, [&] { push_quat (lua, value.x, value.y, value.z, value.w); },
                             [&] (int at)
                             {
                                 const Lua_Box & boxed = box (name, at, Lua_Box::Kind::quat, "a quat");
                                 value = glm::quat (boxed.v[3], boxed.v[0], boxed.v[1], boxed.v[2]);
                             });
            }

            void field (const char * name, std::vector< glm::vec3 > & value) override
            {
                Script_Field form;
                form.kind = Script_Field::Kind::points;

                visit (name, [&] { push_value (lua, form, value); },
                             [&] (int at)
                             {
                                 Script_Value read;
                                 require (name, read_value (lua, at, form, read), "a list of vec3");
                                 value = std::get< std::vector< glm::vec3 > >(std::move(read));
                             });
            }

            void field (const char * name, Curve    & ) override { unreadable (name); }
            void field (const char * name, Gradient & ) override { unreadable (name); }

            void field (const char * name, std::shared_ptr< Mesh     > & value) override { resource (name, value); }
            void field (const char * name, std::shared_ptr< Material > & value) override { resource (name, value); }
            void field (const char * name, std::shared_ptr< Model    > & value) override { resource (name, value); }
            void field (const char * name, std::shared_ptr< Sound    > & value) override { resource (name, value); }
            void field (const char * name, std::shared_ptr< Shader   > & value) override { resource (name, value); }
            void field (const char * name, std::shared_ptr< Font     > & value) override { resource (name, value); }
            void field (const char * name, std::shared_ptr< Animation_Graph > & value) override { resource (name, value); }

            void field (const char * name, std::shared_ptr< Texture > & value, Texture_Use use) override
            {
                resource (name, value, [use] (Json_Reader & reader, const char * key, std::shared_ptr< Texture > & target) { reader.field (key, target, use); });
            }

            void entity (const char * name, Entity & value) override
            {
                visit (name, [&]
                             {
                                 if (value == null_entity) lua_pushnil (lua);
                                 else                      push_entity (lua, value);
                             },
                             [&] (int at)
                             {
                                 Entity read = null_entity;
                                 require (name, lua_isnil (lua, at) || to_entity (lua, at, read), "an object or nil");
                                 value = read;
                             });
            }

            void choice (const char * name, int & value, const std::vector< const char * > & options) override
            {
                visit (name, [&]
                             {
                                 if (value >= 0 && value < int(options.size ())) lua_pushstring (lua, options[std::size_t(value)]);
                                 else                                            lua_pushnil    (lua);
                             },
                             [&] (int at)
                             {
                                 const std::string chosen = text (name, at);
                                 std::string       all;

                                 for (std::size_t i = 0; i < options.size (); ++i)
                                 {
                                     if (chosen == options[i]) { value = int(i); return; }

                                     all += (i ? ", " : "") + std::string(options[i]);
                                 }

                                 throw std::runtime_error ("'" + std::string(name) + "' of " + owner + " is one of: " + all);
                             });
            }

        private:

            template< typename Get, typename Set >
            void visit (const char * name, Get && get, Set && set)
            {
                switch (mode)
                {
                    case Mode::get:

                        if (!found && wanted == name) { found = true; get (); }
                        break;

                    case Mode::set:

                        if (!found && wanted == name) { found = true; set (index); }
                        break;

                    case Mode::get_all:

                        get ();
                        lua_setfield (lua, index, name);
                        break;

                    case Mode::set_all:
                    {
                        lua_pushstring (lua, name);

                        if (lua_rawget (lua, index) != LUA_TNIL) set (lua_gettop (lua));

                        lua_pop (lua, 1);
                        break;
                    }

                    case Mode::list: break;
                }

                names.emplace_back (name);
            }

            void require (const char * name, bool good, const char * what) const
            {
                if (!good) throw std::runtime_error ("'" + std::string(name) + "' of " + owner + " is " + what);
            }

            double number (const char * name, int at) const
            {
                require (name, lua_type (lua, at) == LUA_TNUMBER && std::isfinite (lua_tonumber (lua, at)), "a number");
                return lua_tonumber (lua, at);
            }

            std::string text (const char * name, int at) const
            {
                require (name, lua_type (lua, at) == LUA_TSTRING, "a text");

                std::size_t        size = 0;
                const char * const read = lua_tolstring (lua, at, &size);

                return std::string(read, size);
            }

            const Lua_Box & box (const char * name, int at, Lua_Box::Kind kind, const char * what) const
            {
                const Lua_Box * found_box = to_box (lua, at);

                require (name, found_box && found_box->kind == kind, what);

                return *found_box;
            }

            void unreadable (const char * name)
            {
                const auto refuse = [&] () { throw std::runtime_error ("'" + std::string(name) + "' of " + owner + " cannot be read or written by scripts yet"); };

                visit (name, [&] { if (mode == Mode::get) refuse (); lua_pushnil (lua); }, [&] (int) { refuse (); });
            }

            /// Assets are their paths, or their names, as in the files of scenes.
            template< typename Resource, typename Read >
            void resource (const char * name, std::shared_ptr< Resource > & value, Read && read)
            {
                Resource_Manager * const resources = state_of (lua).resources;

                visit (name, [&]
                             {
                                 const std::string key = value && resources ? resources->name_of (*value) : std::string{};

                                 if (key.empty ()) lua_pushnil    (lua);
                                 else              lua_pushstring (lua, key.c_str ());
                             },
                             [&] (int at)
                             {
                                 if (lua_isnil (lua, at)) { value.reset (); return; }

                                 const std::string key = text (name, at);
                                 const Json        one = { { name, key } };
                                 Json_Reader       reader (one, resources);

                                 read (reader, name, value);
                             });
            }

            template< typename Resource >
            void resource (const char * name, std::shared_ptr< Resource > & value)
            {
                resource (name, value, [] (Json_Reader & reader, const char * key, std::shared_ptr< Resource > & target) { reader.field (key, target); });
            }

        };

        // --------------------------------------------------------------------

        Lua_Runtime::State & playing (lua_State * lua)
        {
            Lua_Runtime::State & state = state_of (lua);

            if (!state.registry || !state.types) throw std::runtime_error ("there is no scene");

            return state;
        }

        Entity living (lua_State * lua, Entity entity)
        {
            if (!playing (lua).registry->valid (entity)) throw std::runtime_error ("this object does not exist any more");

            return entity;
        }

        std::string name_of_object (Registry & registry, Entity entity)
        {
            const Name * name = registry.try_get< Name >(entity);

            return name ? name->value : std::string{};
        }

        /// The number in the types of a component that scripts can reach.
        int type_at (lua_State * lua, int argument)
        {
            const Type_Registry & types = *playing (lua).types;
            const char * const    name  = luaL_checkstring (lua, argument);
            std::string           all;

            for (std::size_t i = 0; i < types.components ().size (); ++i)
            {
                const auto & type = types.components ()[i];

                if (!type.is_offered) continue;
                if (type.name == name) return int(i);

                all += (all.empty () ? "" : ", ") + type.name;
            }

            throw std::runtime_error ("there is no component '" + std::string(name) + "'. There are: " + all);
        }

        /// The transform has its own way, which is faster.
        void push_component (lua_State * lua, Entity entity, int type)
        {
            if (playing (lua).types->components ()[std::size_t(type)].name == "Transform") { push_transform (lua, entity); return; }

            Lua_Box * const box = push_box (lua, Lua_Box::Kind::component);

            box->entity = entity;
            box->type   = type;
        }

        /// Shows the component, and what it has that is not saved, to the archive.
        void visit_component (Lua_Runtime::State & state, const Type_Registry::Component_Type & type, Entity entity, Lua_Archive & archive)
        {
            type.visit (*state.registry, entity, archive);

            if (type.state && (!archive.found || archive.mode == Lua_Archive::Mode::list)) type.state (*state.registry, entity, archive);
        }

        const Type_Registry::Component_Type & component_at (lua_State * lua, Entity & entity)
        {
            const Lua_Box * box = to_box (lua, 1);

            if (!box || box->kind != Lua_Box::Kind::component) luaL_typeerror (lua, 1, "component");

            entity = living (lua, box->entity);

            Lua_Runtime::State & state = playing (lua);
            const auto         & type  = state.types->components ()[std::size_t(box->type)];

            if (!type.has (*state.registry, entity))
            {
                throw std::runtime_error ("the object '" + name_of_object (*state.registry, entity) + "' has no " + type.name + " any more");
            }

            return type;
        }

        [[noreturn]] void no_field (lua_State * lua, const Type_Registry::Component_Type & type, Entity entity, const std::string & key)
        {
            Lua_Archive listed (lua, Lua_Archive::Mode::list, type.name);

            visit_component (playing (lua), type, entity, listed);

            std::string all;

            for (const std::string & name : listed.names) all += (all.empty () ? "" : ", ") + name;

            throw std::runtime_error (type.name + " has nothing called '" + key + "'. It has: " + all);
        }

        int component_index (lua_State * lua)
        {
            const char * const key    = luaL_checkstring (lua, 2);
            Entity             entity = null_entity;
            const auto       & type   = component_at (lua, entity);

            Lua_Archive archive (lua, Lua_Archive::Mode::get, type.name, 0, key);

            visit_component (playing (lua), type, entity, archive);

            if (!archive.found) no_field (lua, type, entity, key);

            return 1;
        }

        int component_newindex (lua_State * lua)
        {
            const char * const key    = luaL_checkstring (lua, 2);
            Entity             entity = null_entity;
            const auto       & type   = component_at (lua, entity);

            Lua_Archive archive (lua, Lua_Archive::Mode::set, type.name, 3, key);

            visit_component (playing (lua), type, entity, archive);

            if (!archive.found) no_field (lua, type, entity, key);

            return 0;
        }

        // --------------------------------------------------------------------
        // What is asked of an object, with ':'

        Entity object_at (lua_State * lua, int index)
        {
            Entity entity = null_entity;

            if (!to_entity (lua, index, entity)) luaL_typeerror (lua, index, "object (call it with ':')");

            return living (lua, entity);
        }

        int object_get (lua_State * lua)
        {
            const Entity entity = object_at (lua, 1);
            const int    type   = type_at (lua, 2);

            Lua_Runtime::State & state = playing (lua);

            if (!state.types->components ()[std::size_t(type)].has (*state.registry, entity)) lua_pushnil (lua);
            else push_component (lua, entity, type);

            return 1;
        }

        int object_has (lua_State * lua)
        {
            const Entity entity = object_at (lua, 1);
            const int    type   = type_at (lua, 2);

            Lua_Runtime::State & state = playing (lua);

            lua_pushboolean (lua, state.types->components ()[std::size_t(type)].has (*state.registry, entity));
            return 1;
        }

        int object_add (lua_State * lua)
        {
            const Entity entity = object_at (lua, 1);
            const int    type   = type_at (lua, 2);

            Lua_Runtime::State & state = playing (lua);

            state.types->components ()[std::size_t(type)].add (*state.registry, entity);
            push_component (lua, entity, type);
            return 1;
        }

        int object_remove (lua_State * lua)
        {
            const Entity entity = object_at (lua, 1);
            const int    type   = type_at (lua, 2);

            Lua_Runtime::State & state = playing (lua);
            const auto         & found = state.types->components ()[std::size_t(type)];

            if (found.name == "Transform" || found.name == "Name") throw std::runtime_error ("every object needs its " + found.name);

            if (found.has (*state.registry, entity)) found.remove (*state.registry, entity);

            return 0;
        }

        int object_children (lua_State * lua)
        {
            const Entity entity = object_at (lua, 1);

            const std::vector< Entity > children = children_of (*playing (lua).registry, entity);

            lua_createtable (lua, int(children.size ()), 0);

            for (std::size_t i = 0; i < children.size (); ++i)
            {
                push_entity (lua, children[i]);
                lua_rawseti (lua, -2, lua_Integer(i + 1));
            }

            return 1;
        }

        /// The name of a file without its folders and its ending.
        std::string stem_of (const std::string & file)
        {
            const std::size_t start = file.find_last_of ('/') + 1;                  // 0 without '/'
            const std::size_t end   = file.find_last_of ('.');

            return file.substr (start, end == std::string::npos || end < start ? std::string::npos : end - start);
        }

        /// The table of a script of the object: its self. "door" or "scripts/door.lua".
        int object_script (lua_State * lua)
        {
            const Entity      entity = object_at (lua, 1);
            const std::string name   = luaL_checkstring (lua, 2);

            Lua_Runtime::State & state = playing (lua);

            // The scripts do not move, but their component can when a file is read: it is found first.
            Lua_Script * found = nullptr;

            if (Script_Component * component = state.registry->try_get< Script_Component >(entity))
            {
                for (const auto & script : component->scripts)
                {
                    auto * one = dynamic_cast< Lua_Script * >(script.get ());

                    if (one && (one->get_file () == name || stem_of (one->get_file ()) == name)) { found = one; break; }
                }
            }

            lua_State * const before = state.active;

            state.active = lua;                             // the table is made on the stack that asks

            const bool made = found && found->push_table (entity);

            state.active = before;

            if (!made) lua_pushnil (lua);

            return 1;
        }

    }

    // ------------------------------------------------------------------------

    namespace
    {

        constexpr std::pair< const char *, lua_CFunction > object_methods[]
        {
            { "get",    &guarded< object_get    > }, { "has",      &guarded< object_has      > },
            { "add",    &guarded< object_add    > }, { "remove",   &guarded< object_remove   > },
            { "script", &guarded< object_script > }, { "children", &guarded< object_children > },
        };

    }

    void note_object_names (std::set< std::string > & names)
    {
        for (const auto & each : object_methods) names.insert (std::string("object:") + each.first);
    }

    int object_method (lua_State * lua)
    {
        const char * const key = lua_tostring (lua, 2);

        for (const auto & [name, function] : object_methods)
        {
            if (std::strcmp (key, name) == 0) { lua_pushcfunction (lua, function); return 1; }
        }

        return 0;
    }

    void open_objects (lua_State * lua)
    {
        lua_createtable   (lua, 0, 3);
        lua_pushcfunction (lua, &guarded< component_index    >); lua_setfield (lua, -2, "__index");
        lua_pushcfunction (lua, &guarded< component_newindex >); lua_setfield (lua, -2, "__newindex");
        lua_pushboolean   (lua, 0);                              lua_setfield (lua, -2, "__metatable");

        state_of (lua).metas[int(Lua_Box::Kind::component)] = luaL_ref (lua, LUA_REGISTRYINDEX);
    }

    void event_to_table (lua_State * lua, const std::function< void (Archive &) > & visit)
    {
        Lua_Archive archive (lua, Lua_Archive::Mode::get_all, "the event", -1);

        visit (archive);
    }

    void event_from_table (lua_State * lua, int index, const std::string & event, const std::function< void (Archive &) > & describe,
                           const std::function< void (Archive &) > & publish)
    {
        index = lua_absindex (lua, index);

        Lua_Archive archive (lua, Lua_Archive::Mode::set_all, "the event " + event, index);

        // A name that the event does not have is a mistake of writing, before it is sent.
        Lua_Archive listed (lua, Lua_Archive::Mode::list, "the event " + event);

        describe (listed);

        lua_pushnil (lua);

        while (lua_next (lua, index))
        {
            lua_pop (lua, 1);

            const std::string key = lua_type (lua, -1) == LUA_TSTRING ? lua_tostring (lua, -1) : "?";

            if (std::ranges::find (listed.names, key) == listed.names.end ())
            {
                std::string all;

                for (const std::string & name : listed.names) all += (all.empty () ? "" : ", ") + name;

                throw std::runtime_error ("the event " + event + " has nothing called '" + key + "'. It has: " + all);
            }
        }

        publish (archive);
    }

}
