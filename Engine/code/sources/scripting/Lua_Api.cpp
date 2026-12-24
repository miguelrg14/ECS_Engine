// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

// What a script can use: the sandbox, objects, transforms, the input, and what declares a field.

#include "Lua_State.hpp"

#include "components/Name.hpp"
#include "components/Transform.hpp"
#include "core/Input.hpp"
#include "core/Log.hpp"
#include "ecs/Registry.hpp"
#include "editor/Asset_List.hpp"

#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/matrix.hpp>
#include <glm/trigonometric.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <utility>

namespace engine
{

    namespace
    {

        /// The most items that a single call of the table library goes through: it cannot be stopped.
        constexpr lua_Integer most_items = 10'000'000;

        constexpr std::pair< const char *, Asset_Type > asset_kinds[]
        {
            { "sound", Asset_Type::sound }, { "prefab",   Asset_Type::prefab   }, { "texture", Asset_Type::texture },
            { "model", Asset_Type::model }, { "material", Asset_Type::material }, { "scene",   Asset_Type::scene   },
            { "animation", Asset_Type::animation },
        };

        /// What can be read of an object after a dot.
        constexpr const char * object_values[] { "name", "is_alive", "transform", "parent" };

        // --------------------------------------------------------------------
        // Objects

        Registry & registry_of (lua_State * lua)
        {
            Registry * registry = state_of (lua).registry;

            if (!registry) throw std::runtime_error ("there is no scene");

            return *registry;
        }

        std::string name_of_entity (Registry & registry, Entity entity)
        {
            const Name * name = registry.try_get< Name >(entity);

            return name ? name->value : std::string{};
        }

        Entity living (lua_State * lua, Entity entity)
        {
            if (!registry_of (lua).valid (entity)) throw std::runtime_error ("this object does not exist any more");

            return entity;
        }

        int entity_index (lua_State * lua)
        {
            Entity entity = null_entity;
            to_entity (lua, 1, entity);

            const char * const key = luaL_checkstring (lua, 2);

            // The only one that can be asked of a dead object.
            if (std::strcmp (key, "is_alive") == 0) { lua_pushboolean (lua, registry_of (lua).valid (entity)); return 1; }

            living (lua, entity);

            if (std::strcmp (key, "name") == 0)
            {
                lua_pushstring (lua, name_of_entity (registry_of (lua), entity).c_str ());
                return 1;
            }

            if (std::strcmp (key, "transform") == 0) { push_transform (lua, entity); return 1; }

            if (std::strcmp (key, "parent") == 0)
            {
                const Transform * transform = registry_of (lua).try_get< Transform >(entity);

                if (transform && registry_of (lua).valid (transform->parent)) push_entity (lua, transform->parent);
                else                                                          lua_pushnil (lua);

                return 1;
            }

            if (object_method (lua)) return 1;

            return luaL_error (lua, "an object has nothing called '%s': it has name, is_alive, transform, parent, "
                                    "children, get, has, add, remove and script", key);
        }

        int entity_newindex (lua_State * lua)
        {
            return luaL_error (lua, "'%s' of an object cannot be written", luaL_tolstring (lua, 2, nullptr));
        }

        int entity_to_text (lua_State * lua)
        {
            Entity entity = null_entity;
            to_entity (lua, 1, entity);

            Registry & registry = registry_of (lua);

            if (registry.valid (entity)) lua_pushfstring (lua, "object '%s'", name_of_entity (registry, entity).c_str ());
            else                         lua_pushliteral (lua, "object that does not exist");

            return 1;
        }

        // --------------------------------------------------------------------
        // Transforms. The key is turned into a number by a table: it is what is used most.

        enum Part { position = 1, rotation, scale, angles, world_position, forward, right, up };

        Transform & transform_at (lua_State * lua, int index)
        {
            const Lua_Box * box = to_box (lua, index);

            if (!box || box->kind != Lua_Box::Kind::transform) luaL_typeerror (lua, index, "transform (call it with ':')");

            Registry  & registry  = registry_of (lua);
            Transform * transform = registry.try_get< Transform >(living (lua, box->entity));

            if (!transform) throw std::runtime_error ("the object '" + name_of_entity (registry, box->entity) + "' has no transform");

            return *transform;
        }

