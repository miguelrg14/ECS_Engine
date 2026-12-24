// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

// What scripts do with the rest of the scene: finding, making and destroying objects, events,
// physics, sound, timers, require and load_scene.

#include "Lua_State.hpp"

#include "audio/Audio.hpp"
#include "components/Animator.hpp"
#include "components/Name.hpp"
#include "components/Scene_Tags.hpp"
#include "components/Transform.hpp"
#include "core/Collision_Layers.hpp"
#include "core/Platform.hpp"
#include "ecs/Registry.hpp"
#include "events/Animation_Events.hpp"
#include "events/Collision_Events.hpp"
#include "events/Ui_Events.hpp"
#include "resources/Resource_Manager.hpp"
#include "scene/Scene.hpp"
#include "scene/Type_Registry.hpp"
#include "scripting/Lua_Script.hpp"
#include "scripting/Script_Component.hpp"
#include "systems/Physics_System.hpp"
#include "systems/Raycast.hpp"
#include "systems/Script_System.hpp"

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace engine
{

    namespace
    {

        /// The name under which all the events without a type of C++ are heard.
        constexpr const char * untyped = "*";

        Lua_Runtime::State & playing (lua_State * lua)
        {
            Lua_Runtime::State & state = state_of (lua);

            if (!state.registry || !state.scene || !state.scripts) throw std::runtime_error ("there is no scene");

            return state;
        }

        Entity living (lua_State * lua, int index)
        {
            Entity entity = null_entity;

            if (!to_entity (lua, index, entity)) luaL_typeerror (lua, index, "object");

            if (!playing (lua).registry->valid (entity)) throw std::runtime_error ("this object does not exist any more");

            return entity;
        }

        glm::vec3 vec3_argument (lua_State * lua, int index)
        {
            const Lua_Box * box = to_box (lua, index);

            if (!box || box->kind != Lua_Box::Kind::vec3) luaL_typeerror (lua, index, "vec3");

            return { box->v[0], box->v[1], box->v[2] };
        }

        std::string path_argument (lua_State * lua, int index)
        {
            const std::string path = luaL_checkstring (lua, index);

            if (!stays_inside (path)) throw std::runtime_error ("'" + path + "' is not a path inside the assets");

            return path;
        }

        bool file_is_there (lua_State * lua, const std::string & path)
        {
            std::error_code error;

            return std::filesystem::is_regular_file (platform::from_utf8 (state_of (lua).root + path), error);
        }

        // --------------------------------------------------------------------
        // What every script has: self:...

        Lua_Script & self_of (lua_State * lua)
        {
            Lua_Runtime::State & state = state_of (lua);

            const auto found = lua_istable (lua, 1) ? state.owners.find (lua_topointer (lua, 1)) : state.owners.end ();

            if (found == state.owners.end ()) throw std::runtime_error ("this is for self: call it as self:name (), while playing");

            return *found->second;
        }

        int self_destroy (lua_State * lua)
        {
            const Entity entity = self_of (lua).get_holder ();

            playing (lua).scripts->request_destroy (entity);
            return 0;
        }

        int self_get (lua_State * lua)
        {
            const Entity entity = self_of (lua).get_holder ();

            // The same as self.entity:get (name)
            push_entity (lua, entity);
            lua_getfield  (lua, -1, "get");
            lua_insert    (lua, -2);
            lua_pushvalue (lua, 2);
            lua_call      (lua, 2, 1);
            return 1;
        }

        int function_reference (lua_State * lua, int index)
        {
            luaL_checktype (lua, index, LUA_TFUNCTION);
            lua_pushvalue  (lua, index);
            return luaL_ref (lua, LUA_REGISTRYINDEX);
        }

        int add_timer (lua_State * lua, bool repeats)
        {
            Lua_Script & script  = self_of (lua);
            const double seconds = luaL_checknumber (lua, 2);

            if (!std::isfinite (seconds) || seconds < 0.0 || (repeats && seconds == 0.0)) throw std::runtime_error ("the seconds have to be more than zero");

            script.add_timer (function_reference (lua, 3), float(seconds), repeats);
            return 0;
        }

        int self_after (lua_State * lua) { return add_timer (lua, false); }
        int self_every (lua_State * lua) { return add_timer (lua, true ); }

        int self_on (lua_State * lua)
        {
            Lua_Script &      script = self_of (lua);
            const std::string event  = luaL_checkstring (lua, 2);

            state_of (lua).listen (event);
            script.add_listener (event, function_reference (lua, 3));
            return 0;
        }

        int self_run (lua_State * lua)
        {
            Lua_Script & script = self_of (lua);

            luaL_checktype (lua, 2, LUA_TFUNCTION);

            Lua_Runtime::State & state  = state_of (lua);
            lua_State * const    thread = lua_newthread (lua);

            lua_pushvalue (lua, 2);
            lua_pushvalue (lua, 1);
            lua_xmove     (lua, thread, 2);

            const int reference = luaL_ref (lua, LUA_REGISTRYINDEX);       // takes the thread
            state.tasks.insert (thread);

            lua_State * const before = state.active;

            state.active = lua;
            script.go_on (reference, thread, 1);                          // until it first waits
            state.active = before;
            return 0;
        }

        int wait_seconds (lua_State * lua)
        {
            const double seconds = luaL_optnumber (lua, 1, 0.0);

            if (!state_of (lua).tasks.contains (lua)) return luaL_error (lua, "wait () only works inside a function of self:run");

            lua_settop     (lua, 0);
            lua_pushnumber (lua, seconds);
            return lua_yield (lua, 1);
        }

        // --------------------------------------------------------------------
        // Objects

        int find_object (lua_State * lua)
        {
            const Entity found = playing (lua).scene->find (luaL_checkstring (lua, 1));

            if (found == null_entity) lua_pushnil (lua);
            else                      push_entity (lua, found);

            return 1;
        }

        int find_objects (lua_State * lua)
        {
            const std::string name = luaL_checkstring (lua, 1);

            std::vector< Entity > found;

            playing (lua).registry->view< Name >().each ([&] (Entity entity, Name & each) { if (each.value == name) found.push_back (entity); });

            lua_createtable (lua, int(found.size ()), 0);

            for (std::size_t i = 0; i < found.size (); ++i)
            {
                push_entity (lua, found[i]);
                lua_rawseti (lua, -2, lua_Integer(i + 1));
            }

            return 1;
        }

        int spawn_prefab (lua_State * lua)
        {
            Lua_Runtime::State & state  = playing (lua);
            const std::string    prefab = path_argument (lua, 1);

            // The arguments are looked at before anything is made.
            const bool      has_position = !lua_isnoneornil (lua, 2);
            const bool      has_rotation = !lua_isnoneornil (lua, 3);
            const glm::vec3 position     = has_position ? vec3_argument (lua, 2) : glm::vec3(0.f);
            const Lua_Box * rotation     = has_rotation ? to_box (lua, 3) : nullptr;

            if (has_rotation && (!rotation || rotation->kind != Lua_Box::Kind::quat)) luaL_typeerror (lua, 3, "quat");

            const Entity root = state.scene->instantiate (prefab);

            state.registry->add< Transient >(root);

            if (Transform * transform = state.registry->try_get< Transform >(root))
            {
                if (has_position) transform->position = position;
                if (has_rotation) transform->rotation = glm::quat (rotation->v[3], rotation->v[0], rotation->v[1], rotation->v[2]);
            }

            push_entity (lua, root);
            return 1;
        }

        int destroy_object (lua_State * lua)
        {
            Entity entity = null_entity;

            if (!to_entity (lua, 1, entity)) luaL_typeerror (lua, 1, "object");

            // One that is gone already is left as it is.
            if (playing (lua).registry->valid (entity)) state_of (lua).scripts->request_destroy (entity);

            return 0;
        }

        int load_scene (lua_State * lua)
        {
            const std::string path = path_argument (lua, 1);

            if (!file_is_there (lua, path)) throw std::runtime_error ("there is no scene '" + path + "'");

            playing (lua).next_scene = path;
            return 0;
        }

        // --------------------------------------------------------------------
        // Events

        Script_Value value_of_event (lua_State * lua, int index, const std::string & name)
        {
            switch (lua_type (lua, index))
            {
                case LUA_TBOOLEAN: return lua_toboolean (lua, index) != 0;
                case LUA_TNUMBER:

                    if (lua_isinteger (lua, index)) return std::int64_t(lua_tointeger (lua, index));
                    return double(lua_tonumber (lua, index));

                case LUA_TSTRING:
                {
                    std::size_t        size = 0;
                    const char * const text = lua_tolstring (lua, index, &size);
                    return std::string(text, size);
                }

                default: break;
            }

            if (Entity entity = null_entity; to_entity (lua, index, entity)) return Script_Link{ entity };

            if (const Lua_Box * box = to_box (lua, index))
            {
                if (box->kind == Lua_Box::Kind::vec2) return glm::vec2(box->v[0], box->v[1]);
                if (box->kind == Lua_Box::Kind::vec3) return glm::vec3(box->v[0], box->v[1], box->v[2]);
                if (box->kind == Lua_Box::Kind::quat) return glm::quat (box->v[3], box->v[0], box->v[1], box->v[2]);
            }

            if (lua_istable (lua, index))
            {
                Script_Field form;
                form.kind = Script_Field::Kind::points;

                if (Script_Value points; read_value (lua, index, form, points)) return points;
            }

            throw std::runtime_error ("'" + name + "' cannot travel in an event: numbers, texts, vectors, objects and lists of vec3 can");
        }

        int publish_event (lua_State * lua)
        {
            Lua_Runtime::State & state = playing (lua);
            const std::string    name  = luaL_checkstring (lua, 1);

            if (lua_isnoneornil (lua, 2)) { lua_settop (lua, 1); lua_newtable (lua); }

            luaL_checktype (lua, 2, LUA_TTABLE);
            lua_settop     (lua, 2);

            if (const Type_Registry::Event_Type * type = state.types->find_event (name))
            {
                event_from_table (lua, 2, name, type->describe, [&] (Archive & values) { type->publish (*state.events, values); });
                return 0;
            }

            Script_Event event { name, {} };

            lua_pushnil (lua);

            while (lua_next (lua, 2))
            {
                if (lua_type (lua, -2) != LUA_TSTRING) throw std::runtime_error ("the values of an event have names");

                const std::string key = lua_tostring (lua, -2);

                event.values.emplace_back (key, value_of_event (lua, lua_gettop (lua), key));
                lua_pop (lua, 1);
            }

            state.events->publish (std::move(event));
            return 0;
        }

        void push_event_value (lua_State * lua, const Script_Value & value)
        {
            if      (const bool        * flag   = std::get_if< bool        >(&value)) lua_pushboolean (lua, *flag);
            else if (const double      * number = std::get_if< double      >(&value)) lua_pushnumber  (lua, *number);
            else if (const auto        * whole  = std::get_if< std::int64_t >(&value)) lua_pushinteger (lua, lua_Integer(*whole));
            else if (const std::string * text   = std::get_if< std::string >(&value)) lua_pushlstring (lua, text->data (), text->size ());
            else if (const glm::vec2   * two    = std::get_if< glm::vec2   >(&value)) push_vec2       (lua, two->x, two->y);
            else if (const glm::vec3   * three  = std::get_if< glm::vec3   >(&value)) push_vec3       (lua, three->x, three->y, three->z);
            else if (const glm::quat   * turn   = std::get_if< glm::quat   >(&value)) push_quat       (lua, turn->x, turn->y, turn->z, turn->w);
            else if (const Script_Link * link   = std::get_if< Script_Link >(&value))
            {
                if (link->entity == null_entity) lua_pushnil (lua);
                else                             push_entity (lua, link->entity);
            }
            else if (std::holds_alternative< std::vector< glm::vec3 > >(value))
            {
                Script_Field form;
                form.kind = Script_Field::Kind::points;
                push_value (lua, form, value);
            }
            else lua_pushnil (lua);
        }

        // --------------------------------------------------------------------
        // require

        int require_file (lua_State * lua)
        {
            Lua_Runtime::State & state = state_of (lua);
            std::string          file  = path_argument (lua, 1);

            if (!file.ends_with (".lua")) file += ".lua";

            if (state.requiring) state.requiring->insert (file);

            const auto [found, is_new] = state.modules.try_emplace (file);
            Script_Module & module     = found->second;                  // a map does not move it

            if (module.running)            throw std::runtime_error ("'" + file + "' requires itself, through what it requires");
            if (module.value != LUA_NOREF) { lua_rawgeti (lua, LUA_REGISTRYINDEX, module.value); return 1; }

            const std::filesystem::path path = platform::from_utf8 (state.root + file);
            std::error_code             ignored;
            std::string                 text;

            if (!std::filesystem::is_regular_file (path, ignored) || !read_script_text (path, text))
            {
                throw std::runtime_error ("there is no file '" + file + "'");
            }

            module.time = std::filesystem::last_write_time (path, ignored);
            module.size = std::filesystem::file_size       (path, ignored);

            const std::string chunk = "@" + file;

            lua_settop (lua, 1);

            if (luaL_loadbufferx (lua, text.data (), text.size (), chunk.c_str (), "t") != LUA_OK) return lua_error (lua);

            std::set< std::string > * const requiring = state.requiring;
            Script_Class            * const loading   = state.loading;

            module.uses.clear ();
            module.running  = true;
            state.requiring = &module.uses;
            state.loading   = nullptr;                      // script () is not for these files

            const int status = lua_pcall (lua, 0, 1, 0);

            module.running  = false;
            state.requiring = requiring;
            state.loading   = loading;

            if (status != LUA_OK) return lua_error (lua);

            if (lua_isnil (lua, -1)) { lua_pop (lua, 1); lua_pushboolean (lua, 1); }

            lua_pushvalue (lua, -1);
            module.value = luaL_ref (lua, LUA_REGISTRYINDEX);
            return 1;
        }

        // --------------------------------------------------------------------
        // physics

        Query_Filter filter_of (lua_State * lua, int index, const char * function)
        {
            Query_Filter filter;

            if (lua_isnoneornil (lua, index)) return filter;

            luaL_checktype (lua, index, LUA_TTABLE);
            lua_pushnil    (lua);

            while (lua_next (lua, index))
            {
                const std::string key   = lua_type (lua, -2) == LUA_TSTRING ? lua_tostring (lua, -2) : "?";
                const int         value = lua_gettop (lua);

                if (key == "ignore")
                {
                    if (!to_entity (lua, value, filter.ignored)) throw std::runtime_error ("'ignore' is an object");
                }
                else if (key == "only_static")
                {
                    filter.only_static = lua_toboolean (lua, value) != 0;
                }
                else if (key == "layers" && lua_istable (lua, value))
                {
                    const Collision_Layers * layers = state_of (lua).physics ? state_of (lua).physics->get_layers () : nullptr;

                    filter.layers = 0;

                    for (lua_Unsigned i = 1; i <= lua_rawlen (lua, value); ++i)
                    {
                        lua_rawgeti (lua, value, lua_Integer(i));

                        const std::string name  = lua_type (lua, -1) == LUA_TSTRING ? lua_tostring (lua, -1) : "?";
                        const int         layer = layers ? layers->find (name) : -1;

                        if (layer < 0) throw std::runtime_error ("there is no collision layer '" + name + "'");

                        filter.layers |= std::uint16_t(1u << layer);
                        lua_pop (lua, 1);
                    }
                }
                else throw std::runtime_error (std::string(function) + " has no option '" + key + "': it has ignore, only_static and layers (a list)");

                lua_pop (lua, 1);
            }

            return filter;
        }

        int physics_raycast (lua_State * lua)
        {
            Lua_Runtime::State & state     = playing (lua);
            const glm::vec3      from      = vec3_argument (lua, 1);
            const glm::vec3      direction = vec3_argument (lua, 2);
            const float          distance  = float(luaL_checknumber (lua, 3));
            const Query_Filter   filter    = filter_of (lua, 4, "physics.raycast");

            if (glm::dot (direction, direction) == 0.f) throw std::runtime_error ("the direction of a ray cannot be zero");

            const auto hit = state.physics ? state.physics->raycast ({ from, glm::normalize (direction) }, distance, filter) : std::nullopt;

            if (!hit) { lua_pushnil (lua); return 1; }

            lua_createtable (lua, 0, 4);
            push_entity     (lua, hit->entity);                             lua_setfield (lua, -2, "entity");
            push_vec3       (lua, hit->point.x,  hit->point.y,  hit->point.z);  lua_setfield (lua, -2, "point");
            push_vec3       (lua, hit->normal.x, hit->normal.y, hit->normal.z); lua_setfield (lua, -2, "normal");
            lua_pushnumber  (lua, hit->distance);                           lua_setfield (lua, -2, "distance");
            return 1;
        }

        int physics_overlap (lua_State * lua)
        {
            Lua_Runtime::State & state  = playing (lua);
            const glm::vec3      center = vec3_argument (lua, 1);
            const float          radius = float(luaL_checknumber (lua, 2));
            const Query_Filter   filter = filter_of (lua, 3, "physics.overlap");

            const std::vector< Entity > found = state.physics ? state.physics->overlap (Query_Shape::sphere (radius), center, filter)
                                                              : std::vector< Entity >{};

            lua_createtable (lua, int(found.size ()), 0);

            for (std::size_t i = 0; i < found.size (); ++i)
            {
                push_entity (lua, found[i]);
                lua_rawseti (lua, -2, lua_Integer(i + 1));
            }

            return 1;
        }

        int physics_push (lua_State * lua)
        {
            const Entity    body    = living (lua, 1);
            const glm::vec3 impulse = vec3_argument (lua, 2);

            std::optional< glm::vec3 > point;

            if (!lua_isnoneornil (lua, 3)) point = vec3_argument (lua, 3);

            if (Physics_System * physics = state_of (lua).physics) physics->push (body, impulse, point);

            return 0;
        }

        int physics_velocity (lua_State * lua)
        {
            const Entity    body     = living (lua, 1);
            Physics_System * physics = state_of (lua).physics;
            const glm::vec3 velocity = physics ? physics->get_velocity (body) : glm::vec3(0.f);

            push_vec3 (lua, velocity.x, velocity.y, velocity.z);
            return 1;
        }

        int physics_set_velocity (lua_State * lua)
        {
            const Entity    body     = living (lua, 1);
            const glm::vec3 velocity = vec3_argument (lua, 2);

            if (Physics_System * physics = state_of (lua).physics) physics->set_velocity (body, velocity);

            return 0;
        }

        int physics_set_turn (lua_State * lua)
        {
            const Entity    body = living (lua, 1);
            const glm::vec3 turn = vec3_argument (lua, 2);

            if (Physics_System * physics = state_of (lua).physics) physics->set_turn (body, turn);

            return 0;
        }

        // --------------------------------------------------------------------
        // sound

        /// `first` is where the volume and the pitch are.
        void play (lua_State * lua, const std::string & path, int first, bool in_world, const glm::vec3 & position)
        {
            const float volume = float(luaL_optnumber (lua, first,     1.0));
            const float pitch  = float(luaL_optnumber (lua, first + 1, 1.0));

            if (!file_is_there (lua, path)) throw std::runtime_error ("there is no sound '" + path + "'");

            Lua_Runtime::State & state = state_of (lua);

            if (!state.audio || !state.resources) return;

            Mixer::Settings settings { .volume = volume, .pitch = pitch };
            settings.in_world = in_world;
            settings.position = position;

            state.audio->play (state.resources->sound (path), settings);
        }

        int sound_play (lua_State * lua)
        {
            play (lua, path_argument (lua, 1), 2, false, glm::vec3(0.f));
            return 0;
        }

        int sound_play_at (lua_State * lua)
        {
            const std::string path     = path_argument (lua, 1);
            const glm::vec3   position = vec3_argument (lua, 2);

            play (lua, path, 3, true, position);
            return 0;
        }

        // --------------------------------------------------------------------
        // animation

        /// The object of the first argument, or the first one under it that has an Animator: a
        /// model is usually a child of what moves it.
        struct Animated { Animator & animator; std::string name; };

        Animated animated (lua_State * lua)
        {
            const Entity entity   = living (lua, 1);
            Registry   & registry = *playing (lua).registry;

            const Name * const found = registry.try_get< Name >(entity);
            const std::string  name  = found ? found->value : "the object";

            for (const Entity each : everything_under (registry, entity))
            {
                if (Animator * animator = registry.try_get< Animator >(each)) return { *animator, name };
            }

            throw std::runtime_error (name + " has no Animator, nor anything under it");
        }

        bool has_graph (const Animator & animator) { return animator.graph && !animator.graph->layers.empty (); }

        /// The graph, for what only works with one.
        const Animation_Graph & graph_of (const Animated & target)
        {
            const auto & graph = target.animator.graph;

            if (graph && !graph->problem.empty ()) throw std::runtime_error ("the animation of " + target.name + " could not be read. " + graph->problem);
            if (!graph)                            throw std::runtime_error (target.name + " has no animation graph: give one to its Animator");

            return *graph;
        }

        /// What the player says of a name, with whose it is.
        template< typename Function >
        auto of (const Animated & target, Function && function)
        {
            try
            {
                return function ();
            }
            catch (const std::runtime_error & error)
            {
                throw std::runtime_error ("the animation of " + target.name + " has " + error.what ());
            }
        }

        Animation_Graph::Kind kind_of (const Animation_Graph & graph, const std::string & name)
        {
            for (const Animation_Graph::Parameter & parameter : graph.parameters) if (parameter.name == name) return parameter.kind;

            return Animation_Graph::Kind::number;               // the player says that there is none
        }

        int animation_set (lua_State * lua)
        {
            const Animated          target = animated (lua);
            const std::string       name   = luaL_checkstring (lua, 2);
            const Animation_Graph & graph  = graph_of (target);

            if (kind_of (graph, name) == Animation_Graph::Kind::trigger) throw std::runtime_error ("'" + name + "' is a trigger: fire it with animation.trigger");

            const float value = lua_isboolean (lua, 3) ? float(lua_toboolean (lua, 3)) : float(luaL_checknumber (lua, 3));

            of (target, [&] { target.animator.player.set (graph, name, value); });
            return 0;
        }

        int animation_get (lua_State * lua)
        {
            const Animated          target = animated (lua);
            const std::string       name   = luaL_checkstring (lua, 2);
            const Animation_Graph & graph  = graph_of (target);
            const float             value  = of (target, [&] { return target.animator.player.get (graph, name); });

            if (kind_of (graph, name) == Animation_Graph::Kind::number) lua_pushnumber  (lua, value);
            else                                                        lua_pushboolean (lua, value != 0.f);

            return 1;
        }

        int animation_trigger (lua_State * lua)
        {
            const Animated          target = animated (lua);
            const std::string       name   = luaL_checkstring (lua, 2);
            const Animation_Graph & graph  = graph_of (target);

            if (kind_of (graph, name) != Animation_Graph::Kind::trigger) throw std::runtime_error ("'" + name + "' is not a trigger of the animation of " + target.name);

            of (target, [&] { target.animator.player.set (graph, name, 1.f); });
            return 0;
        }

        int animation_play (lua_State * lua)
        {
            const Animated    target = animated (lua);
            const std::string state  = luaL_checkstring (lua, 2);
            Animator        & animator = target.animator;

            if (has_graph (animator))
            {
                const float fade = float(luaL_optnumber (lua, 3, 0.2));

                of (target, [&] { animator.player.play (*animator.graph, state, fade); });
                return 0;
            }

            if (!animator.model || !animator.model->find_clip (state)) throw std::runtime_error ("the model of " + target.name + " has no clip '" + state + "'");

            animator.clip         = state;
            animator.fade_seconds = float(luaL_optnumber (lua, 3, animator.fade_seconds));
            return 0;
        }

        int animation_state (lua_State * lua)
        {
            const Animated target = animated (lua);
            Animator     & animator = target.animator;

            if (!has_graph (animator)) { lua_pushlstring (lua, animator.clip.data (), animator.clip.size ()); return 1; }

            const auto & layers = animator.graph->layers;
            std::size_t  layer  = 0;

            if (!lua_isnoneornil (lua, 2))
            {
                const std::string wanted = luaL_checkstring (lua, 2);

                while (layer < layers.size () && layers[layer].name != wanted) ++layer;

                if (layer == layers.size ()) throw std::runtime_error ("the animation of " + target.name + " has no layer '" + wanted + "'");
            }

            // Before the first update: the one it begins with.
            const std::string & current = animator.player.get_state (*animator.graph, layer);
            const std::string & name    = current.empty () ? layers[layer].first : current;

            lua_pushlstring (lua, name.data (), name.size ());
            return 1;
        }

        void set_functions (lua_State * lua, int table, std::initializer_list< std::pair< const char *, lua_CFunction > > functions)
        {
            for (const auto & [name, function] : functions)
            {
                lua_pushcfunction (lua, function);
                lua_setfield      (lua, table, name);
            }
        }

    }

    // ------------------------------------------------------------------------

    bool stays_inside (const std::string & path)
    {
        return !path.empty () && path.front () != '/' && path.front () != '\\'
            && path.find ("..") == std::string::npos && path.find (':') == std::string::npos;
    }

    void open_world (lua_State * lua, int globals)
    {
        lua_newtable (lua);

        set_functions (lua, lua_gettop (lua),
        {
            { "destroy", &guarded< self_destroy > }, { "get",   &guarded< self_get   > }, { "on",  &guarded< self_on  > },
            { "after",   &guarded< self_after   > }, { "every", &guarded< self_every > }, { "run", &guarded< self_run > },
        });

        note_names (lua, lua_gettop (lua), "self", ':', state_of (lua).names);

        state_of (lua).methods = luaL_ref (lua, LUA_REGISTRYINDEX);

        set_functions (lua, globals,
        {
            { "find",       &guarded< find_object    > }, { "find_all", &guarded< find_objects  > },
            { "spawn",      &guarded< spawn_prefab   > }, { "destroy",  &guarded< destroy_object > },
            { "publish",    &guarded< publish_event  > }, { "require",  &guarded< require_file  > },
            { "load_scene", &guarded< load_scene     > }, { "wait",     &guarded< wait_seconds  > },
        });

        lua_newtable (lua);
        set_functions (lua, lua_gettop (lua),
        {
            { "raycast",      &guarded< physics_raycast      > }, { "overlap",  &guarded< physics_overlap  > },
            { "push",         &guarded< physics_push         > }, { "velocity", &guarded< physics_velocity > },
            { "set_velocity", &guarded< physics_set_velocity > }, { "set_turn", &guarded< physics_set_turn > },
        });
        lua_setfield (lua, globals, "physics");

        lua_newtable (lua);
        set_functions (lua, lua_gettop (lua), { { "play", &guarded< sound_play > }, { "play_at", &guarded< sound_play_at > } });
        lua_setfield (lua, globals, "sound");

        lua_newtable (lua);
        set_functions (lua, lua_gettop (lua),
        {
            { "set",  &guarded< animation_set  > }, { "get",   &guarded< animation_get   > }, { "trigger", &guarded< animation_trigger > },
            { "play", &guarded< animation_play > }, { "state", &guarded< animation_state > },
        });
        lua_setfield (lua, globals, "animation");
    }

    // ------------------------------------------------------------------------
    // From C++ to the scripts

    void Lua_Runtime::State::listen (const std::string & event)
    {
        if (!events || !types) return;

        const Type_Registry::Event_Type * type = types->find_event (event);

        if (!heard.insert (type ? event : untyped).second) return;

        const std::weak_ptr< bool > living_state = alive;

        if (type)
        {
            type->subscribe (*events, [this, living_state, event] (const Type_Registry::Event_Visit & visit)
            {
                if (living_state.expired ()) return;

                tell (event, [&visit] (lua_State * state)
                {
                    lua_newtable (state);
                    event_to_table (state, visit);
                });
            });
        }
        else
        {
            events->subscribe< Script_Event >([this, living_state] (const Script_Event & sent)
            {
                if (living_state.expired ()) return;

                tell (sent.name, [&sent] (lua_State * state)
                {
                    lua_createtable (state, 0, int(sent.values.size ()));

                    for (const auto & [name, value] : sent.values)
                    {
                        push_event_value (state, value);
                        lua_setfield     (state, -2, name.c_str ());
                    }
                });
            });
        }
    }

    void Lua_Runtime::State::tell (const std::string & event, const std::function< void (lua_State *) > & push)
    {
        // A copy: a script can start listening while it is told.
        const std::vector< Lua_Script * > told = listening;

        for (Lua_Script * script : told)
        {
            if (std::ranges::find (listening, script) != listening.end ()) script->hear (event, push);
        }
    }

    void Lua_Runtime::State::call_back (Entity entity, const char * function, const std::function< int (lua_State *) > & push)
    {
        if (!registry || !registry->valid (entity)) return;

        // The component is looked for each time: what a script does can move it.
        for (std::size_t i = 0; ; ++i)
        {
            Script_Component * component = registry->valid (entity) ? registry->try_get< Script_Component >(entity) : nullptr;

            if (!component || i >= component->scripts.size ()) return;

            auto * script = dynamic_cast< Lua_Script * >(component->scripts[i].get ());

            if (script && script->wake (entity)) script->callback (function, push);
        }
    }

    void Lua_Runtime::State::subscribe_engine_events ()
    {
        const std::weak_ptr< bool > living_state = alive;

        const auto other_of = [] (Entity other)
        {
            return [other] (lua_State * state) { push_entity (state, other); return 1; };
        };

        events->subscribe< Trigger_Enter >([this, living_state, other_of] (const Trigger_Enter & event)
        {
            if (living_state.expired ()) return;

            call_back (event.trigger, callback::trigger_enter, other_of (event.other));
            call_back (event.other,   callback::trigger_enter, other_of (event.trigger));
        });

        events->subscribe< Trigger_Exit >([this, living_state, other_of] (const Trigger_Exit & event)
        {
            if (living_state.expired ()) return;

            call_back (event.trigger, callback::trigger_exit, other_of (event.other));
            call_back (event.other,   callback::trigger_exit, other_of (event.trigger));
        });

        events->subscribe< Collision_Enter >([this, living_state] (const Collision_Enter & event)
        {
            if (living_state.expired ()) return;

            // The normal goes from the other one towards the object that is told.
            const auto side = [&event] (Entity other, float sign)
            {
                return [&event, other, sign] (lua_State * state)
                {
                    push_entity    (state, other);
                    push_vec3      (state, event.normal.x * sign, event.normal.y * sign, event.normal.z * sign);
                    lua_pushnumber (state, event.impact_speed);
                    return 3;
                };
            };

            call_back (event.a, callback::collision, side (event.b,  1.f));
            call_back (event.b, callback::collision, side (event.a, -1.f));
        });

        events->subscribe< Animation_Event >([this, living_state] (const Animation_Event & event)
        {
            if (living_state.expired ()) return;

            // Also what it hangs from: the script is usually there, and the model below.
            for (Entity entity = event.entity; registry->valid (entity); )
            {
                const Transform * const transform = registry->try_get< Transform >(entity);
                const Entity            parent    = transform ? transform->parent : null_entity;

                call_back (entity, callback::animation_event, [&event] (lua_State * state) { lua_pushlstring (state, event.name.data (), event.name.size ()); return 1; });

                entity = parent;
            }
        });

        events->subscribe< Ui_Clicked >([this, living_state] (const Ui_Clicked & event)
        {
            if (living_state.expired ()) return;

            call_back (event.button, callback::click, [] (lua_State * ) { return 0; });
        });

        events->subscribe< Ui_Changed >([this, living_state] (const Ui_Changed & event)
        {
            if (living_state.expired ()) return;

            call_back (event.bar, callback::changed, [&event] (lua_State * state) { lua_pushnumber (state, event.value); return 1; });
        });
    }

}
