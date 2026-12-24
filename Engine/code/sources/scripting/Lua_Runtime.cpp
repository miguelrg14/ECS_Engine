// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

// The state of Lua, its limits, and the files: reading them and reading them again.

#include "Lua_State.hpp"

#include "core/Code_Place.hpp"
#include "core/Log.hpp"
#include "core/Platform.hpp"

#include <glm/vec3.hpp>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <utility>

namespace engine
{

    namespace
    {

        constexpr int         check_every   = 10'000;                  // instructions

        // Lua makes and drops thousands of small blocks each frame (every vector is one). The ones up
        // to 128 bytes are kept when freed and given out again, which is much cheaper than the heap.

        constexpr std::size_t small = 128, step = 16;

        constexpr std::size_t bin_of (std::size_t size) { return (size - 1) / step; }

        void * take (Lua_Runtime::State & state, std::size_t size)
        {
            if (size > small) return std::malloc (size);

            void * & head = state.spare[bin_of (size)];

            if (!head) return std::malloc ((bin_of (size) + 1) * step);

            void * const block = head;
            head = *static_cast< void ** >(block);
            return block;
        }

        void give_back (Lua_Runtime::State & state, void * block, std::size_t size)
        {
            if (size > small) { std::free (block); return; }

            void * & head = state.spare[bin_of (size)];

            *static_cast< void ** >(block) = head;
            head = block;
        }

        void * allocate (void * data, void * pointer, std::size_t old_size, std::size_t new_size)
        {
            Lua_Runtime::State & state = *static_cast< Lua_Runtime::State * >(data);

            if (!pointer) old_size = 0;                     // then it says what is being made

            if (new_size == 0)
            {
                if (pointer) give_back (state, pointer, old_size);
                state.memory -= old_size;
                return nullptr;
            }

            if (new_size > old_size && state.memory + (new_size - old_size) > state.most_memory) return nullptr;

            void * result;

            if      (!pointer)                                       result = take (state, new_size);
            else if (old_size > small && new_size > small)           result = std::realloc (pointer, new_size);
            else if (old_size <= small && new_size <= small && bin_of (old_size) == bin_of (new_size)) result = pointer;
            else if ((result = take (state, new_size)) != nullptr)
            {
                std::memcpy (result, pointer, std::min (old_size, new_size));
                give_back   (state, pointer, old_size);
            }

            if (result) state.memory += new_size - old_size;

            return result;
        }

        void check_time (lua_State * lua, lua_Debug * where)
        {
            Lua_Runtime::State & state = state_of (lua);

            if (state.depth == 0) return;

            if (std::chrono::steady_clock::now () < state.deadline)
            {
                if (lua_gethookcount (lua) != check_every) lua_sethook (lua, check_time, LUA_MASKCOUNT, check_every);
                return;
            }

            // From now on at every instruction: a pcall that catches this cannot go on.
            lua_sethook (lua, check_time, LUA_MASKCOUNT, 1);

            // luaL_error would give the line of who called the function that is in the loop.
            constexpr const char * told = "this took more than a second: is there a loop without end?";

            if (lua_getinfo (lua, "Sl", where) && where->currentline > 0) lua_pushfstring (lua, "%s:%d: %s", where->short_src, where->currentline, told);
            else                                                          lua_pushstring  (lua, told);

            lua_error (lua);
        }

        // --------------------------------------------------------------------
        // Names that do not exist, and tables that everybody shares.

        int missing_name (lua_State * lua)
        {
            return luaL_error (lua, "there is nothing called '%s'. A variable is declared with 'local', and a value of the object goes in self",
                               lua_type (lua, 2) == LUA_TSTRING ? lua_tostring (lua, 2) : "?");
        }

        int refuse_global (lua_State * lua)
        {
            return luaL_error (lua, "'%s' cannot be written: declare it with 'local', or keep it in self",
                               lua_type (lua, 2) == LUA_TSTRING ? lua_tostring (lua, 2) : "?");
        }

        int refuse_library (lua_State * lua)
        {
            return luaL_error (lua, "the libraries cannot be changed");
        }