        glm::vec3 vec3_at (lua_State * lua, int index)
        {
            const Lua_Box * box = to_box (lua, index);

            if (!box || box->kind != Lua_Box::Kind::vec3) luaL_typeerror (lua, index, "vec3");

            return { box->v[0], box->v[1], box->v[2] };
        }

        void push (lua_State * lua, const glm::vec3 & v) { push_vec3 (lua, v.x, v.y, v.z); }

        int transform_index (lua_State * lua)
        {
            lua_pushvalue (lua, 2);

            const int type = lua_rawget (lua, lua_upvalueindex (1));

            if (type == LUA_TFUNCTION) return 1;            // a method

            if (type != LUA_TNUMBER)
            {
                return luaL_error (lua, "a transform has nothing called '%s'", luaL_tolstring (lua, 2, nullptr));
            }

            const Part        part      = Part(lua_tointeger (lua, -1));
            const Transform & transform = transform_at (lua, 1);

            switch (part)
            {
                case position:       push (lua, transform.position); break;
                case scale:          push (lua, transform.scale);    break;
                case rotation:       push_quat (lua, transform.rotation.x, transform.rotation.y, transform.rotation.z, transform.rotation.w); break;
                case angles:         push (lua, glm::degrees (glm::eulerAngles (transform.rotation))); break;
                case world_position: push (lua, transform.get_world_position ()); break;
                case forward:        push (lua, transform.get_forward ()); break;
                case right:          push (lua, transform.get_right ());   break;
                case up:             push (lua, transform.get_up ());      break;
            }

            return 1;
        }

        int transform_newindex (lua_State * lua)
        {
            lua_pushvalue (lua, 2);

            const Part        part  = lua_rawget (lua, lua_upvalueindex (1)) == LUA_TNUMBER ? Part(lua_tointeger (lua, -1)) : Part(0);
            const char * const name = luaL_tolstring (lua, 2, nullptr);
            Transform &       transform = transform_at (lua, 1);

            if      (part == position) transform.position = vec3_at (lua, 3);
            else if (part == scale)    transform.scale    = vec3_at (lua, 3);
            else if (part == angles)   transform.set_euler_degrees (vec3_at (lua, 3));
            else if (part == rotation)
            {
                const Lua_Box * box = to_box (lua, 3);

                if (!box || box->kind != Lua_Box::Kind::quat) luaL_typeerror (lua, 3, "quat");

                transform.rotation = glm::quat (box->v[3], box->v[0], box->v[1], box->v[2]);
            }
            else return luaL_error (lua, "'%s' of a transform cannot be written", name);

            return 0;
        }

        int transform_move (lua_State * lua)
        {
            transform_at (lua, 1).position += vec3_at (lua, 2);
            return 0;
        }

        int transform_turn (lua_State * lua)
        {
            Transform     & transform = transform_at (lua, 1);
            const glm::vec3 axis      = vec3_at (lua, 2);
            const float     degrees   = float(luaL_checknumber (lua, 3));

            if (glm::length (axis) > 0.f) transform.rotation = glm::normalize (glm::angleAxis (glm::radians (degrees), glm::normalize (axis)) * transform.rotation);

            return 0;
        }

        int transform_look_at (lua_State * lua)
        {
            Transform & transform = transform_at (lua, 1);
            glm::vec3   point     = vec3_at (lua, 2);

            // The point is in the world, and the rotation is inside the parent.
            if (const Transform * parent = registry_of (lua).try_get< Transform >(transform.parent))
            {
                point = glm::vec3(glm::inverse (parent->world) * glm::vec4(point, 1.f));
            }

            const glm::vec3 way = point - transform.position;

            if (glm::length (way) < 1e-5f) return 0;

            const glm::vec3 to   = glm::normalize (way);
            const glm::vec3 over = std::abs (to.y) > 0.999f ? glm::vec3(0.f, 0.f, 1.f) : glm::vec3(0.f, 1.f, 0.f);

            transform.rotation = glm::quatLookAt (to, over);
            return 0;
        }

        // --------------------------------------------------------------------
        // Input

