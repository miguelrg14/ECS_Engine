// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Test_Framework.hpp"

#include <components.hpp>
#include <core/Code_Place.hpp>
#include <core/Input.hpp>
#include <core/Log.hpp>
#include <core/Platform.hpp>
#include <editor/Asset_Files.hpp>
#include <scene/Scene.hpp>
#include <scene/Type_Registry.hpp>
#include <scripting/Lua_Runtime.hpp>
#include <scripting/Lua_Script.hpp>
#include <scripting/Script_Component.hpp>
#include <systems/Script_System.hpp>

// Without lua.hpp: it says extern "C", and the library is compiled as C++.
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace engine;

namespace fs = std::filesystem;

namespace
{

    /// The mistakes made on purpose are kept here: MSBuild takes a line with "ERROR:" for one of its own.
    struct Quiet
    {
        std::vector< std::string > errors;
        SDL_LogOutputFunction      before      = nullptr;
        void                     * before_data = nullptr;

        Quiet ()
        {
            SDL_LogGetOutputFunction (&before, &before_data);
            SDL_LogSetOutputFunction ([] (void * data, int, SDL_LogPriority priority, const char * message)
            {
                if (priority == SDL_LOG_PRIORITY_ERROR) static_cast< Quiet * >(data)->errors.emplace_back (message);
            },
            this);
        }

        Quiet (const Quiet & ) = delete;
       ~Quiet () { SDL_LogSetOutputFunction (before, before_data); }
    };

    struct Folder
    {
        fs::path path = fs::temp_directory_path () / ("genesis_lua_" + std::to_string (std::chrono::steady_clock::now ().time_since_epoch ().count ()));

        Folder () { fs::create_directories (path / "scripts"); }
       ~Folder () { std::error_code error; fs::remove_all (path, error); }

        void write (const std::string & file, const std::string & text) const
        {
            std::ofstream (path / file, std::ios::binary) << text;
        }

        std::string root () const { return platform::to_utf8 (path) + "/"; }
    };

    /// A script of C++ that moves what it is on, to know the order.
    class Doubler final : public Script
    {
    public:

        void on_update (float) override { get< Transform > ().position.x *= 2.f; }
        void reflect   (Archive & )     {}
    };

    class Cpp_Bob final : public Script
    {
        glm::vec3 start {};
        float     time = 0.f;

    public:

        void on_create () override { start = get< Transform > ().position; }

        void on_update (float delta_time) override
        {
            time += delta_time;
            get< Transform > ().position = start + glm::vec3(0.f, std::sin (time * 2.f) * 0.2f, 0.f);
        }
    };

    struct World
    {
        Quiet         log;                               // first: it is the last to go
        Folder        folder;
        Lua_Runtime   lua { folder.root () };            // before the registry, as in Application
        Event_Bus     events;
        Registry      registry;
        Type_Registry types;
        Scene         scene { registry, events, types };
        Input         input;
        Script_System scripts { registry, events, input };

        World ()
        {
            register_engine_types (types);

            types.set_script_files
            (
                ".lua",
                [this] (const std::string & file) -> std::unique_ptr< Script > { return std::make_unique< Lua_Script >(lua, file); },
                [] (Script & script, Archive & archive) { static_cast< Lua_Script & >(script).reflect (archive); }
            );

            lua.connect ({ registry, input });
            scripts.set_lua (lua);
        }

        Entity named (const std::string & name)
        {
            const Entity entity = registry.create ();
            registry.add< Name      >(entity, name);
            registry.add< Transform >(entity);
            return entity;
        }

        Lua_Script & add (Entity entity, const std::string & file)
        {
            if (!registry.has< Script_Component >(entity)) registry.add< Script_Component >(entity);

            return registry.get< Script_Component >(entity).bind< Lua_Script >(lua, file);
        }

        /// A file with that body in the function on_create, and an object that runs it.
        Lua_Script & run (const std::string & body, const std::string & name = "test")
        {
            folder.write ("scripts/" + name + ".lua", "local T = script ()\nfunction T:on_create ()\n" + body + "\nend\n");

            Lua_Script & script = add (named (name), "scripts/" + name + ".lua");

            frame ();
            return script;
        }

        void      frame    (float delta_time = 0.1f) { scripts.execute (delta_time); }
        glm::vec3 position (Entity entity)           { return registry.get< Transform >(entity).position; }
    };

