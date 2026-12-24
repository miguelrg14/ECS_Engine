# Scripts in Lua

A script is a file of the project that says how an object of the scene behaves. This page describes what works now. The language is [Lua 5.4](https://www.lua.org/manual/5.4/).

## First script

1. In the file explorer, right click and choose **New > Script**, and write a name. The file is made in `scripts`.
2. Drag it to an object in the scene, in the hierarchy or to the inspector. It is also in **Add component** and in the palette.
3. Double click it to edit it. The program is chosen in Preferences > Code editor.
4. Press Play.

```lua
local Lift = script ()

Lift.height = range (2, 0, 10)      -- a field: it is in the inspector
Lift.speed  = 1

function Lift:on_create ()          -- once, when the game starts
    self.start = self.transform.position
end

function Lift:on_update (dt)        -- every frame; dt is the seconds since the last one
    local up = math.abs (math.sin (time () * self.speed)) * self.height
    self.transform.position = self.start + vec3 (0, up, 0)
end
```

The demo has three to read, in `Game/assets/scripts`: `door.lua` (a trigger that moves another object), `pickup.lua` (spawn, sound, an event) and `sentry.lua` (a patrol that looks for the player, and `on_reload`).

`on_destroy` runs when the game stops or the object goes away. Scripts of an object run in the order of the inspector, C++ ones included.

Each object has its own `self`. A variable is declared with `local`, and a value that lasts goes in `self`: reading or writing a name that does not exist is an error.

## Fields

What the file leaves in its table, apart from functions and names that start with `_`, is a field. It is shown in the order it is written, saved in scenes and prefabs, and can be changed in several objects at once.

| Written | In the inspector |
| --- | --- |
| `2` | number |
| `whole (3)` | whole number |
| `range (2, 0, 10)` | bar between two numbers |
| `"hello"` | text |
| `true` | toggle |
| `vec2 (1, 2)`, `vec3 (1, 2, 3)` | two or three numbers |
| `quat.angles (0, 90, 0)` | rotation |
| `color (1, 0.5, 0)` | colour |
| `choice ("walk", "run")` | list; the first one is the initial one |
| `object ()` | another object of the scene |
| `asset ("sound", "sounds/knock.wav")` | a file: `sound`, `prefab`, `texture`, `model`, `material` or `scene` |
| `points { vec3 (1, 0, 0) }` | a list of points |

`entity`, `transform`, `get`, `on`, `destroy`, `after`, `every` and `run` are names of the engine and cannot be used.

## What a script can use

**Help > Script help** in the editor lists all of it, by groups or searched, with an example of each one to copy. It is also in the command palette.

**The object**: `self.entity`. A field of `object ()`, `find` or a callback give objects of the same kind: see [Objects](#objects).

**Transform** (`self.transform`): `position`, `rotation`, `scale`, `angles` (degrees) can be read and written; `world_position`, `forward`, `right`, `up` can be read. `move (vector)`, `turn (axis, degrees)`, `look_at (point)`.

**Vectors** `vec2`, `vec3`: `+ - * /`, `-v`, `==`, `length`, `normalized`, `dot`, `distance`, `lerp`, `with_x`, `with_y`; `vec3` also has `with_z` and `cross`. They cannot be changed by parts: `self.transform.position = p:with_x (3)`.

**Rotations**: `quat.angles`, `quat.around (axis, degrees)`, `quat.look`, `quat.slerp`; `q * v` turns a vector and `q * q` adds two turns.

**Input**: `input.is_down ("jump")`, `was_pressed`, `was_released`, `direction ("move")`, `mouse_delta ()`, `is_menu_open ()`.

**Other**: `log`, `print`, `warn`, `time ()`, `random ()`, `math.clamp`, `math.lerp`, and of Lua `math`, `string`, `table`, `utf8` and `coroutine`.

## Objects

`name`, `is_alive`, `transform` and `parent` (or nil) of an object are read; `children ()` gives the list of the ones under it. After an object is destroyed only `is_alive` can be asked.

| Written | Does |
| --- | --- |
| `find ("Door")` | the first object with that name, or nil |
| `find_all ("Coin")` | all of them |
| `spawn ("coin.json", position, rotation)` | a copy of a prefab; the last two can be left out. It is not saved with the scene |
| `destroy (object)`, `self:destroy ()` | the object and what is under it go away when the scripts have run |
| `object:script ("door")` | the `self` of its script `door.lua`, or nil. Its `on_create` runs first |

`find` looks at every object: ask in `on_create` and keep it in `self`.

## Components

```lua
local light = self.entity:add ("Light")     -- or :get ("Light"), which is nil without one
light.intensity = 3
if self.entity:has ("Character") and self.entity:get ("Character").is_grounded then end
self.entity:remove ("Light")
```

The names of components and of their fields are the ones of the scene files; a wrong one answers with the ones there are. `self:get (name)` is `self.entity:get (name)`. Values are copies: write the field again to change it. Assets are their paths and choices their text. Curves and gradients cannot be read yet.

## Events

```lua
function Score:on_create ()
    self:on ("picked_up", function (event) self.points = self.points + event.points end)
end

publish ("picked_up", { points = 5, by = self.entity })
```

The events of the engine and of the game written in C++ are heard and published with the same two: `ui_clicked`, `ui_changed`, `trigger_enter`, `trigger_exit`, `collision_enter`, `joint_broken` and the ones the game registers. Any other name is an event of the scripts, which C++ gets as `Script_Event`. An event arrives after the scripts of the frame have run. Numbers, texts, toggles, vectors, rotations, objects and lists of `vec3` can travel in one, not other tables. A whole number arrives whole: `points = 1` is heard as `1`, not `1.0`. C++ receives it as `std::int64_t`, and the others as `double`.

## Collisions and clicks

A script has the ones it writes, and both objects are told:

| Function | When |
| --- | --- |
| `on_trigger_enter (other)`, `on_trigger_exit (other)` | a body goes into or out of a trigger |
| `on_collision (other, normal, speed)` | two solids begin to touch; the normal points from the other one to this one |
| `on_click ()` | its button is clicked |
| `on_changed (value)` | the player moves its bar |
| `on_animation_event (name)` | a mark of a clip goes by, on the object or one under it |

## Time

| Written | Does |
| --- | --- |
| `self:after (2, function (self) end)` | once, two seconds later |
| `self:every (0.5, function (self) end)` | again and again |
| `self:run (function (self) ... wait (1) ... end)` | a function that can stop with `wait (seconds)` and go on later; `wait ()` waits for the next frame |

They go on only while the object exists and the script has no error.

## Physics and sound

| Written | Does |
| --- | --- |
| `physics.raycast (from, direction, distance, options)` | nil, or `entity`, `point`, `normal` and `distance` of what is hit |
| `physics.overlap (center, radius, options)` | the objects that touch the sphere |
| `physics.push (object, impulse, point)` | a blow; without a point, in the middle |
| `physics.velocity (object)`, `physics.set_velocity (object, v)`, `physics.set_turn (object, v)` | of a body |
| `sound.play (file, volume, pitch)` | the same in both ears |
| `sound.play_at (file, position, volume, pitch)` | from a place |

The options are `{ ignore = object, only_static = true, layers = { "Default" } }`.

## Animation

An animation is a file of `animations/`: states that play clips, arrows with conditions on parameters, layers for parts of the body and events in the clips. The object can be the one with the `Animator` or any above it.

| Written | Does |
| --- | --- |
| `animation.set (object, "speed", 3)` | a number or a toggle |
| `animation.get (object, "speed")` | its value |
| `animation.trigger (object, "look")` | fires a trigger, which waits half a second for an arrow |
| `animation.play (object, "Rest", fade)` | goes to a state; without a graph, to a clip |
| `animation.state (object, "Head")` | the state of a layer; without it, of the first |

`on_animation_event (name)` and `self:on ("animation_event", ...)` (with `entity`, `name` and `state`) hear the events. From C++: `animator.player.set (*animator.graph, "speed", 3.f)`.

## More files and other scenes

`require "scripts/common/tools"` runs `scripts/common/tools.lua` once and gives what it returns, the same to everybody. It reads only `.lua` files inside the assets.

`load_scene "levels/two.json"` changes the scene before the scripts of the next frame. In the editor, Stop goes back to the scene that was being edited.

## Saving while it runs

A file that is saved is read again in less than a second, also during Play, and so are the files that require it. The values stay; a field that still had its old initial value takes the new one. What the objects of the file had asked for with `self:after`, `self:every`, `self:run` and `self:on` is forgotten, because those are the old functions, and `on_create` is not called again. A script that has `on_reload` is told, and asks for them again there:

```lua
function Sentry:listen ()
    self:on ("picked_up", function (event) self.speed = self.speed + event.points end)
end

function Sentry:on_create () self:listen () end
function Sentry:on_reload () self:listen () end
```

`on_reload` runs in the next frame of the game, only in objects that had started. A function of `self:run` starts from its beginning.

A file with a mistake leaves the last good version running. The console and the card of the script say what is wrong and where; a click opens that line. An error while running stops that script in that object until the file is saved, and is said once.

## Completion in VS Code

When a project is opened in the editor, the engine writes `.genesis/engine.lua`, with every name and component for the [Lua language server](https://github.com/LuaLS/lua-language-server), and a `.luarc.json` if the project has none. Install the extension *Lua* by sumneko and open the folder of the project. `engine.lua` is written again when it changes; `.luarc.json` is yours and is never overwritten. Neither goes into an exported game, and `.genesis` does not need to be kept in version control.

## Cost

The console command `scripts` shows, for each file, how many objects run it and the milliseconds of the last frame, and the memory of all of them together. In Release, 1,000 objects with a small script that moves them take about 0.7 ms (0.56 ms in an exported game, without the limit of time); the same in C++ takes 0.03 ms.

## Limits

A script cannot reach the disk or other programs: there is no `io`, `os`, `package`, `debug` or `load`, the libraries and globals cannot be changed, and `__gc` is refused. A coroutine that ended in an error is not closed, so its `__close` does not run.

The memory of all scripts is limited to 256 MB. In the editor and with `--play`, one call that takes more than a second is stopped. This limit is off in an exported game, where scripts are also not watched for changes.

The limit counts instructions of Lua, so it cannot cut one very slow operation inside the library, such as a text pattern that backtracks a lot.

Scripts are plain text in an exported game.