        /// In the place of the table `name` of the globals, one that reads it and cannot be written.
        void share (lua_State * lua, int globals, const char * name)
        {
            lua_newtable (lua);                             // what the scripts see
            lua_newtable (lua);                             // its metatable

            lua_getfield      (lua, globals, name);       lua_setfield (lua, -2, "__index");
            lua_pushcfunction (lua, refuse_library);      lua_setfield (lua, -2, "__newindex");
            lua_pushboolean   (lua, 0);                   lua_setfield (lua, -2, "__metatable");

            lua_setmetatable (lua, -2);
            lua_setfield     (lua, globals, name);
        }

        // --------------------------------------------------------------------
        // The table of a file

        /// local Door = script ()
        int script_table (lua_State * lua)
        {
            Script_Class * loading = state_of (lua).loading;

            if (!loading) return luaL_error (lua, "script () is only for the start of a file");

            loading->has_table = true;
            lua_rawgeti (lua, LUA_REGISTRYINDEX, loading->table);
            return 1;
        }

        /// Keeps the order in which the fields were written.
        int record_field (lua_State * lua)
        {
            Script_Class * loading = state_of (lua).loading;

            if (loading && lua_type (lua, 2) == LUA_TSTRING) loading->order.emplace_back (lua_tostring (lua, 2));

            lua_rawset (lua, 1);
            return 0;
        }

        /// The names that a script cannot use for its own values or functions.
        constexpr const char * reserved[] { "entity", "transform", "get", "on", "destroy", "after", "every", "run" };

        /// Makes the table of a file, and the metatable of the tables of its objects.
        void make_table (lua_State * lua, Script_Class & script)
        {
            lua_newtable (lua);                             // the table of the file
            lua_newtable (lua);                             // its metatable
            lua_rawgeti  (lua, LUA_REGISTRYINDEX, state_of (lua).methods);      // what every script has

            lua_setfield      (lua, -2, "__index");
            lua_pushcfunction (lua, &guarded< record_field >); lua_setfield (lua, -2, "__newindex");
            lua_pushboolean   (lua, 0);                        lua_setfield (lua, -2, "__metatable");
            lua_setmetatable  (lua, -2);

            lua_createtable (lua, 0, 1);                    // of the tables of the objects
            lua_pushvalue   (lua, -2);
            lua_setfield    (lua, -2, "__index");
            script.meta  = luaL_ref (lua, LUA_REGISTRYINDEX);
            script.table = luaL_ref (lua, LUA_REGISTRYINDEX);
        }

        /// Copies what the table on `from` has into the one on `to`, which is emptied first.
        void copy_table (lua_State * lua, int from, int to)
        {
            from = lua_absindex (lua, from);
            to   = lua_absindex (lua, to);

            lua_pushnil (lua);

            while (lua_next (lua, to))                      // emptying while going through it is allowed
            {
                lua_pop       (lua, 1);
                lua_pushvalue (lua, -1);
                lua_pushnil   (lua);
                lua_rawset    (lua, to);
            }

            lua_pushnil (lua);

            while (lua_next (lua, from))
            {
                lua_pushvalue (lua, -2);
                lua_insert    (lua, -2);
                lua_rawset    (lua, to);
            }
        }