        const Input & input_of (lua_State * lua)
        {
            const Input * input = state_of (lua).input;

            if (!input) throw std::runtime_error ("there is no input");

            return *input;
        }

        int input_is_down      (lua_State * lua) { lua_pushboolean (lua, input_of (lua).is_down      (luaL_checkstring (lua, 1))); return 1; }
        int input_was_pressed  (lua_State * lua) { lua_pushboolean (lua, input_of (lua).was_pressed  (luaL_checkstring (lua, 1))); return 1; }
        int input_was_released (lua_State * lua) { lua_pushboolean (lua, input_of (lua).was_released (luaL_checkstring (lua, 1))); return 1; }
        int input_is_menu_open (lua_State * lua) { lua_pushboolean (lua, input_of (lua).is_menu_open ()); return 1; }

        int input_direction (lua_State * lua)
        {
            const glm::vec2 way = input_of (lua).get_direction (std::string_view(luaL_checkstring (lua, 1)));

            push_vec2 (lua, way.x, way.y);
            return 1;
        }

        int input_mouse_delta (lua_State * lua)
        {
            const glm::ivec2 delta = input_of (lua).get_mouse_delta ();

            push_vec2 (lua, float(delta.x), float(delta.y));
            return 1;
        }

        // --------------------------------------------------------------------
        // Others

        std::string join_arguments (lua_State * lua)
        {
            std::string text;

            for (int i = 1, count = lua_gettop (lua); i <= count; ++i)
            {
                std::size_t        size = 0;
                const char * const part = luaL_tolstring (lua, i, &size);

                if (i > 1) text += ' ';

                text.append (part, std::min (size, std::size_t(4000)));
                lua_pop (lua, 1);

                if (text.size () > 4000) { text.resize (4000); text += "..."; break; }
            }

            return text;
        }

        int log_line  (lua_State * lua) { log_info    ("%s", join_arguments (lua).c_str ()); return 0; }
        int warn_line (lua_State * lua) { log_warning ("%s", join_arguments (lua).c_str ()); return 0; }

        int time_now (lua_State * lua) { lua_pushnumber (lua, state_of (lua).time); return 1; }

        int random_number (lua_State * lua)
        {
            std::mt19937 & random = state_of (lua).random;

            if (lua_gettop (lua) == 0) { lua_pushnumber (lua, std::uniform_real_distribution< double >(0.0, 1.0)(random)); return 1; }

            if (lua_isinteger (lua, 1) && lua_isinteger (lua, 2))
            {
                const lua_Integer from = lua_tointeger (lua, 1), to = lua_tointeger (lua, 2);

                lua_pushinteger (lua, std::uniform_int_distribution< lua_Integer >(std::min (from, to), std::max (from, to))(random));
                return 1;
            }

            const double from = luaL_checknumber (lua, 1), to = luaL_checknumber (lua, 2);

            lua_pushnumber (lua, from + (to - from) * std::uniform_real_distribution< double >(0.0, 1.0)(random));
            return 1;
        }

        int math_clamp (lua_State * lua)
        {
            // Whole numbers stay whole, as with math.min and math.max.
            if (lua_isinteger (lua, 1) && lua_isinteger (lua, 2) && lua_isinteger (lua, 3))
            {
                lua_pushinteger (lua, std::min (std::max (lua_tointeger (lua, 1), lua_tointeger (lua, 2)), lua_tointeger (lua, 3)));
                return 1;
            }

            const double value = luaL_checknumber (lua, 1), low = luaL_checknumber (lua, 2), high = luaL_checknumber (lua, 3);

            lua_pushnumber (lua, std::min (std::max (value, low), high));
            return 1;
        }

        int math_lerp (lua_State * lua)
        {
            const double from = luaL_checknumber (lua, 1), to = luaL_checknumber (lua, 2), t = luaL_checknumber (lua, 3);

            lua_pushnumber (lua, from + (to - from) * t);
            return 1;
        }

        // --------------------------------------------------------------------
        // What would get out of the limits

