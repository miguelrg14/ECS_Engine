// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

// What scripts can use, described once. Whoever adds a function to Lua adds its line here: the
// tests fail until it is done.

#include "scripting/Script_Help.hpp"

#include "core/Log.hpp"
#include "core/Platform.hpp"
#include "ecs/Registry.hpp"
#include "scene/Archive.hpp"
#include "scene/Type_Registry.hpp"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string_view>

namespace engine
{

    namespace
    {

        using Group = Script_Help::Group;

        // In the types, V is the vector that the method is of.
        const Script_Help help[]
        {
            // ---- What the engine calls

            { Group::callbacks, "on_create", "", "", "Called once, when the game starts or the object appears.",
              "function Door:on_create ()\n    self.closed = self.transform.position\nend" },
            { Group::callbacks, "on_update", "dt: number", "", "Called every frame; dt is the seconds since the last one.",
              "function Door:on_update (dt)\n    self.transform:turn (vec3 (0, 1, 0), 90 * dt)\nend" },
            { Group::callbacks, "on_destroy", "", "", "Called when the game stops or the object goes away.",
              "function Door:on_destroy ()\n    log (\"gone\")\nend" },
            { Group::callbacks, "on_reload", "", "", "Called after the file is saved while playing: start timers, tasks and listeners here again.",
              "function Door:listen ()\n    self:every (1, function (self) log (\"tick\") end)\nend\n\nfunction Door:on_create () self:listen () end\nfunction Door:on_reload () self:listen () end" },
            { Group::callbacks, "on_trigger_enter", "other: Object", "", "A body went into a trigger; both sides are told.",
              "function Door:on_trigger_enter (other)\n    if other.name == \"Player\" then log (\"hello\") end\nend" },
            { Group::callbacks, "on_trigger_exit", "other: Object", "", "A body went out of a trigger.",
              "function Door:on_trigger_exit (other)\n    log (other.name, \"left\")\nend" },
            { Group::callbacks, "on_collision", "other: Object, normal: vec3, speed: number", "", "Two solids began to touch; the normal points from the other one to this one.",
              "function Crate:on_collision (other, normal, speed)\n    if speed > 4 then sound.play_at (\"sounds/knock.wav\", self.transform.position) end\nend" },
            { Group::callbacks, "on_click", "", "", "The button of this object was clicked.",
              "function Menu:on_click ()\n    load_scene \"scenes/arena.json\"\nend" },
            { Group::callbacks, "on_changed", "value: number", "", "The player moved the bar of this object.",
              "function Volume:on_changed (value)\n    log (\"now at\", value)\nend" },

            // ---- Objects

            { Group::callbacks, "on_animation_event", "name: string", "", "A mark of a clip went by, on this object or one under it.",
              "function Fox:on_animation_event (name)\n    if name == \"step\" then sound.play (\"sounds/land.wav\", 0.1) end\nend" },
            { Group::object, "self.entity", nullptr, "Object", "The object that has the script.",
              "log (self.entity.name)" },
            { Group::object, "self.transform", nullptr, "Transform", "Its place, turn and size.",
              "self.transform.position = vec3 (0, 1, 0)" },
            { Group::object, "object.name", nullptr, "string", "The name of an object, to read.",
              "if other.name == \"Player\" then end" },
            { Group::object, "object.is_alive", nullptr, "boolean", "False once destroyed: the only thing that a dead object answers.",
              "if self.target and self.target.is_alive then end" },
            { Group::object, "object.transform", nullptr, "Transform", "The transform of another object.",
              "local where = other.transform.position" },
            { Group::object, "object.parent", nullptr, "Object?", "The object it hangs from, or nil.",
              "local above = self.entity.parent" },
            { Group::object, "object:children", "", "Object[]", "The objects that hang from it.",
              "for _, child in ipairs (self.entity:children ()) do log (child.name) end" },
            { Group::object, "object:script", "name: string", "Script?", "The self of another script of the object, or nil.",
              "local door = find (\"Door\"):script (\"door\")" },
            { Group::object, "self:destroy", "", "", "Removes this object, and what hangs from it, when the scripts have run.",
              "self:destroy ()" },

            // ---- Transform

            { Group::transform, "transform.position", nullptr, "vec3", "Where it is, inside its parent.",
              "self.transform.position = self.transform.position + vec3 (0, dt, 0)" },
            { Group::transform, "transform.rotation", nullptr, "quat", "How it is turned.",
              "self.transform.rotation = quat.angles (0, 90, 0)" },
            { Group::transform, "transform.scale", nullptr, "vec3", "How big it is.",
              "self.transform.scale = vec3 (2, 2, 2)" },
            { Group::transform, "transform.angles", nullptr, "vec3", "The turn as degrees around x, y and z.",
              "self.transform.angles = vec3 (0, 45, 0)" },
            { Group::transform, "transform.world_position", nullptr, "vec3", "Where it is in the world, to read; a new object has it in the next frame.",
              "local here = self.transform.world_position" },
            { Group::transform, "transform.forward", nullptr, "vec3", "The way it faces (-Z), to read.",
              "local ahead = self.transform.position + self.transform.forward" },
            { Group::transform, "transform.right", nullptr, "vec3", "Its right, to read.",
              "self.transform:move (self.transform.right * dt)" },
            { Group::transform, "transform.up", nullptr, "vec3", "Its up, to read.",
              "local above = self.transform.position + self.transform.up" },
            { Group::transform, "transform:move", "by: vec3", "", "Adds to the position.",
              "self.transform:move (vec3 (0, 0, -3) * dt)" },
            { Group::transform, "transform:turn", "axis: vec3, degrees: number", "", "Turns around an axis of the parent.",
              "self.transform:turn (vec3 (0, 1, 0), 90 * dt)" },
            { Group::transform, "transform:look_at", "point: vec3", "", "Faces a point of the world.",
              "self.transform:look_at (find (\"Player\").transform.world_position)" },

            // ---- Vectors

            { Group::vectors, "vec2", "x?: number, y?: number", "vec2", "A vector of two numbers; + - * / and == work on it.",
              "local screen = vec2 (10, 20)" },
            { Group::vectors, "vec3", "x?: number, y?: number, z?: number", "vec3", "A vector of three numbers, with x, y and z to read. It cannot be changed by parts.",
              "local up = vec3 (0, 1, 0) * 3" },
            { Group::vectors, "vec:length", "", "number", "How long it is.",
              "local far = (there - here):length ()" },
            { Group::vectors, "vec:normalized", "", "V", "The same way, with length 1.",
              "local way = (there - here):normalized ()" },
            { Group::vectors, "vec:dot", "other: V", "number", "Dot product.",
              "local facing = self.transform.forward:dot (way) > 0" },
            { Group::vectors, "vec:distance", "other: V", "number", "How far one point is from another.",
              "if here:distance (there) < 2 then end" },
            { Group::vectors, "vec:lerp", "to: V, t: number", "V", "Part of the way to another one, t from 0 to 1.",
              "local middle = here:lerp (there, 0.5)" },
            { Group::vectors, "vec:with_x", "x: number", "V", "A copy with another x.",
              "self.transform.position = self.transform.position:with_x (3)" },
            { Group::vectors, "vec:with_y", "y: number", "V", "A copy with another y.",
              "local flat = way:with_y (0)" },
            { Group::vectors, "vec:with_z", "z: number", "V", "A copy of a vec3 with another z.",
              "local moved = here:with_z (0)" },
            { Group::vectors, "vec:cross", "other: V", "V", "Cross product of two vec3.",
              "local side = way:cross (vec3 (0, 1, 0))" },

            // ---- Rotations

            { Group::rotations, "quat.angles", "x: number, y: number, z: number", "quat", "A turn from degrees; q * v turns a vector and q * q adds turns.",
              "local turned = quat.angles (0, 90, 0) * vec3 (1, 0, 0)" },
            { Group::rotations, "quat.around", "axis: vec3, degrees: number", "quat", "A turn around an axis.",
              "local spin = quat.around (vec3 (0, 1, 0), 45)" },
            { Group::rotations, "quat.look", "way: vec3", "quat", "The turn that faces that way.",
              "self.transform.rotation = quat.look (vec3 (1, 0, 0))" },
            { Group::rotations, "quat.slerp", "from: quat, to: quat, t: number", "quat", "Part of the way from one turn to another.",
              "self.transform.rotation = quat.slerp (self.transform.rotation, goal, 5 * dt)" },

            // ---- Input

            { Group::input, "input.is_down", "action: string", "boolean", "While the key or button of an action is held.",
              "if input.is_down (\"jump\") then end" },
            { Group::input, "input.was_pressed", "action: string", "boolean", "Only in the frame in which it goes down.",
              "if input.was_pressed (\"restart\") then end" },
            { Group::input, "input.was_released", "action: string", "boolean", "Only in the frame in which it is let go.",
              "if input.was_released (\"jump\") then end" },
            { Group::input, "input.direction", "action: string", "vec2", "Which way an action of four directions points.",
              "local way = input.direction (\"move\")" },
            { Group::input, "input.mouse_delta", "", "vec2", "How far the mouse moved in this frame.",
              "local turn = input.mouse_delta ().x" },
            { Group::input, "input.is_menu_open", "", "boolean", "True while a menu of the game has the input.",
              "if input.is_menu_open () then return end" },

            // ---- The scene

            { Group::world, "find", "name: string", "Object?", "The first object with that name, or nil. It looks at all of them: keep what it gives.",
              "self.player = find (\"Player\")" },
            { Group::world, "find_all", "name: string", "Object[]", "All the objects with that name.",
              "for _, coin in ipairs (find_all (\"Coin\")) do destroy (coin) end" },
            { Group::world, "spawn", "prefab: string, position?: vec3, rotation?: quat", "Object", "A copy of a prefab; it is not saved with the scene.",
              "spawn (\"prefabs/orb_burst.json\", self.transform.world_position)" },
            { Group::world, "destroy", "object: Object", "", "Removes an object, and what hangs from it, when the scripts have run.",
              "destroy (other)" },
            { Group::world, "load_scene", "path: string", "", "Changes the scene before the scripts of the next frame.",
              "load_scene \"scenes/arena.json\"" },

            // ---- Components

            { Group::components, "object:get", "name: string", "Component?", "A component of the object, or nil. Its fields are the ones of the scene files.",
              "local light = self.entity:get (\"Light\")\nif light then light.intensity = 3 end" },
            { Group::components, "self:get", "name: string", "Component?", "The same as self.entity:get.",
              "local body = self:get (\"Rigid_Body\")" },
            { Group::components, "object:has", "name: string", "boolean", "Whether the object has a component.",
              "if other:has (\"Character\") then end" },
            { Group::components, "object:add", "name: string", "Component", "Adds a component, or gives the one that is there.",
              "self.entity:add (\"Light\").intensity = 2" },
            { Group::components, "object:remove", "name: string", "", "Takes a component away.",
              "self.entity:remove (\"Light\")" },

            // ---- Events

            { Group::events, "publish", "name: string, values?: table", "", "Tells an event to whoever listens, in Lua or in C++, after the scripts of the frame.",
              "publish (\"picked_up\", { points = 1, by = self.entity })" },
            { Group::events, "self:on", "name: string, action: fun(event: table)", "", "Listens to an event while the object exists.",
              "self:on (\"picked_up\", function (event) log (event.points) end)" },

            // ---- Time

            { Group::time, "time", "", "number", "Seconds of game since it started.",
              "local height = math.sin (time ()) * 0.5" },
            { Group::time, "self:after", "seconds: number, action: fun(self: Script)", "", "Runs a function once, later.",
              "self:after (2, function (self) self:destroy () end)" },
            { Group::time, "self:every", "seconds: number, action: fun(self: Script)", "", "Runs a function again and again.",
              "self:every (0.5, function (self) log (\"tick\") end)" },
            { Group::time, "self:run", "action: fun(self: Script)", "", "A function that can stop with wait () and go on later.",
              "self:run (function (self)\n    wait (1)\n    log (\"one second\")\nend)" },
            { Group::time, "wait", "seconds?: number", "", "Stops a function of self:run; without seconds, until the next frame.",
              "self:run (function (self)\n    while true do\n        wait ()\n    end\nend)" },

            // ---- Physics

            { Group::physics, "physics.raycast", "from: vec3, direction: vec3, distance: number, options?: Query", "Hit?", "What a ray hits first: entity, point, normal and distance, or nil.",
              "local hit = physics.raycast (here, vec3 (0, -1, 0), 2, { ignore = self.entity })" },
            { Group::physics, "physics.overlap", "center: vec3, radius: number, options?: Query", "Object[]", "The objects that touch a sphere.",
              "local near = physics.overlap (self.transform.position, 3)" },
            { Group::physics, "physics.push", "object: Object, impulse: vec3, point?: vec3", "", "A blow to a body.",
              "physics.push (other, vec3 (0, 5, 0))" },
            { Group::physics, "physics.velocity", "object: Object", "vec3", "The speed of a body.",
              "local speed = physics.velocity (self.entity):length ()" },
            { Group::physics, "physics.set_velocity", "object: Object, velocity: vec3", "", "Changes the speed of a body.",
              "physics.set_velocity (self.entity, vec3 (0, 0, 0))" },
            { Group::physics, "physics.set_turn", "object: Object, turn: vec3", "", "Changes how a body spins.",
              "physics.set_turn (self.entity, vec3 (0, 3, 0))" },

            // ---- Sound

            { Group::sound, "sound.play", "file: string, volume?: number, pitch?: number", "", "A sound, the same in both ears.",
              "sound.play (\"sounds/win.wav\")" },
            { Group::sound, "sound.play_at", "file: string, position: vec3, volume?: number, pitch?: number", "", "A sound that comes from a place.",
              "sound.play_at (\"sounds/knock.wav\", self.transform.world_position)" },

            // ---- Fields of the inspector

            { Group::animation, "animation.set", "object: Object, parameter: string, value: number|boolean", "", "Changes a number or a toggle of the animation.",
              "animation.set (self.entity, \"speed\", 3)" },
            { Group::animation, "animation.get", "object: Object, parameter: string", "number|boolean", "The value of a parameter.",
              "if animation.get (self.entity, \"speed\") > 4 then log (\"running\") end" },
            { Group::animation, "animation.trigger", "object: Object, parameter: string", "", "Fires a trigger; it waits half a second for an arrow that uses it.",
              "animation.trigger (self.entity, \"look\")" },
            { Group::animation, "animation.play", "object: Object, state: string, fade?: number", "", "Goes to a state; without a graph, to a clip.",
              "animation.play (self.entity, \"Rest\", 0.3)" },
            { Group::animation, "animation.state", "object: Object, layer?: string", "string", "The name of the state of a layer; without it, of the first.",
              "if animation.state (self.entity) == \"Rest\" then log (\"resting\") end" },

            { Group::fields, "script", "", "Script", "The table of the file: what is left in it, apart from functions, is a field.",
              "local Door = script ()\nDoor.speed = 2" },
            { Group::fields, "whole", "value?: number", "integer", "A field for a whole number.",
              "Door.coins = whole (3)" },
            { Group::fields, "range", "value: number, smallest: number, largest: number", "number", "A number with a bar between two limits.",
              "Door.speed = range (2, 0, 10)" },
            { Group::fields, "color", "red?: number, green?: number, blue?: number", "vec3", "A colour field.",
              "Door.tint = color (1, 0.5, 0)" },
            { Group::fields, "choice", "first: string, ...: string", "string", "One of several texts; the first is the initial one.",
              "Door.way = choice (\"slide\", \"turn\")" },
            { Group::fields, "object", "", "Object?", "Another object of the scene, chosen in the inspector.",
              "Door.door = object ()" },
            { Group::fields, "asset", "kind: \"sound\"|\"prefab\"|\"texture\"|\"model\"|\"material\"|\"scene\"|\"animation\", path?: string", "string", "A file of the project.",
              "Door.noise = asset (\"sound\", \"sounds/knock.wav\")" },
            { Group::fields, "points", "list?: vec3[]", "vec3[]", "A list of points.",
              "Door.path = points { vec3 (-4, 0, 0), vec3 (4, 0, 0) }" },

            // ---- Files

            { Group::files, "require", "file: string", "any", "Runs a .lua file of the assets once, and gives what it returns.",
              "local tools = require \"scripts/common/tools\"" },

            // ---- Others

            { Group::other, "log", "...: any", "", "Writes in the console.",
              "log (\"points:\", self.points)" },
            { Group::other, "print", "...: any", "", "The same as log.",
              "print (self.entity.name)" },
            { Group::other, "warn", "...: any", "", "Writes a warning in the console.",
              "warn (\"there is no player\")" },
            { Group::other, "random", "from?: number, to?: number", "number", "Without limits, from 0 to 1; with two whole ones, a whole number.",
              "local die = random (1, 6)" },
            { Group::other, "math.clamp", "value: number, smallest: number, largest: number", "number", "Keeps a number between two.",
              "self.open = math.clamp (self.open, 0, 1)" },
            { Group::other, "math.lerp", "from: number, to: number, t: number", "number", "Part of the way from one number to another.",
              "local size = math.lerp (1, 2, 0.5)" },
        };