        /// The field that a value of the table of the file declares. False if it is not one.
        bool read_field (lua_State * lua, Lua_Runtime::State & state, Script_Field & field)
        {
            using Kind = Script_Field::Kind;

            const int top  = lua_gettop (lua);
            const int type = lua_type (lua, top);

            if (type == LUA_TBOOLEAN) { field.kind = Kind::toggle; field.first = lua_toboolean (lua, top) != 0;   return true; }
            if (type == LUA_TNUMBER ) { field.kind = Kind::number; field.first = double(lua_tonumber (lua, top)); return true; }
            if (type == LUA_TSTRING ) { field.kind = Kind::text;   field.first = std::string(lua_tostring (lua, top)); return true; }

            if (const Lua_Box * box = to_box (lua, top))
            {
                if      (box->kind == Lua_Box::Kind::vec2) { field.kind = Kind::vec2;     field.first = glm::vec2(box->v[0], box->v[1]); }
                else if (box->kind == Lua_Box::Kind::vec3) { field.kind = Kind::vec3;     field.first = glm::vec3(box->v[0], box->v[1], box->v[2]); }
                else if (box->kind == Lua_Box::Kind::quat) { field.kind = Kind::rotation; field.first = glm::quat (box->v[3], box->v[0], box->v[1], box->v[2]); }
                else return false;

                return true;
            }

            // What whole (), range ()... give. Another table is a value of the file, not of each object.

            if (type != LUA_TTABLE || !lua_getmetatable (lua, top)) return false;

            lua_rawgeti (lua, LUA_REGISTRYINDEX, state.field_meta);

            const bool is_spec = lua_rawequal (lua, -1, -2) != 0;

            lua_settop (lua, top);

            if (!is_spec) return false;

            const auto text_of = [&] (const char * key) { lua_pushstring (lua, key); lua_rawget (lua, top); };
            const auto number  = [&] (const char * key, double fallback)
            {
                text_of (key);
                const double result = lua_isnumber (lua, -1) ? lua_tonumber (lua, -1) : fallback;
                lua_pop (lua, 1);
                return result;
            };

            const int kind = int(number ("kind", -1));

            if (kind < 0 || kind > int(Kind::asset)) throw std::runtime_error ("the field '" + field.name + "' is not well declared");

            field.kind  = Kind(kind);
            field.min   = float(number ("min", 0));
            field.max   = float(number ("max", 0));
            field.asset = Asset_Type(int(number ("asset", 0)));

            if (field.kind == Kind::choice)
            {
                text_of ("options");

                for (lua_Unsigned i = 1; lua_istable (lua, -1) && i <= lua_rawlen (lua, -1); ++i)
                {
                    lua_rawgeti (lua, -1, lua_Integer(i));
                    if (lua_type (lua, -1) == LUA_TSTRING) field.options.emplace_back (lua_tostring (lua, -1));
                    lua_pop (lua, 1);
                }

                lua_pop (lua, 1);
            }

            if (field.kind == Kind::object) { field.first = Script_Link{}; return true; }

            text_of ("value");

            if (!read_value (lua, -1, field, field.first)) throw std::runtime_error ("the first value of '" + field.name + "' is not of its kind");

            lua_pop (lua, 1);
            return true;
        }

        /// Looks at what the file left in its table.
        void find_fields (lua_State * lua, Lua_Runtime::State & state, Script_Class & script, std::vector< Script_Field > & fields)
        {
            lua_rawgeti (lua, LUA_REGISTRYINDEX, script.table);

            const int table = lua_gettop (lua);

            for (const std::string & name : script.order)
            {
                lua_pushstring (lua, name.c_str ());
                lua_rawget     (lua, table);

                const bool is_taken = std::ranges::any_of (reserved, [&] (const char * word) { return name == word; });

                if (is_taken && !lua_isnil (lua, -1)) throw std::runtime_error ("'" + name + "' is a name of the engine: use another one");

                Script_Field field;
                field.name = name;

                const bool is_new = std::ranges::find (fields, name, &Script_Field::name) == fields.end ();

                if (!name.starts_with ('_') && is_new && read_field (lua, state, field))
                {
                    lua_settop (lua, table);

                    // The objects read this one while they have none of their own.
                    lua_pushstring (lua, name.c_str ());
                    push_value     (lua, field, field.first);
                    lua_rawset     (lua, table);

                    fields.push_back (std::move(field));
                }

                lua_settop (lua, table);
            }

            lua_settop (lua, table - 1);
        }

        /// "...ry/long/path.lua:3: x" back to the whole name of the file.
        std::string with_whole_name (const std::string & message, const std::string & file)
        {
            const std::size_t end = message.find (".lua:");

            if (message.starts_with ("...") && end != std::string::npos) return file + message.substr (end + 4);

            // Lack of memory and the like do not say where.
            return message.find (".lua") == std::string::npos ? file + ": " + message : message;
        }

    }

    bool read_script_text (const std::filesystem::path & path, std::string & text)
    {
        std::ifstream file (path, std::ios::binary);

        if (!file) return false;

        text.assign (std::istreambuf_iterator< char >(file), std::istreambuf_iterator< char >());

        if (text.starts_with ("\xEF\xBB\xBF")) text.erase (0, 3);

        return true;
    }

    void note_names (lua_State * lua, int table, const std::string & prefix, char separator, std::set< std::string > & names)
    {
        table = lua_absindex (lua, table);

        for (lua_pushnil (lua); lua_next (lua, table); lua_pop (lua, 1))
        {
            if (lua_type (lua, -2) == LUA_TSTRING) names.insert (prefix + separator + lua_tostring (lua, -2));
        }
    }