        /// A finalizer runs where the limit of time cannot stop it.
        int set_metatable (lua_State * lua)
        {
            luaL_checktype (lua, 1, LUA_TTABLE);

            if (lua_type (lua, 2) == LUA_TTABLE)
            {
                lua_pushliteral (lua, "__gc");

                if (lua_rawget (lua, 2) != LUA_TNIL) return luaL_error (lua, "__gc is not available to scripts");

                lua_pop (lua, 1);
            }

            const int count = lua_gettop (lua);

            lua_pushvalue (lua, lua_upvalueindex (1));
            lua_insert    (lua, 1);
            lua_call      (lua, count, 1);
            return 1;
        }

        // When the time is up, the limit stops the script from inside the hook of Lua, and while it
        // lasts that thread has no hooks. Nothing of the script can run until a pcall gives them back:
        // that rules out the handler of xpcall and the __close of a coroutine that ended in an error.

        /// The end of xpcall: the handler is called here, after the error, and not while it happens.
        int finish_xpcall (lua_State * lua, int status, lua_KContext)
        {
            // handler, true, the results or the error
            if (status == LUA_OK || status == LUA_YIELD) return lua_gettop (lua) - 1;

            lua_pushboolean (lua, 0);
            lua_replace     (lua, 2);
            lua_pushvalue   (lua, 1);
            lua_insert      (lua, -2);
            lua_pcall       (lua, 1, 1, 0);
            return 2;
        }

        int safe_xpcall (lua_State * lua)
        {
            luaL_checktype (lua, 1, LUA_TFUNCTION);
            luaL_checktype (lua, 2, LUA_TFUNCTION);

            lua_pushvalue   (lua, 2);
            lua_insert      (lua, 1);
            lua_remove      (lua, 3);                       // handler, function, arguments
            lua_pushboolean (lua, 1);
            lua_insert      (lua, 2);

            return finish_xpcall (lua, lua_pcallk (lua, lua_gettop (lua) - 3, LUA_MULTRET, 0, 0, finish_xpcall), 0);
        }

        /// What coroutine.wrap gives. The one of Lua closes a coroutine that fails.
        int resume_wrapped (lua_State * lua)
        {
            lua_State * const thread = lua_tothread (lua, lua_upvalueindex (1));
            const int         count  = lua_gettop (lua);
            const int         before = lua_status (thread);
            lua_Debug         frame;

            const bool can_go_on = before == LUA_YIELD || (before == LUA_OK && !lua_getstack (thread, 0, &frame) && lua_gettop (thread) > 0);

            if (!can_go_on)                    return luaL_error (lua, "this coroutine cannot go on: it is running or it has ended");
            if (!lua_checkstack (thread, count)) return luaL_error (lua, "too many values for a coroutine");

            lua_xmove (lua, thread, count);

            int       results = 0;
            const int status  = lua_resume (thread, lua, count, &results);

            if (status == LUA_OK || status == LUA_YIELD)
            {
                luaL_checkstack (lua, results + 1, "too many results of a coroutine");
                lua_xmove       (thread, lua, results);
                return results;
            }

            lua_xmove (thread, lua, 1);                     // the error
            return lua_error (lua);
        }

        int safe_wrap (lua_State * lua)
        {
            luaL_checktype (lua, 1, LUA_TFUNCTION);

            lua_State * const thread = lua_newthread (lua);

            lua_pushvalue    (lua, 1);
            lua_xmove        (lua, thread, 1);
            lua_pushcclosure (lua, resume_wrapped, 1);
            return 1;
        }

        /// coroutine.close, with the function of Lua in the first upvalue.
        int safe_close (lua_State * lua)
        {
            lua_State * const thread = lua_tothread (lua, 1);

            luaL_argexpected (lua, thread, 1, "coroutine");

            const int status = lua_status (thread);

            if (status != LUA_OK && status != LUA_YIELD)
            {
                lua_pushboolean (lua, 0);
                lua_checkstack  (thread, 1);                // it can be full after the error
                lua_pushvalue   (thread, -1);
                lua_xmove       (thread, lua, 1);
                return 2;
            }

            lua_pushvalue (lua, lua_upvalueindex (1));
            lua_pushvalue (lua, 1);
            lua_call      (lua, 1, LUA_MULTRET);
            return lua_gettop (lua) - 1;
        }