        const std::pair< const char *, const char * > classes[]
        {
            { "vec2",   "---@class vec2\n---@field x number\n---@field y number\n" },
            { "vec3",   "---@class vec3\n---@field x number\n---@field y number\n---@field z number\n" },
            { "quat",   "---@class quat\n---@field x number\n---@field y number\n---@field z number\n---@field w number\n"
                        "---@operator mul(vec3): vec3\n---@operator mul(quat): quat\n" },
            { "other",  "---@class Query\n---@field ignore? Object\n---@field only_static? boolean\n---@field layers? string[]\n\n"
                        "---@class Hit\n---@field entity Object\n---@field point vec3\n---@field normal vec3\n---@field distance number\n\n"
                        "---@class Component\n---@field [string] any\n" },
        };

        std::string replaced (std::string text, std::string_view what, std::string_view with)
        {
            for (std::size_t at = text.find (what); at != std::string::npos; at = text.find (what, at + with.size ()))
            {
                text.replace (at, what.size (), with);
            }

            return text;
        }

        /// "a: number, b?: fun(x: number)" into its parts. Commas inside a type do not cut.
        std::vector< std::pair< std::string, std::string > > parameters (std::string_view takes)
        {
            std::vector< std::pair< std::string, std::string > > result;

            int         depth = 0;
            std::size_t start = 0;

            for (std::size_t i = 0; i <= takes.size (); ++i)
            {
                if (i < takes.size ())
                {
                    if (takes[i] == '(' || takes[i] == '<') ++depth;
                    if (takes[i] == ')' || takes[i] == '>') --depth;
                    if (takes[i] != ',' || depth > 0) continue;
                }

                std::string_view part = takes.substr (start, i - start);
                start = i + 1;

                while (!part.empty () && part.front () == ' ') part.remove_prefix (1);

                if (const std::size_t colon = part.find (": "); colon != std::string_view::npos)
                {
                    result.emplace_back (part.substr (0, colon), part.substr (colon + 2));
                }
            }

            return result;
        }

