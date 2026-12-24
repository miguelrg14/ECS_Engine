// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Lua_State.hpp"

#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cmath>
#include <cstring>
#include <stdexcept>

namespace engine
{

    Lua_Box * to_box (lua_State * lua, int index)
    {
        return lua_type (lua, index) == LUA_TUSERDATA ? static_cast< Lua_Box * >(lua_touserdata (lua, index)) : nullptr;
    }

    Lua_Box * push_box (lua_State * lua, Lua_Box::Kind kind)
    {
        Lua_Box * const box = static_cast< Lua_Box * >(lua_newuserdatauv (lua, sizeof(Lua_Box), 0));

        *box = { kind, { 0.f, 0.f, 0.f, 0.f }, null_entity };

        lua_rawgeti      (lua, LUA_REGISTRYINDEX, state_of (lua).metas[int(kind)]);
        lua_setmetatable (lua, -2);

        return box;
    }

    void push_vec2 (lua_State * lua, float x, float y)
    {
        Lua_Box * box = push_box (lua, Lua_Box::Kind::vec2);
        box->v[0] = x; box->v[1] = y;
    }

    void push_vec3 (lua_State * lua, float x, float y, float z)
    {
        Lua_Box * box = push_box (lua, Lua_Box::Kind::vec3);
        box->v[0] = x; box->v[1] = y; box->v[2] = z;
    }

    void push_quat (lua_State * lua, float x, float y, float z, float w)
    {
        Lua_Box * box = push_box (lua, Lua_Box::Kind::quat);
        box->v[0] = x; box->v[1] = y; box->v[2] = z; box->v[3] = w;
    }

    namespace
    {

        float number (lua_State * lua, int index) { return float(luaL_checknumber (lua, index)); }

        /// A vector with its number of parts: 2 or 3.
        const Lua_Box & vector (lua_State * lua, int index, int parts)
        {
            const Lua_Box * box = to_box (lua, index);

            if (!box || box->kind != (parts == 2 ? Lua_Box::Kind::vec2 : Lua_Box::Kind::vec3))
            {
                luaL_typeerror (lua, index, parts == 2 ? "vec2" : "vec3");
            }

            return *box;
        }

        glm::vec3 vec3_at (lua_State * lua, int index)
        {
            const Lua_Box & box = vector (lua, index, 3);
            return { box.v[0], box.v[1], box.v[2] };
        }

        glm::quat quat_at (lua_State * lua, int index)
        {
            const Lua_Box * box = to_box (lua, index);

            if (!box || box->kind != Lua_Box::Kind::quat) luaL_typeerror (lua, index, "quat");

            return glm::quat (box->v[3], box->v[0], box->v[1], box->v[2]);
        }

        void push (lua_State * lua, const glm::vec3 & v) { push_vec3 (lua, v.x, v.y, v.z); }
        void push (lua_State * lua, const glm::quat & q) { push_quat (lua, q.x, q.y, q.z, q.w); }

        void push_parts (lua_State * lua, int parts, const float * v)
        {
            if (parts == 2) push_vec2 (lua, v[0], v[1]);
            else            push_vec3 (lua, v[0], v[1], v[2]);
        }

        // The same code for vec2 and vec3: the number of parts is the first upvalue.

        int parts_of (lua_State * lua) { return int(lua_tointeger (lua, lua_upvalueindex (1))); }

        template< typename Function >
        int combine (lua_State * lua, const Function & function)
        {
            const int parts = parts_of (lua);
            float     a[3] {}, b[3] {}, result[3] {};

            // A number counts as a vector with that number in every part.
            const auto read = [lua, parts] (int index, float * into)
            {
                if (lua_type (lua, index) == LUA_TNUMBER) for (int i = 0; i < parts; ++i) into[i] = float(lua_tonumber (lua, index));
                else std::memcpy (into, vector (lua, index, parts).v, sizeof(float) * std::size_t(parts));
            };

            read (1, a);
            read (2, b);

            for (int i = 0; i < parts; ++i) result[i] = function (a[i], b[i]);

            push_parts (lua, parts, result);
            return 1;
        }

        int add      (lua_State * lua) { return combine (lua, [] (float a, float b) { return a + b; }); }
        int subtract (lua_State * lua) { return combine (lua, [] (float a, float b) { return a - b; }); }
        int multiply (lua_State * lua) { return combine (lua, [] (float a, float b) { return a * b; }); }
        int divide   (lua_State * lua) { return combine (lua, [] (float a, float b) { return a / b; }); }

        int negate (lua_State * lua)
        {
            const int       parts = parts_of (lua);
            const Lua_Box & a     = vector (lua, 1, parts);
            const float     v[3] { -a.v[0], -a.v[1], -a.v[2] };

            push_parts (lua, parts, v);
            return 1;
        }

        int equals (lua_State * lua)
        {
            const Lua_Box * a = to_box (lua, 1), * b = to_box (lua, 2);

            lua_pushboolean (lua, a && b && a->kind == b->kind && std::memcmp (a->v, b->v, sizeof(a->v)) == 0);
            return 1;
        }