        /// Passes the arguments on to the function of the first upvalue.
        int pass_on (lua_State * lua)
        {
            const int count = lua_gettop (lua);

            lua_pushvalue (lua, lua_upvalueindex (1));
            lua_insert    (lua, 1);
            lua_call      (lua, count, LUA_MULTRET);
            return lua_gettop (lua);
        }

        /// Repeating nothing many times is a loop inside C that nothing can stop.
        int string_rep (lua_State * lua)
        {
            std::size_t size = 0, separator = 0;

            luaL_checklstring (lua, 1, &size);
            if (!lua_isnoneornil (lua, 3)) luaL_checklstring (lua, 3, &separator);

            if (size == 0 && separator == 0) { lua_pushliteral (lua, ""); return 1; }

            return pass_on (lua);
        }

        int table_move (lua_State * lua)
        {
            const lua_Integer first = luaL_checkinteger (lua, 2), last = luaL_checkinteger (lua, 3);

            if (last >= first && (first < -most_items || last - first > most_items)) return luaL_error (lua, "table.move: too many items");

            return pass_on (lua);
        }

        int table_resize (lua_State * lua)                  // insert and remove
        {
            luaL_checktype (lua, 1, LUA_TTABLE);

            const lua_Integer length = luaL_len (lua, 1);

            if (length < 0 || length > most_items) return luaL_error (lua, "the table says that it has too many items");

            return pass_on (lua);
        }

        void wrap (lua_State * lua, int table, const char * name, lua_CFunction function)
        {
            lua_getfield      (lua, table, name);
            lua_pushcclosure  (lua, function, 1);
            lua_setfield      (lua, table, name);
        }

        // --------------------------------------------------------------------
        // Fields

        /// The table that says how a field is: { kind, value, ... }.
        void new_spec (lua_State * lua, Script_Field::Kind kind)
        {
            lua_createtable (lua, 0, 4);

            lua_pushinteger (lua, int(kind));
            lua_setfield    (lua, -2, "kind");

            lua_rawgeti      (lua, LUA_REGISTRYINDEX, state_of (lua).field_meta);
            lua_setmetatable (lua, -2);
        }

        int make_whole (lua_State * lua)
        {
            const lua_Number value = luaL_optnumber (lua, 1, 0);

            new_spec       (lua, Script_Field::Kind::whole);
            lua_pushnumber (lua, value);
            lua_setfield   (lua, -2, "value");
            return 1;
        }

        int make_range (lua_State * lua)
        {
            const lua_Number value = luaL_checknumber (lua, 1), low = luaL_checknumber (lua, 2), high = luaL_checknumber (lua, 3);

            if (!(high > low)) return luaL_error (lua, "range (value, smallest, largest): the largest has to be larger");

            new_spec       (lua, Script_Field::Kind::number);
            lua_pushnumber (lua, value); lua_setfield (lua, -2, "value");
            lua_pushnumber (lua, low);   lua_setfield (lua, -2, "min");
            lua_pushnumber (lua, high);  lua_setfield (lua, -2, "max");
            return 1;
        }

        int make_color (lua_State * lua)
        {
            const float r = float(luaL_optnumber (lua, 1, 1)), g = float(luaL_optnumber (lua, 2, 1)), b = float(luaL_optnumber (lua, 3, 1));

            new_spec     (lua, Script_Field::Kind::color);
            push_vec3    (lua, r, g, b);
            lua_setfield (lua, -2, "value");
            return 1;
        }

        int make_choice (lua_State * lua)
        {
            const int count = lua_gettop (lua);

            if (count == 0) return luaL_error (lua, "choice (\"first\", \"second\"...) needs at least one");

            new_spec        (lua, Script_Field::Kind::choice);
            lua_createtable (lua, count, 0);

            for (int i = 1; i <= count; ++i)
            {
                luaL_checktype (lua, i, LUA_TSTRING);
                lua_pushvalue  (lua, i);
                lua_rawseti    (lua, -2, i);
            }

            lua_setfield  (lua, -2, "options");
            lua_pushvalue (lua, 1);
            lua_setfield  (lua, -2, "value");
            return 1;
        }