        /// One function, as LuaLS wants it: its sentence, its types and an empty body.
        void annotate_function (std::string & text, const std::string & name, const Script_Help & each, const std::string & vector)
        {
            text += "---" + std::string(each.sentence) + '\n';

            std::string names;

            for (const auto & [parameter, type] : parameters (each.takes))
            {
                const bool        optional = parameter.ends_with ('?');
                const std::string bare     = optional ? parameter.substr (0, parameter.size () - 1) : parameter;

                text  += "---@param " + bare + (optional ? "? " : " ") + replaced (type, "V", vector) + '\n';
                names += (names.empty () ? "" : ", ") + bare;
            }

            if (*each.gives) text += "---@return " + replaced (each.gives, "V", vector) + '\n';

            text += "function " + name + " (" + names + ") end\n\n";
        }

        /// The names and types of the fields of a component.
        class Field_Lister final : public Archive
        {
        public:

            std::string                text;
            std::vector< std::string > names;

            void add (const char * name, const std::string & type)
            {
                if (std::ranges::find (names, name) != names.end ()) return;

                names.emplace_back (name);
                text += "---@field " + std::string(name) + ' ' + type + '\n';
            }

            void field (const char * name, bool        & ) override { add (name, "boolean"); }
            void field (const char * name, int         & ) override { add (name, "integer"); }
            void field (const char * name, float       & ) override { add (name, "number");  }
            void field (const char * name, std::string & ) override { add (name, "string");  }
            void field (const char * name, glm::vec2   & ) override { add (name, "vec2");    }
            void field (const char * name, glm::vec3   & ) override { add (name, "vec3");    }
            void field (const char * name, glm::quat   & ) override { add (name, "quat");    }

