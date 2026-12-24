// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

// Private to the engine's sources: no public header depends on Lua. Without lua.hpp: it says
// extern "C", and the library is compiled as C++.

#include "ecs/Entity.hpp"
#include "events/Event_Bus.hpp"
#include "scripting/Lua_Runtime.hpp"

#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <type_traits>
#include <vector>

namespace engine
{

    class Archive;
    class Input;
    class Lua_Script;
    class Registry;

    /// The functions that the engine calls in a script, if it has them.
    namespace callback
    {
        inline constexpr const char * create        = "on_create";
        inline constexpr const char * update        = "on_update";
        inline constexpr const char * destroy       = "on_destroy";
        inline constexpr const char * reload        = "on_reload";
        inline constexpr const char * trigger_enter = "on_trigger_enter";
        inline constexpr const char * trigger_exit  = "on_trigger_exit";
        inline constexpr const char * collision     = "on_collision";
        inline constexpr const char * click         = "on_click";
        inline constexpr const char * changed       = "on_changed";
        inline constexpr const char * animation_event = "on_animation_event";

        inline constexpr const char * all[] { create, update, destroy, reload, trigger_enter, trigger_exit, collision, click, changed, animation_event };
    }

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
        std::size_t                     objects   = 0;      // that have their table now
        float                           spent     = 0.f;    // milliseconds in this frame
        float                           last      = 0.f;    // and in the one before
        std::set< std::string >         uses;               // the files that it has required
    };

    /// What every userdata of the engine begins with. Only the engine makes userdata.
    struct Lua_Box
    {
        enum class Kind : int { vec2, vec3, quat, transform, component };

        Kind   kind;
        float  v[4];
        Entity entity;
        int    type;                                        // of a component, its place in the types
    };

    /// A file read with require.
    struct Script_Module
    {
        std::filesystem::file_time_type time {};
        std::uintmax_t                  size    = 0;
        int                             value   = LUA_NOREF;        // LUA_NOREF if it has none (yet)
        bool                            running = false;            // to tell files that require each other
        std::set< std::string >         uses;
    };

    struct Lua_Runtime::State
    {
        lua_State  * lua      = nullptr;
        Registry   * registry = nullptr;
        const Input * input   = nullptr;

        Event_Bus           * events    = nullptr;
        const Type_Registry * types     = nullptr;
        Scene               * scene     = nullptr;
        Script_System       * scripts   = nullptr;
        Resource_Manager    * resources = nullptr;
        Physics_System      * physics   = nullptr;
        Audio               * audio     = nullptr;

        lua_State * active = nullptr;                       // the thread that C++ calls into

        std::chrono::milliseconds limit { 1000 };
        std::size_t               most_memory = 256u * 1024u * 1024u;

        std::map< const void *, Lua_Script * > owners;      // of the table of each object
        std::vector< Lua_Script * >            listening;   // the ones that called self:on
        std::set< lua_State * >                tasks;       // the coroutines of self:run
        std::set< std::string >                heard;       // events of C++ that are subscribed
        std::map< std::string, Script_Module > modules;
        std::set< std::string >              * requiring = nullptr;     // where require writes down the file
        std::optional< std::string >           next_scene;
        std::shared_ptr< bool >                alive = std::make_shared< bool >(true);   // for the subscriptions
        int                                    methods = LUA_NOREF;     // what every script has

        std::set< std::string >               names;       // of all that scripts can use, for the help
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

        int metas[5] {};                                    // of each kind of box
        int field_meta = LUA_NOREF;                         // of what whole (), range ()... give

        /// Subscribes to an event of C++ the first time a script asks to hear it.
        void listen (const std::string & event);

        /// Tells an event to the scripts that asked. `push` leaves it on the stack of `lua`.
        void tell (const std::string & event, const std::function< void (lua_State *) > & push);

        /// Calls a callback of the scripts of an object.
        void call_back (Entity entity, const char * function, const std::function< int (lua_State *) > & push);

        void subscribe_engine_events ();

        Script_Class & class_of (const std::string & file);
        void           load     (const std::string & file, Script_Class & script);

        /// Calls the function and the arguments that are on the stack. False leaves why in `error`.
        bool call (int arguments, std::string & error);

        /// Goes on with a coroutine of self:run, with the same limit of time. What lua_resume says.
        int resume (lua_State * thread, int arguments, int & results);

        /// Drops the files of require that have changed, and says which files used them.
        std::set< std::string > forget_changed_modules ();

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

        lua_State * const thread = active ? active : lua;

        lua_pushcfunction (thread, [] (lua_State * state) -> int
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
        lua_pushlightuserdata (thread, &work);

        return call (1, error);
    }

    // Values between C++ and Lua (Lua_Api.cpp and Lua_Vectors.cpp).

    void      open_vectors (lua_State * lua, int globals);
    void      open_api     (lua_State * lua, int globals);
    void      open_objects (lua_State * lua);                       // Lua_Components.cpp
    void      open_world   (lua_State * lua, int globals);          // Lua_World.cpp

    /// The functions of an object, by name: get, has, add...
    int       object_method (lua_State * lua);
    void      note_object_names (std::set< std::string > & names);

    /// Adds to `names` what the table at `table` has: "prefix.name" for values, "prefix:name" for methods.
    void      note_names (lua_State * lua, int table, const std::string & prefix, char separator, std::set< std::string > & names);

    /// Every field of an event of C++ into the table on the top.
    void      event_to_table (lua_State * lua, const std::function< void (Archive &) > & visit);

    /// Calls `publish` with an archive that reads the table at `index`.
    void      event_from_table (lua_State * lua, int index, const std::string & event, const std::function< void (Archive &) > & describe,
                                const std::function< void (Archive &) > & publish);

    bool      read_script_text (const std::filesystem::path & path, std::string & text);

    /// A path that a script gives has to stay inside the assets.
    bool      stays_inside (const std::string & path);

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
