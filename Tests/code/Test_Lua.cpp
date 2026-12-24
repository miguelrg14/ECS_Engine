// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Test_Framework.hpp"

// Without lua.hpp: it says extern "C", and the library is compiled as C++.
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>

#include <cstring>

TEST (lua_runs_a_sum)
{
    lua_State * const state = luaL_newstate ();

    CHECK (state != nullptr);

    const bool ran    = luaL_dostring (state, "return 1 + 1") == LUA_OK;
    const auto result = ran ? lua_tointeger (state, -1) : 0;

    // Its errors are exceptions of C++ that it catches itself.
    const bool failed  = luaL_dostring (state, "error ('broken')") != LUA_OK;
    const bool said_so = failed && std::strstr (lua_tostring (state, -1), "broken") != nullptr;

    lua_close (state);

    CHECK (ran && result == 2);
    CHECK (said_so);
}