        int make_object (lua_State * lua)
        {
            new_spec (lua, Script_Field::Kind::object);
            return 1;
        }

        int make_asset (lua_State * lua)
        {
            const char * const kind = luaL_checkstring (lua, 1);
            const char * const path = luaL_optstring (lua, 2, "");

            const auto found = std::ranges::find_if (asset_kinds, [kind] (const auto & each) { return std::strcmp (each.first, kind) == 0; });

            if (found == std::end (asset_kinds)) return luaL_error (lua, "asset: '%s' is not a kind. They are sound, prefab, texture, model, material and scene", kind);

            new_spec        (lua, Script_Field::Kind::asset);
            lua_pushstring  (lua, path);            lua_setfield (lua, -2, "value");
            lua_pushinteger (lua, int(found->second)); lua_setfield (lua, -2, "asset");
            return 1;
        }

        int make_points (lua_State * lua)
        {
            if (!lua_isnoneornil (lua, 1)) luaL_checktype (lua, 1, LUA_TTABLE);

            new_spec (lua, Script_Field::Kind::points);

            if (lua_istable (lua, 1)) lua_pushvalue (lua, 1);
            else                      lua_newtable (lua);

            lua_setfield (lua, -2, "value");
            return 1;
        }

    }

    // ------------------------------------------------------------------------

    void push_entity (lua_State * lua, Entity entity)
    {
        // One more than the handle: a null pointer is not an object.
        lua_pushlightuserdata (lua, reinterpret_cast< void * >(std::uintptr_t(entity) + 1u));
    }

    bool to_entity (lua_State * lua, int index, Entity & entity)
    {
        if (lua_type (lua, index) != LUA_TLIGHTUSERDATA) return false;

        entity = Entity(reinterpret_cast< std::uintptr_t >(lua_touserdata (lua, index)) - 1u);
        return true;
    }

    void push_transform (lua_State * lua, Entity entity) { push_box (lua, Lua_Box::Kind::transform)->entity = entity; }

    void push_value (lua_State * lua, const Script_Field & field, const Script_Value & value)
    {
        using Kind = Script_Field::Kind;

        if      (const bool        * flag   = std::get_if< bool        >(&value)) lua_pushboolean (lua, *flag);
        else if (const double      * number = std::get_if< double      >(&value))
        {
            if (field.kind == Kind::whole) lua_pushinteger (lua, lua_Integer(std::llround (*number)));
            else                           lua_pushnumber  (lua, *number);
        }
        else if (const std::string * text   = std::get_if< std::string >(&value)) lua_pushlstring (lua, text->data (), text->size ());
        else if (const glm::vec2   * two    = std::get_if< glm::vec2   >(&value)) push_vec2 (lua, two->x, two->y);
        else if (const glm::vec3   * three  = std::get_if< glm::vec3   >(&value)) push_vec3 (lua, three->x, three->y, three->z);
        else if (const glm::quat   * turn   = std::get_if< glm::quat   >(&value)) push_quat (lua, turn->x, turn->y, turn->z, turn->w);
        else if (const Script_Link * link   = std::get_if< Script_Link >(&value))
        {
            if (link->entity == null_entity) lua_pushnil (lua);
            else                             push_entity (lua, link->entity);
        }
        else if (const auto * list = std::get_if< std::vector< glm::vec3 > >(&value))
        {
            lua_createtable (lua, int(list->size ()), 0);

            for (std::size_t i = 0; i < list->size (); ++i)
            {
                push_vec3   (lua, (*list)[i].x, (*list)[i].y, (*list)[i].z);
                lua_rawseti (lua, -2, lua_Integer(i + 1));
            }
        }
        else lua_pushnil (lua);
    }