    Lua_Runtime::State & state_of (lua_State * lua)
    {
        return **static_cast< Lua_Runtime::State ** >(lua_getextraspace (lua));
    }

    bool Lua_Runtime::State::call (int arguments, std::string & error)
    {
        lua_State * const thread = active ? active : lua;

        if (depth++ == 0 && watched) deadline = std::chrono::steady_clock::now () + limit;

        if (watched && depth == 1 && lua_gethookcount (thread) != check_every) lua_sethook (thread, check_time, LUA_MASKCOUNT, check_every);

        const int status = lua_pcall (thread, arguments, 0, 0);

        --depth;

        if (status == LUA_OK) return true;

        // Without calling anything of the script to make a text of it.
        error = lua_type (thread, -1) == LUA_TSTRING ? std::string(lua_tostring (thread, -1))
                                                     : "the error is not a text, it is a " + std::string(luaL_typename (thread, -1));
        lua_pop (thread, 1);
        return false;
    }

    int Lua_Runtime::State::resume (lua_State * thread, int arguments, int & results)
    {
        if (depth++ == 0 && watched) deadline = std::chrono::steady_clock::now () + limit;

        if (watched) lua_sethook (thread, check_time, LUA_MASKCOUNT, check_every);

        const int status = lua_resume (thread, active ? active : lua, arguments, &results);

        --depth;
        return status;
    }

    std::set< std::string > Lua_Runtime::State::forget_changed_modules ()
    {
        std::set< std::string > changed;

        for (const auto & [file, module] : modules)
        {
            const std::filesystem::path path = platform::from_utf8 (root + file);
            std::error_code             error;

            const auto written = std::filesystem::last_write_time (path, error);
            if (error) continue;

            const auto size = std::filesystem::file_size (path, error);

            if (!error && size != 0 && (written != module.time || size != module.size)) changed.insert (file);
        }

        // And the ones that use them, and so on.
        for (bool more = !changed.empty (); more; )
        {
            more = false;

            for (const auto & [file, module] : modules)
            {
                if (!changed.contains (file) && std::ranges::any_of (module.uses, [&] (const std::string & used) { return changed.contains (used); }))
                {
                    more = changed.insert (file).second;
                }
            }
        }

        std::set< std::string > users;

        for (const auto & [file, script] : classes)
        {
            if (std::ranges::any_of (script.uses, [&] (const std::string & used) { return changed.contains (used); })) users.insert (file);
        }

        for (const std::string & file : changed)
        {
            luaL_unref (lua, LUA_REGISTRYINDEX, modules[file].value);
            modules.erase (file);
            std::erase_if (said, [&] (const std::string & message) { return message.starts_with (file + ':'); });
        }

        users.insert (changed.begin (), changed.end ());
        return users;
    }

    Script_Class & Lua_Runtime::State::class_of (const std::string & file)
    {
        const auto [found, is_new] = classes.try_emplace (file);

        if (is_new) load (file, found->second);

        return found->second;
    }

    void Lua_Runtime::State::load (const std::string & file, Script_Class & script)
    {
        const std::filesystem::path path = platform::from_utf8 (root + file);
        std::error_code             ignored;
        std::string                 text;

        const bool is_inside = file.ends_with (".lua") && file.find ("..") == std::string::npos && !platform::from_utf8 (file).is_absolute ();

        if (!is_inside || !std::filesystem::is_regular_file (path, ignored) || !read_script_text (path, text))
        {
            script.problem = file + ": the file is not there";
            log_warning ("Script: %s", script.problem.c_str ());
            return;
        }

        script.time = std::filesystem::last_write_time (path, ignored);
        script.size = std::filesystem::file_size       (path, ignored);

        std::vector< Script_Field > fields;
        std::string                 error;
        int                         backup = LUA_NOREF;

        const bool good = protect ([&] (lua_State * state)
        {
            if (script.table == LUA_NOREF) make_table (state, script);

            // The same table for the file, so that the objects have the new functions at once.
            lua_rawgeti  (state, LUA_REGISTRYINDEX, script.table);
            lua_newtable (state);
            lua_newtable (state);
            copy_table   (state, -3, -1);
            backup = luaL_ref (state, LUA_REGISTRYINDEX);
            copy_table   (state, -1, -2);                   // emptied
            lua_settop   (state, 0);

            const std::string chunk = "@" + file;

            if (luaL_loadbufferx (state, text.data (), text.size (), chunk.c_str (), "t") != LUA_OK) lua_error (state);

            script.order.clear ();
            script.has_table = false;
            loading          = &script;
            script.uses.clear ();
            requiring        = &script.uses;

            lua_call (state, 0, 0);

            if (!script.has_table) throw std::runtime_error ("the file has to make its table with:  local Name = script ()");

            find_fields (state, *this, script, fields);
        },
        error);

        loading   = nullptr;
        requiring = nullptr;

        if (good)
        {
            script.fields = std::move(fields);
            script.problem.clear ();
            ++script.version;

            std::erase_if (said, [&] (const std::string & message) { return message.starts_with (file + ':'); });
        }
        else
        {
            script.problem = explain_error (with_whole_name (error, file));
            log_error ("Script: %s", script.problem.c_str ());

            std::string ignored_error;

            protect ([&] (lua_State * state)
            {
                if (backup == LUA_NOREF) return;

                lua_rawgeti (state, LUA_REGISTRYINDEX, backup);
                lua_rawgeti (state, LUA_REGISTRYINDEX, script.table);
                copy_table  (state, 1, 2);
            },
            ignored_error);
        }

        luaL_unref (lua, LUA_REGISTRYINDEX, backup);
    }