            void field (const char * name, std::vector< glm::vec3 > & ) override { add (name, "vec3[]"); }

            // Scripts cannot read these yet.
            void field (const char * , Curve    & ) override {}
            void field (const char * , Gradient & ) override {}

            // Assets are their paths or names.
            void field (const char * name, std::shared_ptr< Mesh     > & ) override { add (name, "string?"); }
            void field (const char * name, std::shared_ptr< Material > & ) override { add (name, "string?"); }
            void field (const char * name, std::shared_ptr< Model    > & ) override { add (name, "string?"); }
            void field (const char * name, std::shared_ptr< Sound    > & ) override { add (name, "string?"); }
            void field (const char * name, std::shared_ptr< Shader   > & ) override { add (name, "string?"); }
            void field (const char * name, std::shared_ptr< Font     > & ) override { add (name, "string?"); }
            void field (const char * name, std::shared_ptr< Animation_Graph > & ) override { add (name, "string?"); }

            void field (const char * name, std::shared_ptr< Texture > & , Texture_Use) override { add (name, "string?"); }

            void entity (const char * name, Entity & ) override { add (name, "Object?"); }

            void choice (const char * name, int & , const std::vector< const char * > & options) override
            {
                std::string type;

                for (const char * option : options) type += (type.empty () ? "\"" : "|\"") + std::string(option) + '"';

                add (name, type.empty () ? "string" : type);
            }
        };