    double number (Lua_Script & script, const std::string & field)
    {
        const Script_Value value = script.get_value (field);
        const double     * found = std::get_if< double >(&value);

        return found ? *found : -1e9;
    }

    std::string text (Lua_Script & script, const std::string & field)
    {
        const Script_Value  value = script.get_value (field);
        const std::string * found = std::get_if< std::string >(&value);

        return found ? *found : "(not a text)";
    }

    bool contains (const std::string & whole, const std::string & part) { return whole.find (part) != std::string::npos; }

}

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

TEST (fields_are_in_the_order_they_were_written)
{
    World world;

    world.folder.write ("scripts/f.lua",
        "local F = script ()\n"
        "F.zeta = 2\n F.alpha = whole (3)\n F.mid = range (2, 0, 10)\n F.flag = true\n F.word = 'hi'\n"
        "F.two = vec2 (1, 2)\n F.three = vec3 (1, 2, 3)\n F.turn = quat.angles (0, 90, 0)\n F.tint = color (1, 0.5, 0)\n"
        "F.way = choice ('walk', 'run')\n F.door = object ()\n F.noise = asset ('sound', 'sounds/knock.wav')\n"
        "F.path = points { vec3 (1, 0, 0) }\n F._hidden = 1\n function F:on_update () end\n");

    const auto & fields = world.lua.fields_of ("scripts/f.lua");

    CHECK (world.lua.problem_of ("scripts/f.lua").empty ());

    const char * const names[] { "zeta", "alpha", "mid", "flag", "word", "two", "three", "turn", "tint", "way", "door", "noise", "path" };

    CHECK (fields.size () == std::size(names));

    for (std::size_t i = 0; i < fields.size (); ++i) CHECK (fields[i].name == names[i]);

    using Kind = Script_Field::Kind;

    CHECK (fields[0].kind == Kind::number && fields[1].kind == Kind::whole && fields[2].max == 10.f);
    CHECK (fields[8].kind == Kind::color && fields[9].options.size () == 2 && fields[10].kind == Kind::object);
}

TEST (the_same_mistake_in_many_objects_is_said_once)
{
    World world;

    world.folder.write ("scripts/bad.lua", "local A = script ()\nfunction A:on_update () error ('no') end\n");

    for (int i = 0; i < 20; ++i) world.add (world.named ("bad"), "scripts/bad.lua");

    world.frame ();
    world.frame ();

    CHECK (world.log.errors.size () == 1 && contains (world.log.errors.front (), "scripts/bad.lua:2: no"));
}

TEST (the_values_of_every_kind_are_saved_and_read_back)
{
    World world;

    world.folder.write ("scripts/f.lua",
        "local F = script ()\n F.speed = 2\n F.count = whole (3)\n F.way = choice ('walk', 'run')\n F.door = object ()\n"
        "F.tint = color (1, 0, 0)\n F.path = points {}\n F.noise = asset ('sound')\n");

    const Entity door = world.named ("Door");
    const Entity lift = world.named ("Lift");

    world.add (lift, "scripts/f.lua");

    const std::string path = "scripts/f.lua.";

    world.scene.set_property (lift, path + "speed", "7.5");
    world.scene.set_property (lift, path + "count", "9");
    world.scene.set_property (lift, path + "way",   "run");
    world.scene.set_property (lift, path + "tint",  "0 1 0");
    world.scene.set_property (lift, path + "noise", "sounds/a.wav");

    auto & script = static_cast< Lua_Script & >(*world.registry.get< Script_Component >(lift).scripts.front ());

    CHECK (number (script, "speed") == 7.5 && number (script, "count") == 9 && text (script, "way") == "run");

    // A link set in Lua is saved, and found again in another copy of the scene.
    world.folder.write ("scripts/l.lua", "local L = script ()\n L.other = object ()\n function L:on_create () self.other = self.entity end\n");
    world.add (door, "scripts/l.lua");
    world.frame ();

    world.scene.from_text (world.scene.to_text ());

    const Entity found = world.scene.find ("Door");
    auto &       again = static_cast< Lua_Script & >(*world.registry.get< Script_Component >(found).scripts.front ());

    CHECK (std::get< Script_Link >(again.get_value ("other")).entity == found);

    auto & lifted = static_cast< Lua_Script & >(*world.registry.get< Script_Component >(world.scene.find ("Lift")).scripts.front ());

    CHECK (number (lifted, "speed") == 7.5 && text (lifted, "way") == "run" && text (lifted, "noise") == "sounds/a.wav");
}