    Lua_Runtime::Lua_Runtime (std::string assets_folder) : state(std::make_unique< State >())
    {
        state->root = std::move(assets_folder);

        lua_State * const lua = state->lua = lua_newstate (allocate, state.get ());

        if (!lua) throw std::runtime_error ("Script: Lua could not start");

        *static_cast< State ** >(lua_getextraspace (lua)) = state.get ();    // coroutines copy it

        // What can reach the disk or the program is not opened.
        const luaL_Reg libraries[]
        {
            { "_G",    luaopen_base  }, { "coroutine", luaopen_coroutine }, { "math", luaopen_math },
            { "string", luaopen_string }, { "table",   luaopen_table     }, { "utf8", luaopen_utf8 },
        };

        for (const luaL_Reg & library : libraries)
        {
            luaL_requiref (lua, library.name, library.func, 1);
            lua_pop (lua, 1);
        }

        lua_pushglobaltable (lua);

        const int globals = lua_gettop (lua);

        // The names of Lua itself, to know afterwards which ones are of the engine. Ours replaces these two.
        for (const char * name : { "print", "warn" })
        {
            lua_pushnil  (lua);
            lua_setfield (lua, globals, name);
        }

        std::set< std::string > of_lua;

        const auto collect = [lua, globals] (std::set< std::string > & names)
        {
            for (lua_pushnil (lua); lua_next (lua, globals); lua_pop (lua, 1))
            {
                if (lua_type (lua, -2) != LUA_TSTRING) continue;

                const std::string name = lua_tostring (lua, -2);

                // A library: what is inside it counts, not the table.
                if (lua_istable (lua, -1) && name != "_G") note_names (lua, -1, name, '.', names);
                else                                       names.insert (name);
            }
        };

        collect (of_lua);

        open_vectors (lua, globals);
        open_api     (lua, globals);
        open_objects (lua);
        open_world   (lua, globals);

        lua_pushcfunction (lua, &guarded< script_table >);
        lua_setfield      (lua, globals, "script");

        std::set< std::string > all;

        collect (all);
        std::ranges::set_difference (all, of_lua, std::inserter (state->names, state->names.end ()));

        for (const char * name : callback::all) state->names.insert (name);

        state->names.insert ("self.entity");                 // in the table of each object
        state->names.insert ("self.transform");

        for (const char * name : { "math", "string", "table", "utf8", "coroutine", "input", "quat", "physics", "sound", "animation" }) share (lua, globals, name);

        // Texts have their own way to the library, which getmetatable must not give.
        lua_pushliteral  (lua, "");
        lua_getmetatable (lua, -1);
        lua_pushboolean  (lua, 0);
        lua_setfield     (lua, -2, "__metatable");
        lua_pop          (lua, 2);

        // Reading a name that does not exist is an error...
        lua_createtable   (lua, 0, 2);
        lua_pushcfunction (lua, &guarded< missing_name >); lua_setfield (lua, -2, "__index");
        lua_pushboolean   (lua, 0);                        lua_setfield (lua, -2, "__metatable");
        lua_setmetatable  (lua, globals);

        // ...and so is writing any: the files see an empty table that reads the globals.
        lua_newtable (lua);
        lua_createtable   (lua, 0, 3);
        lua_pushvalue     (lua, globals);                    lua_setfield (lua, -2, "__index");
        lua_pushcfunction (lua, &guarded< refuse_global >);  lua_setfield (lua, -2, "__newindex");
        lua_pushboolean   (lua, 0);                          lua_setfield (lua, -2, "__metatable");
        lua_setmetatable  (lua, -2);
        lua_rawseti       (lua, LUA_REGISTRYINDEX, LUA_RIDX_GLOBALS);

        // A game makes many short values each frame, which this way of collecting frees sooner.
        lua_gc      (lua, LUA_GCGEN, 0, 0);
        lua_settop  (lua, 0);
        lua_sethook (lua, check_time, LUA_MASKCOUNT, check_every);
    }