        float dot_of (const Lua_Box & a, const Lua_Box & b, int parts)
        {
            float sum = 0.f;
            for (int i = 0; i < parts; ++i) sum += a.v[i] * b.v[i];
            return sum;
        }

        int length (lua_State * lua)
        {
            const Lua_Box & a = vector (lua, 1, parts_of (lua));

            lua_pushnumber (lua, std::sqrt (dot_of (a, a, parts_of (lua))));
            return 1;
        }

        int normalized (lua_State * lua)
        {
            const int       parts = parts_of (lua);
            const Lua_Box & a     = vector (lua, 1, parts);
            const float     size  = std::sqrt (dot_of (a, a, parts));

            float v[3] {};
            if (size > 0.f) for (int i = 0; i < parts; ++i) v[i] = a.v[i] / size;       // the one of length 0 stays

            push_parts (lua, parts, v);
            return 1;
        }

        int dot (lua_State * lua)
        {
            const int parts = parts_of (lua);

            lua_pushnumber (lua, dot_of (vector (lua, 1, parts), vector (lua, 2, parts), parts));
            return 1;
        }

        int distance (lua_State * lua)
        {
            const int       parts = parts_of (lua);
            const Lua_Box & a     = vector (lua, 1, parts), & b = vector (lua, 2, parts);

            float sum = 0.f;
            for (int i = 0; i < parts; ++i) sum += (a.v[i] - b.v[i]) * (a.v[i] - b.v[i]);

            lua_pushnumber (lua, std::sqrt (sum));
            return 1;
        }

        int lerp (lua_State * lua)
        {
            const int       parts = parts_of (lua);
            const Lua_Box & a     = vector (lua, 1, parts), & b = vector (lua, 2, parts);
            const float     t     = number (lua, 3);

            float v[3] {};
            for (int i = 0; i < parts; ++i) v[i] = a.v[i] + (b.v[i] - a.v[i]) * t;

            push_parts (lua, parts, v);
            return 1;
        }

        int with (lua_State * lua)
        {
            const int parts = parts_of (lua);
            const int which = int(lua_tointeger (lua, lua_upvalueindex (2)));
            Lua_Box   copy  = vector (lua, 1, parts);

            copy.v[which] = number (lua, 2);

            push_parts (lua, parts, copy.v);
            return 1;
        }

        int cross (lua_State * lua)
        {
            push (lua, glm::cross (vec3_at (lua, 1), vec3_at (lua, 2)));
            return 1;
        }

        int to_text (lua_State * lua)
        {
            const Lua_Box * box = to_box (lua, 1);

            if      (box && box->kind == Lua_Box::Kind::vec2) lua_pushfstring (lua, "vec2 (%f, %f)",     box->v[0], box->v[1]);
            else if (box && box->kind == Lua_Box::Kind::vec3) lua_pushfstring (lua, "vec3 (%f, %f, %f)", box->v[0], box->v[1], box->v[2]);
            else if (box)                                     lua_pushfstring (lua, "quat (%f, %f, %f, %f)", box->v[0], box->v[1], box->v[2], box->v[3]);
            else                                              lua_pushliteral (lua, "?");

            return 1;
        }

        /// .x .y .z, or a method, which is in the table of the second upvalue.
        int index (lua_State * lua)
        {
            std::size_t        size = 0;
            const char * const name = lua_type (lua, 2) == LUA_TSTRING ? lua_tolstring (lua, 2, &size) : "";
            const Lua_Box    * box  = to_box (lua, 1);

            if (box && size == 1)
            {
                const int parts = box->kind == Lua_Box::Kind::vec2 ? 2 : box->kind == Lua_Box::Kind::vec3 ? 3 : 4;
                const int which = name[0] == 'w' ? 3 : name[0] - 'x';

                if (which >= 0 && which < parts) { lua_pushnumber (lua, box->v[which]); return 1; }
            }

            lua_pushvalue (lua, 2);

            if (lua_rawget (lua, lua_upvalueindex (1)) != LUA_TNIL) return 1;

            return luaL_error (lua, "a vector has nothing called '%s'", name);
        }

        int refuse_change (lua_State * lua)
        {
            return luaL_error (lua, "a vector cannot be changed by parts: write a new one, as in  t.position = t.position:with_x (3)");
        }

        void set (lua_State * lua, const char * name, lua_CFunction function, int parts, int extra = -1)
        {
            lua_pushinteger (lua, parts);
            if (extra >= 0) lua_pushinteger (lua, extra);

            lua_pushcclosure (lua, function, extra >= 0 ? 2 : 1);
            lua_setfield     (lua, -2, name);
        }