TEST (a_script_runs_in_the_order_of_the_list_with_the_cpp_ones)
{
    World world;
    world.types.script< Doubler >("Doubler");
    world.folder.write ("scripts/add.lua", "local A = script ()\nfunction A:on_update () self.transform:move (vec3 (1, 0, 0)) end\n");

    const Entity first = world.named ("first"), second = world.named ("second");

    world.add (first, "scripts/add.lua");
    world.registry.get< Script_Component >(first).bind< Doubler > ();

    world.registry.add< Script_Component >(second).bind< Doubler > ();
    world.add (second, "scripts/add.lua");

    world.frame ();

    CHECK (world.position (first).x == 2.f);            // (0 + 1) * 2
    CHECK (world.position (second).x == 1.f);           // 0 * 2 + 1
}

TEST (an_error_stops_one_script_and_not_the_rest)
{
    World world;

    world.folder.write ("scripts/bad.lua",  "local A = script ()\nfunction A:on_update () self.transform:move (vec3 (1, 0, 0)) local x x.y = 1 end\n");
    world.folder.write ("scripts/good.lua", "local B = script ()\nfunction B:on_update () self.transform:move (vec3 (1, 0, 0)) end\n");

    const Entity bad = world.named ("bad"), good = world.named ("good");
    Lua_Script & script = world.add (bad, "scripts/bad.lua");

    world.add (good, "scripts/good.lua");

    world.frame ();
    world.frame ();

    CHECK (script.is_stopped () && world.position (bad).x == 1.f && world.position (good).x == 2.f);
    CHECK (world.log.errors.size () == 1);              // once, and not each frame
}

TEST (an_error_says_the_file_and_the_line)
{
    World world;

    Lua_Script & script = world.run ("local door\ndoor.open = true", "a folder with a rather long name for a script file that goes on");

    const std::string problem = script.get_problem ();
    const auto        place   = find_code_place ("Script: " + problem);

    CHECK (place && place->line == 4);
    CHECK (place->file == "scripts/a folder with a rather long name for a script file that goes on.lua");
    CHECK (contains (problem, "empty (nil)"));

    world.folder.write ("scripts/syntax.lua", "local S = script ()\nfunction S:on_create ()\n");

    CHECK (contains (world.lua.problem_of ("scripts/syntax.lua"), "'end' is missing"));
}

TEST (the_usual_errors_are_said_in_plain_words)
{
    const auto said = [] (const char * what) { return explain_error (std::string("scripts/a.lua:3: ") + what); };

    CHECK (said ("<name> or '...' expected near <eof>") .starts_with ("scripts/a.lua:3: this line is not written well"));
    CHECK (said ("attempt to call a nil value (method 'fly')") == "scripts/a.lua:3: there is no function called 'fly'");
    CHECK (said ("stack overflow") == "scripts/a.lua:3: a function calls itself without end");
    CHECK (said ("bad argument #1 to 'sin' (number expected, got nil)") == "scripts/a.lua:3: bad argument #1 to 'sin' (number expected, got nil)");
    CHECK (explain_error ("no place at all") == "no place at all");
}

TEST (a_loop_without_end_is_cut)
{
    const char * const loops[]
    {
        "while true do end",
        "while true do pcall (function () while true do end end) end",
        "while true do coroutine.resume (coroutine.create (function () while true do end end)) end",
        "local f = coroutine.wrap (function () while true do end end) f ()",
        "local t <close> = setmetatable ({}, { __close = function () while true do end end })",
        "local function f () return f () end f ()",
        "xpcall (function () while true do end end, function () while true do end end) while true do end",
        "xpcall (function () while true do end end, function () while true do end end)",
        "local f = coroutine.wrap (function () xpcall (function () while true do end end, function () while true do end end) end) f ()",
        "local bad = setmetatable ({}, { __close = function () while true do end end })\n"
        "local f = coroutine.wrap (function () local x <close> = bad while true do end end) f ()",
        "local bad = setmetatable ({}, { __close = function () while true do end end })\n"
        "local c = coroutine.create (function () local x <close> = bad while true do end end)\n"
        "coroutine.resume (c) coroutine.close (c) while true do end",
        "local mt = { __close = true } local bad = setmetatable ({}, mt) mt.__close = function () while true do end end\n"
        "local x <close> = bad while true do end",
    };

    for (const char * loop : loops)
    {
        World world;

        const auto before = std::chrono::steady_clock::now ();

        Lua_Script & script = world.run (loop);

        CHECK (script.is_stopped ());
        CHECK (find_code_place (script.get_problem ()));    // it says where
        CHECK (std::chrono::steady_clock::now () - before < std::chrono::seconds (5));
    }
}