    Lua_Runtime::~Lua_Runtime ()
    {
        if (state->lua) lua_close (state->lua);

        for (void * block : state->spare)
        {
            while (block)
            {
                void * const next = *static_cast< void ** >(block);
                std::free (block);
                block = next;
            }
        }
    }

    void Lua_Runtime::connect (const Services & services)
    {
        state->registry  = &services.registry;
        state->events    = &services.events;
        state->types     = &services.types;
        state->scene     = &services.scene;
        state->input     = &services.input;
        state->scripts   = &services.scripts;
        state->resources = services.resources;
        state->physics   = services.physics;
        state->audio     = services.audio;

        state->subscribe_engine_events ();
    }

    const std::vector< Script_Field > & Lua_Runtime::fields_of  (const std::string & file) { return state->class_of (file).fields;  }
    const std::string                 & Lua_Runtime::problem_of (const std::string & file) { return state->class_of (file).problem; }

    std::vector< std::string > Lua_Runtime::reload_changed ()
    {
        std::vector< std::string > changed;

        const std::set< std::string > users = state->forget_changed_modules ();

        for (auto & [file, script] : state->classes)
        {
            const std::filesystem::path path = platform::from_utf8 (state->root + file);
            std::error_code             error;

            const auto time = std::filesystem::last_write_time (path, error);
            if (error) continue;                                        // gone: the old one goes on

            const auto size = std::filesystem::file_size (path, error);

            // Empty: the editor of the user may be writing it. It is looked at again the next time.
            if (error || size == 0 || (time == script.time && size == script.size && !users.contains (file))) continue;

            const int before = script.version;

            state->load (file, script);
            changed.push_back (file);

            if (script.version != before && before != 0) log_info ("Script: %s reloaded", file.c_str ());
        }

        // The modules that no file of a script is, for who keeps something about them.
        for (const std::string & file : users)
        {
            if (std::ranges::find (changed, file) == changed.end ()) changed.push_back (file);
        }

        return changed;
    }

    void Lua_Runtime::set_watched (bool value)
    {
        state->watched = value;

        if (value) lua_sethook (state->lua, check_time, LUA_MASKCOUNT, check_every);
        else       lua_sethook (state->lua, nullptr, 0, 0);
    }

    void Lua_Runtime::set_time_limit (std::chrono::milliseconds value) { state->limit = value; }

    std::chrono::milliseconds Lua_Runtime::get_time_limit () const { return state->limit; }

    void Lua_Runtime::set_memory_limit (std::size_t bytes) { state->most_memory = bytes; }

    std::size_t Lua_Runtime::get_memory_limit () const { return state->most_memory; }

    std::optional< std::string > Lua_Runtime::take_scene () { return std::exchange (state->next_scene, std::nullopt); }

    void Lua_Runtime::advance (float delta_time)
    {
        state->time += delta_time;

        for (auto & [file, script] : state->classes) script.last = std::exchange (script.spent, 0.f);
    }

    std::vector< Lua_Runtime::Cost > Lua_Runtime::get_costs () const
    {
        std::vector< Cost > costs;

        for (const auto & [file, script] : state->classes) costs.push_back ({ file, script.objects, script.last });

        return costs;
    }

    std::vector< std::string > Lua_Runtime::get_names () const { return { state->names.begin (), state->names.end () }; }

    std::size_t Lua_Runtime::get_memory () const { return state->memory; }

}