        /// The metatable of one kind, with `methods` for what is after the dot.
        void make_meta (lua_State * lua, int parts)
        {
            lua_newtable (lua);                             // the metatable
            lua_newtable (lua);                             // the methods

            if (parts)
            {
                set (lua, "length",     &guarded< length     >, parts);
                set (lua, "normalized", &guarded< normalized >, parts);
                set (lua, "dot",        &guarded< dot        >, parts);
                set (lua, "distance",   &guarded< distance   >, parts);
                set (lua, "lerp",       &guarded< lerp       >, parts);
                set (lua, "with_x",     &guarded< with       >, parts, 0);
                set (lua, "with_y",     &guarded< with       >, parts, 1);

                if (parts == 3)
                {
                    set (lua, "with_z", &guarded< with  >, parts, 2);
                    set (lua, "cross",  &guarded< cross >, parts);
                }
            }

            note_names (lua, lua_gettop (lua), "vec", ':', state_of (lua).names);

            lua_pushcclosure (lua, index, 1);
            lua_setfield     (lua, -2, "__index");

            lua_pushcfunction (lua, refuse_change); lua_setfield (lua, -2, "__newindex");
            lua_pushcfunction (lua, to_text);       lua_setfield (lua, -2, "__tostring");
            lua_pushcfunction (lua, equals);        lua_setfield (lua, -2, "__eq");
            lua_pushboolean   (lua, 0);             lua_setfield (lua, -2, "__metatable");

            if (parts)
            {
                set (lua, "__add", &guarded< add      >, parts);
                set (lua, "__sub", &guarded< subtract >, parts);
                set (lua, "__mul", &guarded< multiply >, parts);
                set (lua, "__div", &guarded< divide   >, parts);
                set (lua, "__unm", &guarded< negate   >, parts);
            }
        }

        // Constructors.

        int new_vec2 (lua_State * lua)
        {
            push_vec2 (lua, float(luaL_optnumber (lua, 1, 0)), float(luaL_optnumber (lua, 2, 0)));
            return 1;
        }

        int new_vec3 (lua_State * lua)
        {
            push_vec3 (lua, float(luaL_optnumber (lua, 1, 0)), float(luaL_optnumber (lua, 2, 0)), float(luaL_optnumber (lua, 3, 0)));
            return 1;
        }

        int quat_angles (lua_State * lua)
        {
            const glm::vec3 degrees { number (lua, 1), number (lua, 2), number (lua, 3) };

            push (lua, glm::quat (glm::radians (degrees)));
            return 1;
        }

        int quat_around (lua_State * lua)
        {
            const glm::vec3 axis = vec3_at (lua, 1);

            if (glm::length (axis) == 0.f) throw std::runtime_error ("quat.around needs an axis that is not zero");

            push (lua, glm::angleAxis (glm::radians (number (lua, 2)), glm::normalize (axis)));
            return 1;
        }

        int quat_look (lua_State * lua)
        {
            const glm::vec3 way = vec3_at (lua, 1);

            if (glm::length (way) == 0.f) { push (lua, glm::quat (1.f, 0.f, 0.f, 0.f)); return 1; }

            const glm::vec3 forward = glm::normalize (way);
            const glm::vec3 up      = std::abs (forward.y) > 0.999f ? glm::vec3(0.f, 0.f, 1.f) : glm::vec3(0.f, 1.f, 0.f);

            push (lua, glm::quatLookAt (forward, up));
            return 1;
        }

        int quat_slerp (lua_State * lua)
        {
            push (lua, glm::slerp (quat_at (lua, 1), quat_at (lua, 2), number (lua, 3)));
            return 1;
        }

        /// q * v turns a vector, q * q adds two turns.
        int quat_multiply (lua_State * lua)
        {
            const glm::quat q     = quat_at (lua, 1);
            const Lua_Box * other = to_box (lua, 2);

            if (other && other->kind == Lua_Box::Kind::vec3) push (lua, q * vec3_at (lua, 2));
            else                                             push (lua, q * quat_at (lua, 2));

            return 1;
        }

    }

    void open_vectors (lua_State * lua, int globals)
    {
        Lua_Runtime::State & state = state_of (lua);

        make_meta (lua, 2);
        state.metas[int(Lua_Box::Kind::vec2)] = luaL_ref (lua, LUA_REGISTRYINDEX);

        make_meta (lua, 3);
        state.metas[int(Lua_Box::Kind::vec3)] = luaL_ref (lua, LUA_REGISTRYINDEX);

        make_meta (lua, 0);
        lua_pushcfunction (lua, &guarded< quat_multiply >);
        lua_setfield      (lua, -2, "__mul");
        state.metas[int(Lua_Box::Kind::quat)] = luaL_ref (lua, LUA_REGISTRYINDEX);

        lua_pushcfunction (lua, &guarded< new_vec2 >); lua_setfield (lua, globals, "vec2");
        lua_pushcfunction (lua, &guarded< new_vec3 >); lua_setfield (lua, globals, "vec3");

        lua_newtable (lua);

        lua_pushcfunction (lua, &guarded< quat_angles >); lua_setfield (lua, -2, "angles");
        lua_pushcfunction (lua, &guarded< quat_around >); lua_setfield (lua, -2, "around");
        lua_pushcfunction (lua, &guarded< quat_look   >); lua_setfield (lua, -2, "look");
        lua_pushcfunction (lua, &guarded< quat_slerp  >); lua_setfield (lua, -2, "slerp");

        lua_setfield (lua, globals, "quat");
    }

}