TEST (coroutines_and_xpcall_still_work)
{
    World world;

    Lua_Script & script = world.run (R"(
        local f = coroutine.wrap (function (a) local b = coroutine.yield (a + 1) return b * 2 end)
        assert (f (1) == 2 and f (5) == 10)
        assert (not pcall (f))

        local ok, a, b = xpcall (function (x) return x, x + 1 end, error, 3)
        assert (ok and a == 3 and b == 4)

        local failed, what = xpcall (function () error ('no') end, function (m) return 'seen: ' .. m end)
        assert (not failed and what:find ('seen: ') and what:find ('no'))

        local c = coroutine.create (function () return xpcall (function () coroutine.yield (7) end, print) end)
        local _, first = coroutine.resume (c)
        local _, last  = coroutine.resume (c)
        assert (first == 7 and last == true and coroutine.close (c))

        local broken = coroutine.create (function () error ('gone') end)
        coroutine.resume (broken)
        local closed, why = coroutine.close (broken)
        assert (not closed and why:find ('gone'))
    )");

    CHECK (script.get_problem ().empty ());
}

TEST (memory_and_recursion_have_a_limit)
{
    const char * const greedy[]
    {
        "local s = string.rep ('x', 1000000000)",
        "local s = ('x'):rep (2000000000)",
        "local t = {} local s = string.rep ('x', 1000000) for i = 1, 100000 do t[i] = s .. i end",
        "local function f () return 1 + f () end f ()",
        "local function f () pcall (f) end f () error ('deep')",
        "local s = string.rep ('', 9000000000000000000) error ('repeated')",
        "table.move ({}, 1, 9000000000000000000, 2)",
        "local t = setmetatable ({}, { __len = function () return 9000000000000000000 end }) table.insert (t, 1, 0)",
    };

    for (const char * body : greedy)
    {
        World world;

        const auto before = std::chrono::steady_clock::now ();

        CHECK (world.run (body).is_stopped ());
        CHECK (std::chrono::steady_clock::now () - before < std::chrono::seconds (5));
        CHECK (world.lua.get_memory () < 260u * 1024u * 1024u);
        CHECK (!world.run ("local t = { 1, 2, 3 }", "after").is_stopped ());         // the others go on
    }
}