        bool write_if_changed (const std::filesystem::path & path, const std::string & text)
        {
            {
                std::ifstream before (path, std::ios::binary);

                if (before && std::string(std::istreambuf_iterator< char >(before), {}) == text) return true;
            }

            std::ofstream file (path, std::ios::binary);
            file << text;
            file.close ();

            return bool(file);
        }

    }

    std::string Script_Help::signature () const
    {
        std::string text = name;

        if (!takes) return text;

        std::string names;

        for (const auto & [parameter, type] : parameters (takes)) names += (names.empty () ? "" : ", ") + parameter;

        return text + " (" + names + ')';
    }

    const std::vector< Script_Help > & get_script_help ()
    {
        static const std::vector< Script_Help > table (std::begin (help), std::end (help));
        return table;
    }

    const std::vector< Script_Help_Group > & get_script_groups ()
    {
        static const std::vector< Script_Help_Group > groups
        {
            { Group::callbacks,  "Callbacks",    "Functions of a script that the engine calls." },
            { Group::fields,     "Fields",       "What the file declares and the inspector shows." },
            { Group::object,     "Objects",      "This one and the others." },
            { Group::transform,  "Transform",    "Place, turn and size." },
            { Group::world,      "Scene",        "Find, make and remove objects." },
            { Group::components, "Components",   "What an object is made of." },
            { Group::input,      "Input",        "The actions of the project." },
            { Group::events,     "Events",       "Scripts and C++ telling each other things." },
            { Group::time,       "Time",         "Later, again and again, step by step." },
            { Group::physics,    "Physics",      "Rays, blows and speeds." },
            { Group::sound,      "Sound",        "Files of sound." },
            { Group::animation,  "Animation",    "The state machine of a character, from its object or one above it." },
            { Group::vectors,    "Vectors",      "vec2 and vec3." },
            { Group::rotations,  "Rotations",    "quat." },
            { Group::files,      "Other files",  "Code shared by scripts." },
            { Group::other,      "Others",       "Console, chance and numbers. math, string, table, utf8 and coroutine of Lua are there too." },
        };

        return groups;
    }