    bool read_value (lua_State * lua, int index, const Script_Field & field, Script_Value & value)
    {
        using Kind = Script_Field::Kind;

        index = lua_absindex (lua, index);

        const int       type = lua_type (lua, index);
        const Lua_Box * box  = to_box (lua, index);

        switch (field.kind)
        {
            case Kind::toggle:

                if (type != LUA_TBOOLEAN) return false;
                value = lua_toboolean (lua, index) != 0;
                return true;

            case Kind::number:
            case Kind::whole:

                if (type != LUA_TNUMBER || !std::isfinite (lua_tonumber (lua, index))) return false;
                value = field.kind == Kind::whole ? std::round (lua_tonumber (lua, index)) : lua_tonumber (lua, index);
                return true;

            case Kind::text:
            case Kind::choice:
            case Kind::asset:
            {
                // A null asset is an empty path.
                if (type == LUA_TNIL && field.kind == Kind::asset) { value = std::string{}; return true; }
                if (type != LUA_TSTRING) return false;

                std::size_t        size = 0;
                const char * const text = lua_tolstring (lua, index, &size);

                std::string read (text, size);

                if (field.kind == Kind::choice && std::ranges::find (field.options, read) == field.options.end ()) return false;

                value = std::move(read);
                return true;
            }

            case Kind::vec2:

                if (!box || box->kind != Lua_Box::Kind::vec2) return false;
                value = glm::vec2(box->v[0], box->v[1]);
                return true;

            case Kind::vec3:
            case Kind::color:

                if (!box || box->kind != Lua_Box::Kind::vec3) return false;
                value = glm::vec3(box->v[0], box->v[1], box->v[2]);
                return true;

            case Kind::rotation:

                if (!box || box->kind != Lua_Box::Kind::quat) return false;
                value = glm::quat (box->v[3], box->v[0], box->v[1], box->v[2]);
                return true;

            case Kind::object:
            {
                Script_Link link;

                if (type != LUA_TNIL && !to_entity (lua, index, link.entity)) return false;

                value = link;
                return true;
            }

            case Kind::points:
            {
                if (type != LUA_TTABLE) return false;

                const lua_Unsigned count = lua_rawlen (lua, index);

                if (count > 10'000) return false;

                std::vector< glm::vec3 > list;

                for (lua_Unsigned i = 1; i <= count; ++i)
                {
                    lua_rawgeti (lua, index, lua_Integer(i));

                    const Lua_Box * point = to_box (lua, -1);
                    const bool      good  = point && point->kind == Lua_Box::Kind::vec3;

                    if (good) list.emplace_back (point->v[0], point->v[1], point->v[2]);

                    lua_pop (lua, 1);

                    if (!good) return false;
                }

                value = std::move(list);
                return true;
            }
        }

        return false;
    }

    void open_api (lua_State * lua, int globals)
    {
        Lua_Runtime::State & state = state_of (lua);

        // What is taken away: reading files, compiled code, and what goes around the other rules.
        for (const char * name : { "dofile", "loadfile", "load", "collectgarbage", "rawset", "_G" })
        {
            lua_pushnil  (lua);
            lua_setfield (lua, globals, name);
        }

        wrap (lua, globals, "setmetatable", &guarded< set_metatable >);

        lua_pushcfunction (lua, safe_xpcall);
        lua_setfield      (lua, globals, "xpcall");

        lua_getfield      (lua, globals, "coroutine");
        lua_pushcfunction (lua, safe_wrap);
        lua_setfield      (lua, -2, "wrap");
        wrap (lua, lua_gettop (lua), "close", safe_close);
        lua_pop (lua, 1);

        lua_getfield (lua, globals, "string");

        lua_pushnil  (lua);
        lua_setfield (lua, -2, "dump");
        wrap (lua, lua_gettop (lua), "rep", &guarded< string_rep >);
        lua_pop (lua, 1);

        lua_getfield (lua, globals, "table");
        wrap (lua, lua_gettop (lua), "move",   &guarded< table_move   >);
        wrap (lua, lua_gettop (lua), "insert", &guarded< table_resize >);
        wrap (lua, lua_gettop (lua), "remove", &guarded< table_resize >);
        lua_pop (lua, 1);

        lua_getfield      (lua, globals, "math");
        lua_pushcfunction (lua, &guarded< math_clamp >); lua_setfield (lua, -2, "clamp");
        lua_pushcfunction (lua, &guarded< math_lerp  >); lua_setfield (lua, -2, "lerp");
        lua_pop (lua, 1);

        // Objects: all the light userdata are one, and they share a metatable.

        lua_pushlightuserdata (lua, nullptr);
        lua_newtable (lua);

        lua_pushcfunction (lua, &guarded< entity_index    >); lua_setfield (lua, -2, "__index");
        lua_pushcfunction (lua, &guarded< entity_newindex >); lua_setfield (lua, -2, "__newindex");
        lua_pushcfunction (lua, &guarded< entity_to_text  >); lua_setfield (lua, -2, "__tostring");
        lua_pushboolean   (lua, 0);                           lua_setfield (lua, -2, "__metatable");

        lua_setmetatable (lua, -2);
        lua_pop          (lua, 1);

        // Transforms.

        lua_newtable (lua);                                 // the metatable
        lua_newtable (lua);                                 // the keys

        const std::pair< const char *, Part > parts[]
        {
            { "position", position }, { "rotation", rotation }, { "scale", scale }, { "angles", angles },
            { "world_position", world_position }, { "forward", forward }, { "right", right }, { "up", up },
        };

        for (const auto & [name, part] : parts)
        {
            lua_pushinteger (lua, part);
            lua_setfield    (lua, -2, name);
        }

        lua_pushcfunction (lua, &guarded< transform_move    >); lua_setfield (lua, -2, "move");
        lua_pushcfunction (lua, &guarded< transform_turn    >); lua_setfield (lua, -2, "turn");
        lua_pushcfunction (lua, &guarded< transform_look_at >); lua_setfield (lua, -2, "look_at");

        for (lua_pushnil (lua); lua_next (lua, -2); lua_pop (lua, 1))
        {
            state.names.insert ((lua_isfunction (lua, -1) ? "transform:" : "transform.") + std::string(lua_tostring (lua, -2)));
        }

        for (const char * name : object_values) state.names.insert (std::string("object.") + name);

        note_object_names (state.names);

        lua_pushvalue    (lua, -1);
        lua_pushcclosure (lua, &guarded< transform_index >, 1);
        lua_setfield     (lua, -3, "__index");

        lua_pushcclosure (lua, &guarded< transform_newindex >, 1);
        lua_setfield     (lua, -2, "__newindex");

        lua_pushboolean (lua, 0);
        lua_setfield    (lua, -2, "__metatable");

        state.metas[int(Lua_Box::Kind::transform)] = luaL_ref (lua, LUA_REGISTRYINDEX);

        // What declares a field. Their tables are told apart by a metatable that only they have.

        lua_newtable    (lua);
        lua_pushboolean (lua, 0);
        lua_setfield    (lua, -2, "__metatable");
        state.field_meta = luaL_ref (lua, LUA_REGISTRYINDEX);

        const std::pair< const char *, lua_CFunction > functions[]
        {
            { "whole",  &guarded< make_whole  > }, { "range",  &guarded< make_range  > }, { "color",  &guarded< make_color  > },
            { "choice", &guarded< make_choice > }, { "object", &guarded< make_object > }, { "asset",  &guarded< make_asset  > },
            { "points", &guarded< make_points > }, { "log",    &guarded< log_line    > }, { "print",  &guarded< log_line    > },
            { "warn",   &guarded< warn_line   > }, { "time",   &guarded< time_now    > }, { "random", &guarded< random_number > },
        };

        for (const auto & [name, function] : functions)
        {
            lua_pushcfunction (lua, function);
            lua_setfield      (lua, globals, name);
        }

        lua_newtable (lua);

        lua_pushcfunction (lua, &guarded< input_is_down      >); lua_setfield (lua, -2, "is_down");
        lua_pushcfunction (lua, &guarded< input_was_pressed  >); lua_setfield (lua, -2, "was_pressed");
        lua_pushcfunction (lua, &guarded< input_was_released >); lua_setfield (lua, -2, "was_released");
        lua_pushcfunction (lua, &guarded< input_direction    >); lua_setfield (lua, -2, "direction");
        lua_pushcfunction (lua, &guarded< input_is_menu_open >); lua_setfield (lua, -2, "is_menu_open");
        lua_pushcfunction (lua, &guarded< input_mouse_delta  >); lua_setfield (lua, -2, "mouse_delta");

        lua_setfield (lua, globals, "input");
    }

}