TEST (a_script_cannot_reach_the_disk)
{
    World world;

    Lua_Script & script = world.run (R"(
        local open = {}
        local function must_fail (name, f) if pcall (f) then open[#open + 1] = name end end

        must_fail ('io',             function () return io.open ('x') end)
        must_fail ('os',             function () return os.execute ('x') end)
        must_fail ('package',        function () return package.loadlib end)
        must_fail ('debug',          function () return debug.getregistry () end)
        must_fail ('load',           function () return load ('return 1') end)
        must_fail ('loadfile',       function () return loadfile ('x') end)
        must_fail ('dofile',         function () return dofile ('x') end)
        must_fail ('require',        function () return require ('../secret') end)
        must_fail ('collectgarbage', function () collectgarbage ('stop') end)
        must_fail ('rawset',         function () rawset (math, 'pi', 3) end)
        must_fail ('_G',             function () return _G end)
        must_fail ('dump',           function () return string.dump (function () end) end)
        must_fail ('dump of text',   function () return (''):dump () end)
        must_fail ('string meta',    function () getmetatable ('').__index.upper = nil end)
        must_fail ('a new global',   function () anything = 1 end)
        must_fail ('a global',       function () vec3 = nil end)
        must_fail ('a library',      function () math.pi = 3 end)
        must_fail ('input',          function () input.is_down = nil end)
        must_fail ('environment',    function () setmetatable (_ENV, {}) end)
        must_fail ('its metatable',  function () getmetatable (_ENV).__index.print = nil end)
        must_fail ('vector meta',    function () getmetatable (vec3 ()).__index = nil end)
        must_fail ('object meta',    function () getmetatable (self.entity).__index = nil end)
        must_fail ('finalizer',      function () setmetatable ({}, { __gc = function () while true do end end }) end)
        must_fail ('finalizer later', function () setmetatable ({}, { __gc = false }) end)

        if #open > 0 then error ('open: ' .. table.concat (open, ', ')) end
    )");

    CHECK (script.get_problem ().empty ());
}

TEST (compiled_code_and_what_is_not_text_do_not_get_in)
{
    World world;

    world.folder.write ("scripts/binary.lua", std::string("\x1bLuaT\0\x19\x93\r\n", 10));

    CHECK (!world.lua.problem_of ("scripts/binary.lua").empty ());
    CHECK (!world.lua.problem_of ("../outside.lua").empty ());

    Lua_Script & table  = world.run ("error ({})", "table");
    Lua_Script & clever = world.run ("error (setmetatable ({}, { __tostring = function () while true do end end }))", "clever");

    CHECK (contains (table .get_problem (), "not a text"));
    CHECK (contains (clever.get_problem (), "not a text"));
}

TEST (a_name_that_does_not_exist_is_an_error)
{
    World world;

    CHECK (contains (world.run ("sped = sped + 1",     "a").get_problem (), "there is nothing called 'sped'"));
    CHECK (contains (world.run ("find ('Player')",     "b").get_problem (), "not available yet"));
    CHECK (contains (world.run ("self:get ('Light')",  "c").get_problem (), "not available yet"));
    CHECK (contains (world.run ("physics.raycast ()",  "d").get_problem (), "not available yet"));
    CHECK (contains (world.run ("self.entity:add ()",  "e").get_problem (), "not available yet"));
    CHECK (contains (world.run ("self.transform:fly ()", "f").get_problem (), "a transform has nothing called 'fly'"));
}

TEST (a_vector_cannot_be_changed_by_parts)
{
    World world;

    CHECK (contains (world.run ("self.transform.position.x = 3", "a").get_problem (), "cannot be changed by parts"));

    Lua_Script & good = world.run (
        "local p = vec3 (1, 2, 3) + vec3 (1, 1, 1) * 2\n"
        "assert (p == vec3 (3, 4, 5) and p:with_x (0).x == 0 and p.x == 3 and -p == vec3 (-3, -4, -5))\n"
        "assert (vec2 (3, 4):length () == 5 and math.clamp (5, 0, 1) == 1 and math.lerp (0, 10, 0.5) == 5)\n"
        "local turned = quat.around (vec3 (0, 1, 0), 90) * vec3 (0, 0, -1)\n"
        "assert (turned:distance (vec3 (-1, 0, 0)) < 0.001)\n"
        "self.transform:look_at (vec3 (5, 0, 0))\n"
        "assert (self.transform.forward:distance (vec3 (1, 0, 0)) < 0.001)\n"
        "self.transform.position = p", "b");

    CHECK (good.get_problem ().empty ());
}

TEST (a_destroyed_object_is_known_to_be_dead)
{
    World world;

    world.folder.write ("scripts/w.lua",
        "local W = script ()\n W.target = object ()\n W.alive = true\n"
        "function W:on_update () self.alive = self.target.is_alive if not self.alive then local n = self.target.name end end\n");

    world.scene.from_text (R"({ "entities": [ { "id": 0, "components": { "Name": { "value": "target" } } },
        { "id": 1, "components": { "Name": { "value": "watcher" }, "Scripts": [ { "type": "scripts/w.lua", "target": { "entity": 0 } } ] } } ] })");

    auto & script = static_cast< Lua_Script & >(*world.registry.get< Script_Component >(world.scene.find ("watcher")).scripts.front ());

    world.frame ();

    CHECK (script.get_problem ().empty ());

    world.registry.destroy (world.scene.find ("target"));
    world.frame ();

    CHECK (contains (script.get_problem (), "does not exist any more"));
}

TEST (a_cpp_exception_becomes_an_error_of_the_script)
{
    World world;

    const std::string problem = world.run ("quat.around (vec3 (), 10)").get_problem ();

    CHECK (contains (problem, "scripts/test.lua:3:") && contains (problem, "not zero"));
}