    std::string make_script_annotations (const Type_Registry & types)
    {
        std::string text = "---@meta\n-- Written by Genesis Engine for code completion. It is written again when the engine changes it.\n\n";

        for (const auto & [name, lines] : classes) text += std::string(lines) + '\n';

        // Components, from what each one says about itself.
        std::string overloads[2];                   // of get and add

        for (const Type_Registry::Component_Type & type : types.components ())
        {
            if (!type.is_offered) continue;

            if (type.name != "Transform")
            {
                Registry     registry;
                const Entity entity = registry.create ();
                Field_Lister fields;

                type.add   (registry, entity);
                type.visit (registry, entity, fields);
                if (type.state) type.state (registry, entity, fields);

                text += "---@class " + type.name + '\n' + fields.text + '\n';
            }

            overloads[0] += "---@overload fun(self: Object, name: \"" + type.name + "\"): " + type.name + "?\n";
            overloads[1] += "---@overload fun(self: Object, name: \"" + type.name + "\"): " + type.name + '\n';
        }

        // The classes, with the values that are not functions.
        std::string object = "---@class Object\n", transform = "---@class Transform\n", script = "---@class Script\n";

        for (const Script_Help & each : help)
        {
            const std::string name = each.name;
            const auto        add  = [&] (std::string & to, std::size_t from)
            {
                to += "---@field " + name.substr (from) + ' ' + each.gives + ' ' + each.sentence + '\n';
            };

            if      (each.group == Group::callbacks)
            {
                std::string takes = "self: Script";
                if (*each.takes) takes += ", " + std::string(each.takes);

                script += "---@field " + name + "? fun(" + takes + ") " + each.sentence + '\n';
            }
            else if (each.takes) continue;
            else if (name.starts_with ("object."   )) add (object,    7);
            else if (name.starts_with ("transform.")) add (transform, 10);
            else if (name.starts_with ("self."     )) add (script,    5);
        }

        text += object + "local Object = {}\n\n" + transform + "local Transform = {}\n\n" + script + "local Script = {}\n\n";

        // Tables of functions.
        std::vector< std::string > tables;

        for (const Script_Help & each : help)
        {
            if (!each.takes || each.group == Group::callbacks) continue;

            const std::string name = each.name;

            if (const std::size_t dot = name.find ('.'); dot != std::string::npos && name.find (':') == std::string::npos)
            {
                const std::string table = name.substr (0, dot);

                if (table != "math" && std::ranges::find (tables, table) == tables.end ()) tables.push_back (table);
            }
        }

        for (const std::string & table : tables) text += table + " = {}\n";
        text += '\n';

        for (const Script_Help & each : help)
        {
            if (!each.takes || each.group == Group::callbacks) continue;

            const std::string name = each.name;

            if (name.starts_with ("vec:"))
            {
                const std::string method = name.substr (4);

                // These two are only for three numbers.
                if (method != "with_z" && method != "cross") annotate_function (text, "vec2_methods:" + method, each, "vec2");
                annotate_function (text, "vec3_methods:" + method, each, "vec3");
            }
            else if (name.starts_with ("object:"))
            {
                const std::string method = name.substr (7);

                if (method == "get") text += overloads[0];
                if (method == "add") text += overloads[1];

                annotate_function (text, "Object:" + method, each, "");
            }
            else if (name.starts_with ("transform:")) annotate_function (text, "Transform:" + name.substr (10), each, "");
            else if (name.starts_with ("self:"     )) annotate_function (text, "Script:"    + name.substr (5),  each, "");
            else                                      annotate_function (text, name, each, "");
        }

        // The methods of the vectors have to hang from their classes, whose names are also functions.
        std::string methods = "---@class vec2\n---@operator add(vec2|number): vec2\n---@operator sub(vec2|number): vec2\n"
                              "---@operator mul(vec2|number): vec2\n---@operator div(vec2|number): vec2\n---@operator unm: vec2\nlocal vec2_methods = {}\n\n"
                              "---@class vec3\n---@operator add(vec3|number): vec3\n---@operator sub(vec3|number): vec3\n"
                              "---@operator mul(vec3|number): vec3\n---@operator div(vec3|number): vec3\n---@operator unm: vec3\nlocal vec3_methods = {}\n\n";

        const std::size_t first = text.find ("\nfunction ");
        text.insert (text.rfind ("\n\n", first) + 2, methods);

        return text;
    }

    bool write_script_support (const std::filesystem::path & project, const Type_Registry & types)
    {
        std::error_code error;

        std::filesystem::create_directories (project / ".genesis", error);

        bool good = write_if_changed (project / ".genesis" / "engine.lua", make_script_annotations (types));

        // The one of the user is never touched.
        const std::filesystem::path settings = project / ".luarc.json";

        if (!std::filesystem::exists (settings, error))
        {
            good = write_if_changed (settings,
                                     "{\r\n"
                                     "    \"runtime.version\": \"Lua 5.4\",\r\n"
                                     "    \"runtime.path\": [ \"assets/?.lua\", \"?.lua\" ],\r\n"
                                     "    \"workspace.library\": [ \".genesis\" ],\r\n"
                                     "    \"diagnostics.disable\": [ \"inject-field\" ]\r\n"
                                     "}\r\n") && good;
        }

        if (!good) log_warning ("Script: cannot write the files for code completion in %s", platform::to_utf8 (project).c_str ());

        return good;
    }

}
