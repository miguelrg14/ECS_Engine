// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

// Private to the engine's sources: no public header depends on Lua. Without lua.hpp: it says
// extern "C", and the library is compiled as C++.

#include "ecs/Entity.hpp"
#include "scripting/Lua_Runtime.hpp"

#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <map>
#include <random>
#include <set>
#include <string>
#include <type_traits>
#include <vector>

namespace engine
{

    class Input;
    class Registry;

    /// The table of one file and what was found in it.
    struct Script_Class
    {
        std::vector< Script_Field >     fields;
        std::vector< std::string >      order;              // of the names, as the file wrote them
        std::string                     problem;
        std::filesystem::file_time_type time {};
        std::uintmax_t                  size      = 0;
        int                             table     = LUA_NOREF;
        int                             meta      = LUA_NOREF;      // of the tables of the objects
        int                             version   = 0;      // 0: never read well
        bool                            has_table = false;  // the file called script ()
    };

    /// What every userdata of the engine begins with. Only the engine makes userdata.
    struct Lua_Box
    {
        enum class Kind : int { vec2, vec3, quat, transform };

        Kind   kind;
        float  v[4];
        Entity entity;
    };

    struct Lua_Runtime::State
    {
        lua_State  * lua      = nullptr;
        Registry   * registry = nullptr;
        const Input * input   = nullptr;

        std::string                           root;
        std::map< std::string, Script_Class > classes;     // a map does not move them
        std::set< std::string >               said;        // errors that are already in the console
        Script_Class                        * loading = nullptr;

        std::chrono::steady_clock::time_point deadline {};
        std::mt19937                          random { std::random_device{} () };
        std::size_t                           memory    = 0;
        void                                * spare[8] {};          // freed small blocks, by size: the vectors of each frame
        double                                time      = 0.0;
        int                                   depth     = 0;       // calls into Lua that are running
        int                                   instances = 0;
        bool                                  watched   = true;

        int metas[4] {};                                    // of each kind of box
        int field_meta = LUA_NOREF;                         // of what whole (), range ()... give

        Script_Class & class_of (const std::string & file);
        void           load     (const std::string & file, Script_Class & script);

        /// Calls the function and the arguments that are on the stack. False leaves why in `error`.
        bool call (int arguments, std::string & error);

        /// Runs `work (lua)` where an error of Lua, also for lack of memory, cannot end the program.
        template< typename Function >
        bool protect (Function && work, std::string & error);
    };

    Lua_Runtime::State & state_of (lua_State * lua);

    /// An exception of C++ becomes an error of the script, with its file and line. Lua throws its own
    /// errors with another type, which goes through.
    template< lua_CFunction function >
    int guarded (lua_State * lua)
    {
        char message[1024];

        try
        {
            return function (lua);
        }
        catch (const std::exception & exception)
        {
            std::snprintf (message, sizeof(message), "%s", exception.what ());
        }

        return luaL_error (lua, "%s", message);
    }

    template< typename Function >
    bool Lua_Runtime::State::protect (Function && work, std::string & error)
    {
        using Work = std::remove_reference_t< Function >;

        lua_pushcfunction (lua, [] (lua_State * state) -> int
        {
            Work & inside = *static_cast< Work * >(lua_touserdata (state, 1));
            char   message[1024];

            lua_settop (state, 0);

            try
            {
                inside (state);
                return 0;
            }
            catch (const std::exception & exception)
            {
                std::snprintf (message, sizeof(message), "%s", exception.what ());
            }

            return luaL_error (state, "%s", message);
        });
        lua_pushlightuserdata (lua, &work);

        return call (1, error);
    }

    // Values between C++ and Lua (Lua_Api.cpp and Lua_Vectors.cpp).

    void      open_vectors (lua_State * lua, int globals);
    void      open_api     (lua_State * lua, int globals);

    Lua_Box * to_box       (lua_State * lua, int index);
    Lua_Box * push_box     (lua_State * lua, Lua_Box::Kind kind);
    void      push_vec2    (lua_State * lua, float x, float y);
    void      push_vec3    (lua_State * lua, float x, float y, float z);
    void      push_quat    (lua_State * lua, float x, float y, float z, float w);
    void      push_entity  (lua_State * lua, Entity entity);
    void      push_transform (lua_State * lua, Entity entity);
    bool      to_entity    (lua_State * lua, int index, Entity & entity);

    void      push_value   (lua_State * lua, const Script_Field & field, const Script_Value & value);

    /// False if what is there is not of the kind of the field; then `value` stays.
    bool      read_value   (lua_State * lua, int index, const Script_Field & field, Script_Value & value);

}