TEST (reloading_keeps_the_values)
{
    World world;

    world.folder.write ("scripts/r.lua", "local R = script ()\n R.step = 1\n R.count = 0\n function R:on_update () self.count = self.count + self.step end\n");

    const Entity entity = world.named ("r");
    Lua_Script & script = world.add (entity, "scripts/r.lua");

    world.scene.set_property (entity, "scripts/r.lua.step", "5");
    world.frame ();

    world.folder.write ("scripts/r.lua", "local R = script ()\n R.step = 1\n R.count = 0\n function R:on_update () self.count = self.count + self.step * 100 end\n");

    CHECK (world.lua.reload_changed ().size () == 1);

    world.frame ();

    CHECK (number (script, "step") == 5 && number (script, "count") == 505);
}

TEST (a_new_default_reaches_who_had_the_old_one)
{
    World world;

    world.folder.write ("scripts/d.lua", "local D = script ()\n D.a = 1\n D.b = 1\n D.gone = 1\n");

    const Entity entity = world.named ("d");
    Lua_Script & script = world.add (entity, "scripts/d.lua");

    world.scene.set_property (entity, "scripts/d.lua.b", "7");
    world.frame ();

    world.folder.write ("scripts/d.lua", "local D = script ()\n D.a = 20\n D.b = 20\n D.fresh = 'new'\n");
    world.lua.reload_changed ();

    CHECK (number (script, "a") == 20 && number (script, "b") == 7 && text (script, "fresh") == "new");
    CHECK (std::holds_alternative< std::monostate >(script.get_value ("gone")));
}

TEST (a_file_with_a_mistake_leaves_the_old_one_running)
{
    World world;

    const std::string good = "local M = script ()\n function M:on_update () self.transform:move (vec3 (1, 0, 0)) end\n";

    world.folder.write ("scripts/m.lua", good);

    const Entity entity = world.named ("m");
    Lua_Script & script = world.add (entity, "scripts/m.lua");

    world.frame ();

    world.folder.write ("scripts/m.lua", "local M = script ()\n function M:on_update ( oops\n");
    world.lua.reload_changed ();
    world.frame ();

    CHECK (world.position (entity).x == 2.f);
    CHECK (contains (script.get_problem (), "scripts/m.lua:"));

    // Empty, as when the editor of the user is writing it: not looked at.
    world.folder.write ("scripts/m.lua", "");
    CHECK (world.lua.reload_changed ().empty ());

    world.folder.write ("scripts/m.lua", good + "-- again\n");
    world.lua.reload_changed ();

    CHECK (script.get_problem ().empty ());
}

TEST (a_fixed_error_runs_again)
{
    World world;

    Lua_Script & script = world.run ("error ('no')");

    world.folder.write ("scripts/test.lua", "local T = script ()\nfunction T:on_create () self.transform.position = vec3 (4, 0, 0) end\n");
    world.lua.reload_changed ();
    world.frame ();

    CHECK (!script.is_stopped () && world.position (world.scene.find ("test")).x == 4.f);
}

TEST (a_script_broken_from_the_start_keeps_its_values)
{
    World world;

    world.folder.write ("scripts/k.lua", "local K = script ()\n K.speed = 1\n K.other = object ()\n oops(\n");

    const std::string saved = R"({ "entities": [ { "id": 0, "components": { "Name": { "value": "a" },
        "Scripts": [ { "type": "scripts/k.lua", "speed": 4.0, "other": { "entity": 0 } } ] } } ] })";

    world.scene.from_text (saved);

    const std::string again = world.scene.to_text ();

    CHECK (contains (again, "\"speed\": 4.0") && contains (again, "\"entity\": 0"));

    world.folder.write ("scripts/k.lua", "local K = script ()\n K.speed = 1\n K.other = object ()\n");
    world.lua.reload_changed ();

    const Entity a      = world.scene.find ("a");
    auto &       script = static_cast< Lua_Script & >(*world.registry.get< Script_Component >(a).scripts.front ());

    CHECK (number (script, "speed") == 4 && std::get< Script_Link >(script.get_value ("other")).entity == a);
}

