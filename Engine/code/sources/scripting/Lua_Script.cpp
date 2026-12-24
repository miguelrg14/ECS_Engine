// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "scripting/Lua_Script.hpp"

#include "Lua_State.hpp"
#include "../scene/Json_Archive.hpp"

#include "components/Name.hpp"
#include "components/Transform.hpp"
#include "core/Code_Place.hpp"
#include "core/Log.hpp"
#include "ecs/Registry.hpp"

#include <glm/vec3.hpp>

#include <algorithm>
#include <cmath>
#include <exception>
#include <utility>

namespace engine
{

    namespace
    {

        /// Shows one value to the archive, and takes what the archive leaves in it.
        void visit (Archive & archive, const Script_Field & field, Script_Value & value)
        {
            using Kind = Script_Field::Kind;

            const char * const name = field.name.c_str ();

            switch (field.kind)
            {
                case Kind::toggle:
                {
                    bool flag = std::get< bool >(value);
                    archive.field (name, flag);
                    value = flag;
                    break;
                }

                case Kind::number:
                {
                    const float before = float(std::get< double >(value));
                    float       number = before;

                    if (field.max > field.min) archive.range (name, number, field.min, field.max);
                    else                       archive.field (name, number);

                    if (number != before) value = double(number);       // the double of the script stays
                    break;
                }

                case Kind::whole:
                {
                    int number = int(std::llround (std::get< double >(value)));
                    archive.field (name, number);
                    value = double(number);
                    break;
                }

                case Kind::text:
                {
                    archive.field (name, std::get< std::string >(value));
                    break;
                }

                case Kind::choice:
                {
                    std::vector< const char * > names;
                    for (const std::string & option : field.options) names.push_back (option.c_str ());

                    const auto found = std::ranges::find (field.options, std::get< std::string >(value));
                    int        index = found == field.options.end () ? -1 : int(found - field.options.begin ());

                    archive.choice (name, index, names);

                    if (index >= 0 && index < int(field.options.size ())) value = field.options[std::size_t(index)];
                    break;
                }

                case Kind::vec2:     archive.field (name, std::get< glm::vec2 >(value)); break;
                case Kind::vec3:     archive.field (name, std::get< glm::vec3 >(value)); break;
                case Kind::color:    archive.color (name, std::get< glm::vec3 >(value)); break;
                case Kind::rotation: archive.field (name, std::get< glm::quat >(value)); break;
                case Kind::points:   archive.field (name, std::get< std::vector< glm::vec3 > >(value)); break;
                case Kind::object:   archive.link  (name, std::get< Script_Link >(value).entity); break;
                case Kind::asset:    archive.asset (name, std::get< std::string >(value), field.asset); break;
            }
        }

        /// A value of another kind keeps the one there is: it must not stop the whole scene.
        void visit_safely (Archive & archive, const std::string & file, const Script_Field & field, Script_Value & value)
        {
            try
            {
                visit (archive, field, value);
            }
            catch (const std::exception & exception)
            {
                log_warning ("Script: %s: the value of '%s' is not of its kind (%s)", file.c_str (), field.name.c_str (), exception.what ());
            }
        }

    }

    Lua_Script::Lua_Script (Lua_Runtime & given_runtime, std::string given_file)
    :
        runtime(given_runtime),
        file   (std::move(given_file))
    {
    }

    Lua_Script::~Lua_Script () { release (); }

    Script_Class & Lua_Script::script_class ()
    {
        if (!of_file) of_file = &runtime.state->class_of (file);    // it stays in its place in the map

        return *of_file;
    }

    bool Lua_Script::sync ()
    {
        Script_Class & script = script_class ();

        if (script.version == 0) return false;
        if (script.version == version) return true;

        pull ();

        // A value stays if the field is still there with the same kind. One that was still the old
        // first value takes the new one.
        std::vector< Slot > next;

        for (const Script_Field & field : script.fields)
        {
            Slot slot { field, field.first };

            const auto old = std::ranges::find (slots, field.name, [] (const Slot & each) -> const std::string & { return each.field.name; });

            if (old != slots.end () && old->field.kind == field.kind && old->value != old->field.first) slot.value = old->value;

            if (field.kind == Script_Field::Kind::choice && std::ranges::find (field.options, std::get< std::string >(slot.value)) == field.options.end ())
            {
                slot.value = field.first;
            }

            next.push_back (std::move(slot));
        }

        // What was kept while the file could not be read.
        if (kept.json != "{}")
        {
            const Json  values = Json::parse (kept.json);
            Json_Reader reader (values, nullptr, [this] (int place)
            {
                return place >= 0 && std::size_t(place) < kept.links.size () ? kept.links[std::size_t(place)] : null_entity;
            });

            for (Slot & slot : next) visit_safely (reader, file, slot.field, slot.value);

            kept = {};
        }

        std::vector< Slot > before = std::move(slots);

        slots   = std::move(next);
        version = script.version;
        stopped = false;
        error.clear ();

        if (instance != LUA_NOREF)
        {
            std::string ignored;

            runtime.state->protect ([&] (lua_State * lua)
            {
                lua_rawgeti (lua, LUA_REGISTRYINDEX, instance);

                for (const Slot & old : before)             // the ones that are gone
                {
                    lua_pushstring (lua, old.field.name.c_str ());
                    lua_pushnil    (lua);
                    lua_rawset     (lua, 1);
                }
            },
            ignored);

            for (const Slot & slot : slots) push (slot);
        }

        return true;
    }

