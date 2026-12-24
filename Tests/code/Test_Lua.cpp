// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Test_Framework.hpp"

#include <animation/Animation_Graph.hpp>
#include <systems/Animation_System.hpp>
#include <components.hpp>
#include <core/Code_Place.hpp>
#include <core/Input.hpp>
#include <core/Log.hpp>
#include <core/Platform.hpp>
#include <events/Collision_Events.hpp>
#include <events/Ui_Events.hpp>
#include <resources/Resource_Manager.hpp>
#include <editor/Asset_Files.hpp>
#include <scene/Scene.hpp>
#include <scene/Type_Registry.hpp>
#include <scripting/Lua_Runtime.hpp>
#include <scripting/Lua_Script.hpp>
#include <scripting/Script_Help.hpp>
#include <scripting/Script_Component.hpp>
#include <systems/Physics_System.hpp>
#include <systems/Script_System.hpp>
#include <systems/Transform_System.hpp>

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
        Resource_Manager resources { folder.root () };
        Scene         scene { registry, events, types, &resources };
        Input         input;
        Script_System scripts { registry, events, input, nullptr, &resources };
        Transform_System transforms { registry };
        Physics_System   physics    { registry, events, transforms };

        World ()
        {
            register_engine_types (types);

            types.set_script_files
            (
                ".lua",
                [this] (const std::string & file) -> std::unique_ptr< Script > { return std::make_unique< Lua_Script >(lua, file); },
                [] (Script & script, Archive & archive) { static_cast< Lua_Script & >(script).reflect (archive); }
            );

            lua.connect ({ registry, events, types, scene, input, scripts, &resources, &physics });
            scripts.set_scene   (scene);
            scripts.set_physics (physics);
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

        CHECK (world.lua.get_time_limit () == std::chrono::seconds (1));      // what games get

        world.lua.set_time_limit (std::chrono::milliseconds (20));

        const auto before = std::chrono::steady_clock::now ();

        Lua_Script & script = world.run (loop);

        CHECK (script.is_stopped ());
        CHECK (find_code_place (script.get_problem ()));    // it says where
        CHECK (std::chrono::steady_clock::now () - before < std::chrono::milliseconds (600));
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

        CHECK (world.lua.get_memory_limit () == 256u * 1024u * 1024u);        // what games get

        world.lua.set_memory_limit (16u * 1024u * 1024u);

        const auto before = std::chrono::steady_clock::now ();

        CHECK (world.run (body).is_stopped ());
        CHECK (std::chrono::steady_clock::now () - before < std::chrono::seconds (5));
        CHECK (world.lua.get_memory () <= 16u * 1024u * 1024u);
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

    CHECK (contains (world.run ("sped = sped + 1",       "a").get_problem (), "there is nothing called 'sped'"));
    CHECK (contains (world.run ("physics.fly ()",        "b").get_problem (), "there is no function called 'fly'"));
    CHECK (contains (world.run ("local x = self.entity.colour", "c").get_problem (), "an object has nothing called 'colour'"));
    CHECK (contains (world.run ("self.transform:fly ()", "d").get_problem (), "a transform has nothing called 'fly'"));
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

    const Entity      source = world.named ("thing");

    world.add (source, "scripts/p.lua");
    world.scene.save_prefab (source, "thing.json");

    const Entity instance = world.scene.instantiate ("thing.json");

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

TEST (every_component_can_be_read_by_name)
{
    World world;

    int read = 0;

    for (const auto & type : world.types.components ())
    {
        if (!type.is_offered) continue;

        // The names are the ones that a wrong one answers with.
        Lua_Script & script = world.run (
            "local c = self.entity:add ('" + type.name + "')\n"
            "assert (self.entity:has ('" + type.name + "'))\n"
            "if '" + type.name + "' == 'Transform' then return end\n"
            "local ok, why = pcall (function () return c.nothing end)\n"
            "assert (not ok)\n"
            "for name in (why:match ('It has: (.*)') or ''):gmatch ('[%w_]+') do\n"
            "    local good, value = pcall (function () return c[name] end)\n"
            "    if good then\n"
            "        if value ~= nil then c[name] = value end\n"
            "    else\n"
            "        assert (value:find ('cannot be read'), value)\n"
            "    end\n"
            "end\n", type.name);

        CHECK (script.get_problem ().empty ());
        ++read;
    }

    CHECK (read > 15);
}

TEST (components_are_read_and_written)
{
    World world;

    Lua_Script & script = world.run (R"(
        assert (self:get ('Light') == nil and not self.entity:has ('Light'))
        local light = self.entity:add ('Light')
        light.intensity = 3
        light.color = vec3 (1, 0, 0)
        assert (self:get ('Light').intensity == 3 and light.color == vec3 (1, 0, 0))
        self.entity:remove ('Light')
        assert (not self.entity:has ('Light'))
        local ok, why = pcall (function () return light.intensity end)
        assert (not ok and why:find ('has no Light any more'), why)
        assert (not pcall (self.entity.remove, self.entity, 'Transform'))
        ok, why = pcall (self.entity.get, self.entity, 'Lamp')
        assert (not ok and why:find ("there is no component 'Lamp'") and why:find ('Light'), why)
        local body = self.entity:add ('Character')
        assert (body.is_grounded == false and body.velocity == vec3 (0, 0, 0))
    )");

    CHECK (script.get_problem ().empty ());

    CHECK (contains (world.run ("self.entity:add ('Light').intensity = 'much'",   "a").get_problem (), "'intensity' of Light is a number"));
    const std::string wrong = world.run ("self.entity:add ('Light').intesity = 1", "b").get_problem ();
    CHECK (contains (wrong, "Light has nothing called 'intesity'") && contains (wrong, "intensity"));
}

TEST (objects_are_found_and_their_scripts_asked)
{
    World world;

    world.folder.write ("scripts/door.lua", "local D = script ()\n D.opened = 0\n function D:on_create () self.ready = true end\n function D:open () self.opened = self.opened + 1 end\n");

    const Entity door  = world.named ("Door");
    const Entity child = world.named ("Handle");

    set_parent (world.registry, child, door);

    // The one that asks runs first: the door has not started yet.
    Lua_Script & asker = world.add (world.named ("asker"), "scripts/asker.lua");

    world.folder.write ("scripts/asker.lua", R"(local A = script ()
        function A:on_create ()
            local door = find ('Door')
            assert (door and find ('Nothing') == nil and #find_all ('Door') == 1)
            assert (door:children ()[1].name == 'Handle' and door:children ()[1].parent == door and door.parent == nil)
            local other = door:script ('door')
            assert (other.ready)
            other:open ()
            assert (door:script ('scripts/door.lua') == other and door:script ('window') == nil)
        end)");

    Lua_Script & opened = world.add (door, "scripts/door.lua");

    world.frame ();

    CHECK (asker.get_problem ().empty ());
    CHECK (number (opened, "opened") == 1);
}

TEST (objects_are_spawned_and_destroyed)
{
    World world;

    const Entity source = world.named ("Coin");
    world.scene.save_prefab (source, "coin.json");
    world.registry.destroy (source);

    Lua_Script & script = world.run (R"(
        local coin = spawn ('coin.json', vec3 (1, 2, 3))
        assert (coin.name == 'Coin' and coin.transform.position == vec3 (1, 2, 3) and coin.is_alive)
        destroy (coin)
        assert (not pcall (spawn, '../coin.json'))
    )");

    CHECK (script.get_problem ().empty ());
    CHECK (world.scene.find ("Coin") == null_entity);        // gone at the end of the pass
}

TEST (destroying_and_spawning_from_any_callback_is_safe)
{
    const char * const bodies[]
    {
        "function T:on_create () self:destroy () self.transform:move (vec3 (1, 0, 0)) end",
        "function T:on_update () self:destroy () destroy (self.entity) end",
        "function T:on_create () self:after (0, function () self:destroy () end) self:every (0.05, function () self:destroy () end) end",
        "function T:on_create () self:run (function () wait (0.1) self:destroy () wait (0) self:destroy () end) end",
        "function T:on_create () self:on ('boom', function () self:destroy () end) publish ('boom') end",
        "function T:on_update () self:destroy () end\n function T:on_destroy () spawn ('coin.json') self:destroy () end",
    };

    for (const char * body : bodies)
    {
        World world;

        world.scene.save_prefab (world.named ("Coin"), "coin.json");
        world.folder.write ("scripts/t.lua", std::string("local T = script ()\n") + body + "\n");

        const Entity entity = world.named ("t");
        Lua_Script & script = world.add (entity, "scripts/t.lua");

        CHECK (script.get_problem ().empty ());

        for (int i = 0; i < 6; ++i) { world.frame (); world.events.dispatch (); }

        CHECK (!world.registry.valid (entity));
        CHECK (world.log.errors.empty ());
    }
}

TEST (spawning_in_on_destroy_is_safe_when_the_game_ends)
{
    World world;

    world.scene.save_prefab (world.named ("Coin"), "coin.json");
    world.folder.write ("scripts/t.lua", "local T = script ()\nfunction T:on_destroy () for i = 1, 20 do spawn ('coin.json') end end\n");

    for (int i = 0; i < 20; ++i) world.add (world.named ("t"), "scripts/t.lua");

    world.frame ();
    world.scripts.finalize ();

    CHECK (world.log.errors.empty ());
    std::size_t named = 0;

    world.registry.view< Name >().each ([&] (Entity, Name & ) { ++named; });

    CHECK (named == 1 + 20 + 400);
}

TEST (both_sides_of_a_trigger_are_told)
{
    World world;

    world.folder.write ("scripts/s.lua", R"(local S = script ()
        S.entered = 0
        S.left = 0
        S.other = ''
        function S:on_trigger_enter (other) self.entered = self.entered + 1 self.other = other.name end
        function S:on_trigger_exit  (other) self.left = self.left + 1 end)");

    const Entity zone = world.named ("zone"), player = world.named ("player");

    Lua_Script & a = world.add (zone,   "scripts/s.lua");
    Lua_Script & b = world.add (player, "scripts/s.lua");

    world.events.publish (Trigger_Enter{ zone, player });
    world.events.dispatch ();                                   // before any on_update: they are woken

    CHECK (text (a, "other") == "player" && text (b, "other") == "zone");

    world.events.publish (Trigger_Exit{ zone, player });
    world.events.dispatch ();

    CHECK (number (a, "left") == 1 && number (b, "left") == 1 && number (a, "entered") == 1);
}

TEST (one_side_of_a_trigger_can_destroy_the_other)
{
    World world;

    world.folder.write ("scripts/kill.lua", "local K = script ()\nfunction K:on_trigger_enter (other) destroy (other) destroy (self.entity) end\n");
    world.folder.write ("scripts/see.lua",  "local S = script ()\n S.seen = 0\nfunction S:on_trigger_enter (other) self.seen = other.is_alive and 1 or 2 end\n");

    const Entity killer = world.named ("killer"), seen = world.named ("seen");

    world.add (killer, "scripts/kill.lua");
    world.add (seen,   "scripts/see.lua");

    world.events.publish (Trigger_Enter{ killer, seen });
    world.events.publish (Trigger_Enter{ killer, seen });
    world.events.dispatch ();
    world.frame ();

    CHECK (!world.registry.valid (killer) && !world.registry.valid (seen));

    world.events.publish (Trigger_Enter{ killer, seen });      // about what is gone
    world.events.dispatch ();

    CHECK (world.log.errors.empty ());
}

TEST (a_collision_gives_the_normal_from_the_other_one)
{
    World world;

    world.folder.write ("scripts/c.lua", "local C = script ()\n C.up = 0\nfunction C:on_collision (other, normal, speed) assert (speed > 0) self.up = normal.y end\n");

    const Entity floor = world.named ("floor"), ball = world.named ("ball");

    world.registry.add< Box_Collider >(floor).half_extents = { 5.f, 0.5f, 5.f };
    world.registry.add< Box_Collider >(ball);
    world.registry.add< Rigid_Body   >(ball);
    world.registry.get< Transform    >(ball).position = { 0.f, 2.f, 0.f };

    Lua_Script & low  = world.add (floor, "scripts/c.lua");
    Lua_Script & high = world.add (ball,  "scripts/c.lua");

    for (int i = 0; i < 90; ++i)
    {
        world.transforms.execute (1.f / 60.f);
        world.physics   .execute (1.f / 60.f);
        world.events    .dispatch ();
    }

    CHECK (world.log.errors.empty ());
    CHECK (number (high, "up") > 0.9 && number (low, "up") < -0.9);
}

TEST (clicks_and_changes_reach_the_script)
{
    World world;

    world.folder.write ("scripts/u.lua", "local U = script ()\n U.clicks = 0\n U.value = 0\n function U:on_click () self.clicks = self.clicks + 1 end\n function U:on_changed (value) self.value = value end\n");

    const Entity button = world.named ("button");
    Lua_Script & script = world.add (button, "scripts/u.lua");

    world.events.publish (Ui_Clicked{ button, "go" });
    world.events.publish (Ui_Changed{ button, 0.5f });
    world.events.dispatch ();

    CHECK (number (script, "clicks") == 1 && number (script, "value") == 0.5);
}

TEST (events_go_from_lua_to_cpp_and_back)
{
    World world;

    std::vector< std::string > actions;
    std::vector< Script_Event > sent;

    world.events.subscribe< Ui_Clicked   >([&] (const Ui_Clicked   & event) { actions.push_back (event.action); });
    world.events.subscribe< Script_Event >([&] (const Script_Event & event) { if (event.name == "picked_up") sent.push_back (event); });

    world.folder.write ("scripts/e.lua", R"(local E = script ()
        E.action = ''
        E.points = 0
        function E:on_create ()
            self:on ('ui_clicked', function (event) self.action = event.action assert (event.button == self.entity) end)
            self:on ('scored', function (event) self.points = event.points end)
            publish ('picked_up', { points = 5, by = self.entity, at = vec3 (1, 2, 3) })
            publish ('ui_clicked', { action = 'from lua' })
        end)");

    const Entity entity = world.named ("e");
    Lua_Script & script = world.add (entity, "scripts/e.lua");

    world.frame ();
    world.events.dispatch ();

    CHECK (actions.size () == 1 && actions.front () == "from lua");
    CHECK (sent.size () == 1 && sent.front ().values.size () == 3);

    world.events.publish (Ui_Clicked{ entity, "from cpp" });
    world.events.publish (Script_Event{ "scored", { { "points", 7.0 } } });
    world.events.dispatch ();

    CHECK (text (script, "action") == "from cpp" && number (script, "points") == 7);
    CHECK (world.log.errors.empty ());
}

TEST (a_mistake_in_a_callback_is_said_and_the_rest_go_on)
{
    World world;

    world.folder.write ("scripts/bad.lua",  "local B = script ()\nfunction B:on_create () self:on ('go', function () publish ('ui_clicked', { nothing = 1 }) end) end\n");
    world.folder.write ("scripts/good.lua", "local G = script ()\n G.heard = 0\nfunction G:on_create () self:on ('go', function () self.heard = self.heard + 1 publish ('after') end)\n"
                                            "self:on ('after', function () self.entity:add ('Light').intensity = 'x' end) end\n");

    Lua_Script & bad  = world.add (world.named ("bad"),  "scripts/bad.lua");
    Lua_Script & good = world.add (world.named ("good"), "scripts/good.lua");

    world.frame ();

    for (int i = 0; i < 3; ++i)
    {
        world.events.publish (Script_Event{ "go", {} });
        world.events.dispatch ();
    }

    CHECK (contains (bad.get_problem (), "scripts/bad.lua:2:") && contains (bad.get_problem (), "has nothing called 'nothing'"));
    CHECK (number (good, "heard") >= 1 && contains (good.get_problem (), "'intensity' of Light is a number"));
    CHECK (world.log.errors.size () == 2);
}

TEST (wait_continues_after_its_time)
{
    World world;

    world.folder.write ("scripts/w.lua", R"(local W = script ()
        W.log = ''
        function W:on_create ()
            self.log = self.log .. 'a'
            self:run (function ()
                wait (0.25)
                self.log = self.log .. 'b'
                wait ()
                self.log = self.log .. 'c'
            end)
            self:after (0.15, function (me) me.log = me.log .. '1' end)
            self:every (0.2,  function (me) me.log = me.log .. '2' end)
            assert (not pcall (wait, 1))
        end)");

    Lua_Script & script = world.add (world.named ("w"), "scripts/w.lua");

    const char * const after[] { "a", "a", "a12", "a12b", "a12b2c", "a12b2c" };

    for (const char * expected : after)
    {
        world.frame (0.1f);
        CHECK (text (script, "log") == expected);
    }

    CHECK (script.get_problem ().empty ());
}

TEST (a_mistake_or_a_loop_in_a_task_stops_its_script)
{
    const char * const bodies[]
    {
        "self:run (function () wait () error ('broken') end)",
        "self:run (function () wait () while true do end end)",
        "self:after (0, function () while true do end end)",
    };

    for (const char * body : bodies)
    {
        World world;

        world.lua.set_time_limit (std::chrono::milliseconds (40));

        Lua_Script & script = world.run (body);

        world.frame ();
        world.frame ();

        CHECK (script.is_stopped () && find_code_place (script.get_problem ()));
    }
}

TEST (a_saved_file_forgets_the_timers_of_the_old_one)
{
    World world;

    const std::string head = "local T = script ()\n T.count = 0\n";

    world.folder.write ("scripts/t.lua", head + "function T:on_create () self:every (0.05, function () self.count = self.count + 1 end) end\n");

    Lua_Script & script = world.add (world.named ("t"), "scripts/t.lua");

    world.frame ();
    world.frame ();

    const double before = number (script, "count");

    world.folder.write ("scripts/t.lua", head + "-- without it\n");
    world.lua.reload_changed ();
    world.frame ();
    world.frame ();

    CHECK (before > 0 && number (script, "count") == before);
}

TEST (require_shares_a_file_and_reloads_the_ones_that_use_it)
{
    World world;

    fs::create_directories (world.folder.path / "scripts" / "common");

    world.folder.write ("scripts/common/tools.lua", "local loaded = 0\n return { speed = 1, count = function () loaded = loaded + 1 return loaded end }");
    world.folder.write ("scripts/user.lua", "local tools = require 'scripts/common/tools'\n local U = script ()\n U.speed = 0\n U.count = 0\n"
                                            "function U:on_update () self.speed = tools.speed self.count = tools.count () end\n");

    Lua_Script & one = world.add (world.named ("one"), "scripts/user.lua");
    Lua_Script & two = world.add (world.named ("two"), "scripts/user.lua");

    world.frame ();

    CHECK (number (one, "speed") == 1 && number (one, "count") + number (two, "count") == 3);     // the same one for both

    world.folder.write ("scripts/common/tools.lua", "return { speed = 22, count = function () return 0 end }");
    CHECK (world.lua.reload_changed ().size () == 2);
    world.frame ();

    CHECK (number (one, "speed") == 22);

    // A mistake in it leaves the old one, and the fix is seen.
    world.folder.write ("scripts/common/tools.lua", "return { speed = , }");
    world.lua.reload_changed ();
    world.frame ();

    CHECK (number (one, "speed") == 22 && contains (one.get_problem (), "scripts/common/tools.lua:1:"));

    world.folder.write ("scripts/common/tools.lua", "return { speed = 333, count = function () return 0 end }");
    world.lua.reload_changed ();
    world.frame ();

    CHECK (number (one, "speed") == 333 && one.get_problem ().empty ());
}

TEST (require_has_its_limits)
{
    World world;

    world.folder.write ("scripts/a.lua", "require 'scripts/b'");
    world.folder.write ("scripts/b.lua", "require 'scripts/a'");

    CHECK (contains (world.run ("require 'scripts/a'",       "one")  .get_problem (), "requires itself"));
    CHECK (contains (world.run ("require 'scripts/nothing'", "two")  .get_problem (), "there is no file 'scripts/nothing.lua'"));
    CHECK (contains (world.run ("require '../secret'",       "three").get_problem (), "not a path inside the assets"));
    CHECK (contains (world.run ("require 'C:/secret'",       "four") .get_problem (), "not a path inside the assets"));
}

TEST (load_scene_waits_for_the_next_pass)
{
    World world;

    world.folder.write ("two.json", R"({ "entities": [ { "id": 0, "components": { "Name": { "value": "second" } } } ] })");
    world.folder.write ("scripts/l.lua", "local L = script ()\nfunction L:on_update () load_scene ('two.json') assert (find ('first')) end\n"
                                         "function L:on_destroy () log ('left') end\n");

    Lua_Script & script = world.add (world.named ("first"), "scripts/l.lua");

    world.frame ();

    CHECK (script.get_problem ().empty () && world.scene.find ("first") != null_entity);

    world.frame ();

    CHECK (world.scene.find ("first") == null_entity && world.scene.find ("second") != null_entity);
    CHECK (world.scene.get_path () == "two.json");
    CHECK (contains (world.run ("load_scene ('no.json')").get_problem (), "there is no scene 'no.json'"));
}

TEST (physics_and_sound_are_reached)
{
    World world;

    const Entity wall = world.named ("Wall");

    world.registry.add< Box_Collider >(wall);
    world.registry.get< Transform    >(wall).position = { 5.f, 0.f, 0.f };
    world.transforms.execute (0.f);
    world.folder.write ("beep.wav", "");

    Lua_Script & script = world.run (R"(
        local hit = physics.raycast (vec3 (), vec3 (2, 0, 0), 100)
        assert (hit and hit.entity.name == 'Wall' and math.abs (hit.distance - 4.5) < 0.01 and hit.normal.x == -1)
        assert (physics.raycast (vec3 (), vec3 (1, 0, 0), 100, { ignore = hit.entity }) == nil)
        assert (physics.overlap (vec3 (5, 0, 0), 1)[1] == hit.entity)
        assert (#physics.overlap (vec3 (-9, 0, 0), 1) == 0)
        assert (not pcall (physics.raycast, vec3 (), vec3 (), 1))
        assert (not pcall (physics.raycast, vec3 (), vec3 (1, 0, 0), 1, { ignored = hit.entity }))
        local body = self.entity:add ('Rigid_Body')
        physics.set_velocity (self.entity, vec3 (1, 2, 3))
        physics.set_turn (self.entity, vec3 (0, 1, 0))
        physics.push (self.entity, vec3 (0, 1, 0))
        assert (physics.velocity (self.entity).x ~= nil)
        sound.play ('beep.wav')
        sound.play_at ('beep.wav', vec3 (), 0.5, 2)
        assert (not pcall (sound.play, 'none.wav'))
    )");

    CHECK (script.get_problem ().empty ());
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

        for (int i = 0; i < 120; ++i)
        {
            const auto before = std::chrono::steady_clock::now ();

            measured.frame (1.f / 60.f);

            times.push_back (std::chrono::duration< double, std::milli >(std::chrono::steady_clock::now () - before).count ());
        }

        std::ranges::sort (times);
        std::printf ("    1000 %-22s median %.3f ms, worst %.3f ms\n", what, times[60], times.back ());
        return times[60];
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

TEST (the_help_has_every_name_that_lua_gives_and_no_other)
{
    World world;

    const std::vector< std::string > names = world.lua.get_names ();

    std::vector< std::string > helped;

    for (const Script_Help & each : get_script_help ()) helped.emplace_back (each.name);

    std::ranges::sort (helped);

    for (const std::string & name : names ) if (!std::ranges::binary_search (helped, name)) std::printf ("  no help: %s\n", name.c_str ());
    for (const std::string & name : helped) if (!std::ranges::binary_search (names,  name)) std::printf ("  not in Lua: %s\n", name.c_str ());

    CHECK (names == helped);
}

TEST (every_example_of_the_help_is_lua)
{
    lua_State * const state = luaL_newstate ();

    std::string bad;

    for (const Script_Help & each : get_script_help ())
    {
        if (luaL_loadstring (state, each.example) != LUA_OK) bad += std::string(each.name) + ": " + lua_tostring (state, -1) + "\n";

        lua_settop (state, 0);
    }

    lua_close (state);

    if (!bad.empty ()) std::printf ("%s", bad.c_str ());

    CHECK (bad.empty ());
}

TEST (the_annotations_for_code_editors_load_in_lua)
{
    World world;

    const std::string text = make_script_annotations (world.types);

    lua_State * const state = luaL_newstate ();

    luaL_requiref (state, "math", luaopen_math, 1);

    const bool        ran   = luaL_dostring (state, text.c_str ()) == LUA_OK;
    const std::string error = ran ? "" : lua_tostring (state, -1);

    lua_close (state);

    if (!ran) std::printf ("  %s\n", error.c_str ());

    CHECK (ran);
    CHECK (contains (text, "---@class Light\n---@field "));
    CHECK (contains (text, "---@field is_grounded boolean"));
    CHECK (contains (text, "function physics.raycast (from, direction, distance, options) end"));
    CHECK (contains (text, "function vec3_methods:cross (other) end") && !contains (text, "vec2_methods:cross"));
}

TEST (files_for_code_completion_never_touch_the_ones_of_the_user)
{
    World world;

    const fs::path project = world.folder.path;
    const fs::path engine  = project / ".genesis" / "engine.lua";

    const auto read = [] (const fs::path & path)
    {
        std::ifstream file (path, std::ios::binary);
        return std::string(std::istreambuf_iterator< char >(file), {});
    };

    CHECK (write_script_support (project, world.types));
    CHECK (contains (read (engine), "---@meta") && contains (read (project / ".luarc.json"), "Lua 5.4"));

    // Nothing changed: it is not written again.
    const auto before = fs::last_write_time (engine) - std::chrono::hours (1);
    fs::last_write_time (engine, before);

    world.folder.write (".luarc.json", "mine");

    CHECK (write_script_support (project, world.types));
    CHECK (fs::last_write_time (engine) == before && read (project / ".luarc.json") == "mine");
}

TEST (a_whole_number_stays_whole_through_events)
{
    World world;

    std::vector< Script_Event > sent;

    world.events.subscribe< Script_Event >([&] (const Script_Event & event) { sent.push_back (event); });

    world.run (
        "self:on ('scored', function (event) self._heard = tostring (event.points) .. ' ' .. tostring (event.half) end)\n"
        "self:on ('scored', function (event) self.transform.position = vec3 (math.type (event.points) == 'integer' and 1 or 0,\n"
        "                                                                   math.type (event.half) == 'float' and 1 or 0,\n"
        "                                                                   math.type (math.clamp (9, 0, 5)) == 'integer' and 1 or 0) end)\n"
        "publish ('scored', { points = 1, half = 0.5 })");

    world.events.dispatch ();

    CHECK (world.log.errors.empty ());
    CHECK (sent.size () == 1);
    CHECK (world.position (world.scene.find ("test")) == glm::vec3(1.f));

    bool whole = false;

    for (const auto & [name, value] : sent.front ().values) if (name == "points") whole = std::holds_alternative< std::int64_t >(value);

    CHECK (whole);
}

TEST (a_saved_file_is_told_to_start_its_timers_again)
{
    World world;

    const std::string body =
        "local R = script ()\n R.ticks = 0\n R.heard = 0\n R.reloads = 0\n R.creations = 0\n"
        "function R:listen ()\n"
        "  self:every (0.1, function (self) self.ticks = self.ticks + 1 end)\n"
        "  self:on ('ping', function () self.heard = self.heard + 1 end)\n"
        "end\n"
        "function R:on_create () self.creations = self.creations + 1\n self:listen () end\n"
        "function R:on_reload () self.reloads = self.reloads + 1\n self:listen () end\n";

    world.folder.write ("scripts/r.lua", body);

    Lua_Script & script = world.add (world.named ("r"), "scripts/r.lua");

    world.frame ();
    world.frame ();

    CHECK (number (script, "ticks") == 1 && number (script, "reloads") == 0);

    world.folder.write ("scripts/r.lua", body + "-- saved again\n");
    world.lua.reload_changed ();
    world.frame ();                                         // on_reload; its timers count from the next one
    world.frame ();
    world.events.publish (Script_Event{ "ping", {} });
    world.events.dispatch ();

    CHECK (world.log.errors.empty ());
    CHECK (number (script, "creations") == 1 && number (script, "reloads") == 1);
    CHECK (number (script, "ticks") == 2 && number (script, "heard") == 1);
}

TEST (the_cost_of_each_file_is_counted)
{
    World world;

    world.folder.write ("scripts/c.lua", "local C = script ()\n function C:on_update () end\n");

    const Entity first = world.named ("c");

    world.add (first, "scripts/c.lua");
    world.add (world.named ("c"), "scripts/c.lua");
    world.frame ();
    world.frame ();

    const auto costs = world.lua.get_costs ();

    CHECK (costs.size () == 1 && costs[0].file == "scripts/c.lua" && costs[0].objects == 2 && costs[0].milliseconds > 0.f);

    world.scripts.finalize ();

    CHECK (world.lua.get_costs ()[0].objects == 0);
}

TEST (the_scripts_of_the_demo_run_in_its_scene)
{
    // The files of the game of the repository, in a copy of their folder.
    const fs::path game = fs::path(__FILE__).parent_path () / ".." / ".." / "Game" / "assets";

    World world;

    for (const char * file : { "door.lua", "pickup.lua", "sentry.lua" })
    {
        fs::copy_file (game / "scripts" / file, world.folder.path / "scripts" / file);
    }

    fs::create_directories (world.folder.path / "prefabs");
    fs::create_directories (world.folder.path / "sounds");
    fs::copy_file (game / "prefabs" / "orb_burst.json", world.folder.path / "prefabs" / "orb_burst.json");

    for (const char * file : { "knock.wav", "orb.wav" }) fs::copy_file (game / "sounds" / file, world.folder.path / "sounds" / file);

    // The door and its trigger, as a file of a scene writes them: the link says which object it moves.
    world.scene.from_text (R"({ "entities": [
        { "id": 0, "components": { "Name": { "value": "Door" }, "Transform": {} } },
        { "id": 1, "components": { "Name": { "value": "Door trigger" }, "Transform": {},
            "Scripts": [ { "type": "scripts/door.lua", "door": { "entity": 0 } } ] } } ] })");

    const Entity player  = world.named ("Player");
    const Entity door    = world.scene.find ("Door");
    const Entity trigger = world.scene.find ("Door trigger");
    const Entity gem     = world.named ("Gem");
    const Entity sentry  = world.named ("Sentry");

    world.registry.get< Transform >(player).position = { 0.f, 0.f, 20.f };

    Lua_Script & opens = static_cast< Lua_Script & >(*world.registry.get< Script_Component >(trigger).scripts.front ());
    world.add (gem, "scripts/pickup.lua");
    Lua_Script & walks = world.add (sentry, "scripts/sentry.lua");

    world.frame ();

    // The sentry walks and faces where it goes.
    CHECK (world.position (sentry).x < 0.f);
    CHECK (world.registry.get< Transform >(sentry).rotation != glm::quat (1.f, 0.f, 0.f, 0.f));

    world.events.publish (Trigger_Enter{ trigger, player });
    world.events.dispatch ();

    for (int i = 0; i < 10; ++i) world.frame ();

    CHECK (world.position (door).y < -2.f);

    world.events.publish (Trigger_Enter{ gem, player });
    world.events.dispatch ();
    world.frame ();
    world.events.dispatch ();                               // what the pickup published
    world.frame ();

    CHECK (!world.registry.valid (gem));
    CHECK (number (walks, "speed") == 2.5);
    CHECK (!opens.is_stopped () && !walks.is_stopped ());
    CHECK (world.log.errors.empty ());
}

namespace
{

    /// A fox with its model below, as in the demo: "Fox" has the script and "Fox body" the Animator.
    struct Animated_World : World
    {
        Animation_System animations { registry, events };
        Entity           fox = named ("Fox"), body = named ("Fox body");

        Animated_World ()
        {
            registry.get< Transform >(body).parent = fox;

            auto model = std::make_shared< Model >();
            model->skeleton.parents      = { -1 };
            model->skeleton.rest         = Pose (1);
            model->skeleton.joints       = { 0 };
            model->skeleton.inverse_bind = { glm::mat4(1.f) };
            model->clips                 = { { "idle", 1.f, {} }, { "walk", 1.f, {} } };

            auto graph = std::make_shared< Animation_Graph >();
            graph->parameters = { { "speed" }, { "look", Animation_Graph::Kind::trigger }, { "ready", Animation_Graph::Kind::toggle } };
            graph->events     = { { "walk", 0.5f, "step" } };
            graph->layers     = { { .name = "Body", .first = "Rest",
                                    .states      = { { .name = "Rest", .clips = { { "idle" } } }, { .name = "Move", .clips = { { "walk" } } } },
                                    .transitions = { { .from = "Rest", .to = "Move", .fade = 0.f, .conditions = { { "speed", Animation_Graph::Test::greater, 1.f } } } } } };

            Animator & animator = registry.add< Animator >(body);
            animator.model = model;
            animator.graph = graph;
        }

        void tick (float delta_time = 0.1f)
        {
            frame (delta_time);
            animations.execute (delta_time);
            animations.complete ();
            events.dispatch ();
        }
    };

}

TEST (lua_drives_an_animation)
{
    Animated_World world;

    world.folder.write ("scripts/drive.lua",
        "local T = script ()\n"
        "T.first, T.now, T.read = '', '', ''\n"
        "function T:on_create ()\n"
        "  self.first = animation.state (self.entity)\n"
        "  animation.set (self.entity, 'speed', 3) animation.set (self.entity, 'ready', true) animation.trigger (self.entity, 'look')\n"
        "  self.read = string.format ('%g %s %s', animation.get (self.entity, 'speed'), animation.get (self.entity, 'ready'), animation.get (self.entity, 'look'))\n"
        "end\n"
        "function T:on_update ()\n"
        "  self.now = animation.state (self.entity, 'Body')\n"
        "  if time () > 0.55 then animation.play (self.entity, 'Rest', 0) animation.set (self.entity, 'speed', 0) end\n"
        "end\n");

    Lua_Script & script = world.add (world.fox, "scripts/drive.lua");

    for (int i = 0; i < 3; ++i) world.tick ();

    CHECK (world.log.errors.empty ());
    CHECK (text (script, "first") == "Rest" && text (script, "now") == "Move");
    CHECK (text (script, "read") == "3 true true");

    for (int i = 0; i < 6; ++i) { world.lua.advance (0.1f); world.tick (); }

    CHECK (world.registry.get< Animator >(world.body).player.get_state (*world.registry.get< Animator >(world.body).graph) == "Rest");
}

TEST (lua_hears_the_events_of_a_child)
{
    Animated_World world;

    world.folder.write ("scripts/hear.lua",
        "local T = script ()\n"
        "T.steps = 0\n"
        "T.listened = 0\n"
        "function T:on_create ()\n"
        "  animation.set (self.entity, 'speed', 3)\n"
        "  self:on ('animation_event', function (event) if event.name == 'step' and event.state == 'Move' then self.listened = self.listened + 1 end end)\n"
        "end\n"
        "function T:on_animation_event (name) if name == 'step' then self.steps = self.steps + 1 end end\n");

    Lua_Script & script = world.add (world.fox, "scripts/hear.lua");

    for (int i = 0; i < 25; ++i) world.tick ();

    CHECK (world.log.errors.empty ());
    CHECK (number (script, "steps") == 2.0 && number (script, "listened") == 2.0);
}

TEST (a_wrong_parameter_says_the_ones_there_are)
{
    Animated_World world;

    world.folder.write ("scripts/wrong.lua", "local T = script ()\nfunction T:on_create () animation.set (self.entity, 'sped', 1) end\n");
    world.add (world.fox, "scripts/wrong.lua");
    world.tick ();

    CHECK (!world.log.errors.empty () && contains (world.log.errors.front (), "the animation of Fox has no parameter 'sped'. It has: speed, look, ready"));
}