TEST (a_field_of_another_kind_keeps_its_default)
{
    World world;

    world.folder.write ("scripts/t.lua", "local T = script ()\n T.speed = 3\n T.at = vec3 (1, 1, 1)\n");

    world.scene.from_text (R"({ "entities": [ { "id": 0, "components": { "Name": { "value": "a" },
        "Scripts": [ { "type": "scripts/t.lua", "speed": "fast", "at": 5 } ] } } ] })");

    auto & script = static_cast< Lua_Script & >(*world.registry.get< Script_Component >(world.scene.find ("a")).scripts.front ());

    CHECK (number (script, "speed") == 3 && std::get< glm::vec3 >(script.get_value ("at")) == glm::vec3(1.f));
}

TEST (new_fields_do_not_make_copies_of_a_prefab_different)
{
    World world;

    world.folder.write ("scripts/p.lua", "local P = script ()\n P.a = 1\n");

    const std::string prefab = world.folder.root () + "thing.json";
    const Entity      source = world.named ("thing");

    world.add (source, "scripts/p.lua");
    world.scene.save_prefab (source, prefab);

    const Entity instance = world.scene.instantiate (prefab);

    world.folder.write ("scripts/p.lua", "local P = script ()\n P.a = 1\n P.b = 2\n");
    world.lua.reload_changed ();
    world.scene.forget_prefabs ();

    CHECK (world.scene.differences_of (instance).empty ());
}

TEST (several_objects_receive_a_change_of_a_script_and_a_duplicate_has_its_own)
{
    World world;

    world.folder.write ("scripts/s.lua", "local S = script ()\n S.a = 1\n S.b = 1\n");

    const Entity one = world.named ("one"), two = world.named ("two");

    world.add (one, "scripts/s.lua");
    world.add (two, "scripts/s.lua");

    const std::string before = world.scene.values_of (one);

    world.scene.set_property  (one, "scripts/s.lua.a", "9");
    world.scene.share_changes (one, before, { two });

    auto & other = static_cast< Lua_Script & >(*world.registry.get< Script_Component >(two).scripts.front ());

    CHECK (number (other, "a") == 9 && number (other, "b") == 1);

    const Entity copy = world.scene.duplicate (one);

    world.scene.set_property (copy, "scripts/s.lua.a", "3");

    auto & first = static_cast< Lua_Script & >(*world.registry.get< Script_Component >(one).scripts.front ());

    CHECK (number (first, "a") == 9);
}

TEST (the_text_of_a_new_script_runs)
{
    World world;

    for (const std::string name : { "Lift", "my door", "2 ways", "\xc3\xb1", "end" })
    {
        world.folder.write ("scripts/new.lua", make_script_text (name));

        World other;
        other.folder.write ("scripts/new.lua", make_script_text (name));

        CHECK (other.lua.problem_of ("scripts/new.lua").empty ());
        CHECK (other.lua.fields_of ("scripts/new.lua").size () == 1);
    }
}

TEST (a_thousand_scripts_fit_in_a_frame)
{
    World world;

    world.folder.write ("scripts/bob.lua",
        "local Bob = script ()\n"
        "function Bob:on_create () self.start = self.transform.position end\n"
        "function Bob:on_update () self.transform.position = self.start + vec3 (0, math.sin (time () * 2) * 0.2, 0) end\n");

    for (int i = 0; i < 1000; ++i) world.add (world.named ("bob"), "scripts/bob.lua");

    World cpp;

    for (int i = 0; i < 1000; ++i) cpp.registry.add< Script_Component >(cpp.named ("bob")).bind< Cpp_Bob > ();

    const auto measure = [] (World & measured, const char * what)
    {
        std::vector< double > times;

        measured.frame (1.f / 60.f);                        // on_create

        for (int i = 0; i < 300; ++i)
        {
            const auto before = std::chrono::steady_clock::now ();

            measured.frame (1.f / 60.f);

            times.push_back (std::chrono::duration< double, std::milli >(std::chrono::steady_clock::now () - before).count ());
        }

        std::ranges::sort (times);
        std::printf ("    1000 %-22s median %.3f ms, worst %.3f ms\n", what, times[150], times.back ());
        return times[150];
    };

    const double watched = measure (world, "Lua, limit on:");

    world.lua.set_watched (false);

    measure (world, "Lua, limit off:");
    measure (cpp,   "C++:");

    std::printf ("    memory of Lua: %zu KB\n", world.lua.get_memory () / 1024);

#ifdef NDEBUG
    CHECK (watched < 5.0);                                  // the machines of the CI are slower
#else
    (void)watched;
#endif
}