    void Lua_Script::reflect (Archive & archive)
    {
        if (!sync ()) { archive.keep (kept); return; }

        pull ();

        for (Slot & slot : slots)
        {
            const Script_Value before = slot.value;

            visit_safely (archive, file, slot.field, slot.value);

            if (instance != LUA_NOREF && before != slot.value) push (slot);
        }
    }

    void Lua_Script::pull ()
    {
        if (instance == LUA_NOREF) return;

        std::string ignored;

        runtime.state->protect ([&] (lua_State * lua)
        {
            lua_rawgeti (lua, LUA_REGISTRYINDEX, instance);

            for (Slot & slot : slots)
            {
                lua_pushstring (lua, slot.field.name.c_str ());
                lua_rawget     (lua, 1);
                read_value     (lua, -1, slot.field, slot.value);
                lua_pop        (lua, 1);
            }
        },
        ignored);
    }

    void Lua_Script::push (const Slot & slot)
    {
        std::string ignored;

        runtime.state->protect ([&] (lua_State * lua)
        {
            lua_rawgeti    (lua, LUA_REGISTRYINDEX, instance);
            lua_pushstring (lua, slot.field.name.c_str ());
            push_value     (lua, slot.field, slot.value);
            lua_rawset     (lua, 1);
        },
        ignored);
    }

    void Lua_Script::create ()
    {
        Lua_Runtime::State & state = *runtime.state;
        Script_Class       & script = script_class ();
        std::string          problem;

        if (state.instances == 0) state.time = 0.0;

        const bool good = state.protect ([&] (lua_State * lua)
        {
            lua_createtable  (lua, 0, int(slots.size ()) + 2);
            lua_rawgeti      (lua, LUA_REGISTRYINDEX, script.meta);
            lua_setmetatable (lua, -2);

            lua_pushliteral (lua, "entity");
            push_entity     (lua, entity ());
            lua_rawset      (lua, 1);

            lua_pushliteral (lua, "transform");
            push_transform  (lua, entity ());
            lua_rawset      (lua, 1);

            for (const Slot & slot : slots)
            {
                lua_pushstring (lua, slot.field.name.c_str ());
                push_value     (lua, slot.field, slot.value);
                lua_rawset     (lua, 1);
            }

            instance = luaL_ref (lua, LUA_REGISTRYINDEX);
        },
        problem);

        if (good) ++state.instances;
        else      fail (problem);
    }

    void Lua_Script::release ()
    {
        if (instance == LUA_NOREF) return;

        luaL_unref (runtime.state->lua, LUA_REGISTRYINDEX, instance);

        instance = LUA_NOREF;
        --runtime.state->instances;
    }

    void Lua_Script::start ()
    {
        if (instance == LUA_NOREF) create ();
        if (stopped) return;

        started = true;
        call ("on_create", nullptr);

        if (stopped) started = false;                       // it is tried again when the file is saved
    }

    void Lua_Script::call (const char * function, const float * delta_time)
    {
        std::string problem;

        const bool good = runtime.state->protect ([&] (lua_State * lua)
        {
            lua_rawgeti (lua, LUA_REGISTRYINDEX, instance);

            if (lua_getfield (lua, 1, function) != LUA_TFUNCTION) return;

            lua_pushvalue (lua, 1);
            if (delta_time) lua_pushnumber (lua, *delta_time);

            lua_call (lua, delta_time ? 2 : 1, 0);
        },
        problem);

        if (!good) fail (problem);
    }

    void Lua_Script::fail (const std::string & message)
    {
        stopped = true;

        std::string text = message;

        if (const std::size_t end = text.find (".lua:"); text.starts_with ("...") && end != std::string::npos) text = file + text.substr (end + 4);
        else if (text.find (".lua") == std::string::npos) text = file + ": " + text;

        error = explain_error (text);

        // One line for each mistake, not one for each object or frame.
        if (runtime.state->said.insert (error).second)
        {
            const Name * name = registry ().try_get< Name >(entity ());

            log_error ("Script: %s (on '%s'; it stops there until the file is saved)", error.c_str (), name ? name->value.c_str () : "an object");
        }

        // What it was holding is given back.
        if (message.find ("not enough memory") != std::string::npos)
        {
            release ();
            lua_gc (runtime.state->lua, LUA_GCCOLLECT);
        }
    }

    void Lua_Script::on_create ()
    {
        if (!started && sync () && !stopped) start ();
    }

    void Lua_Script::on_update (float delta_time)
    {
        if (!sync () || stopped) return;

        if (!started) start ();
        if (!stopped) call ("on_update", &delta_time);
    }

    void Lua_Script::on_destroy ()
    {
        if (started && !stopped && instance != LUA_NOREF) call ("on_destroy", nullptr);

        pull    ();
        release ();
        started = stopped = false;
        error.clear ();
    }

    Script_Value Lua_Script::get_value (const std::string & name)
    {
        if (!sync ()) return {};

        pull ();

        const auto found = std::ranges::find (slots, name, [] (const Slot & each) -> const std::string & { return each.field.name; });

        return found == slots.end () ? Script_Value{} : found->value;
    }

    std::string Lua_Script::get_problem ()
    {
        const Script_Class & script = script_class ();

        if (!script.problem.empty ()) return script.problem;

        return version == script.version ? error : std::string{};
    }

}
