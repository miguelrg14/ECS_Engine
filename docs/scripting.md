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

**The object**: `self.entity.name`, `self.entity.is_alive`, `self.entity.transform`. A field of `object ()` gives an object of the same kind.

**Transform** (`self.transform`): `position`, `rotation`, `scale`, `angles` (degrees) can be read and written; `world_position`, `forward`, `right`, `up` can be read. `move (vector)`, `turn (axis, degrees)`, `look_at (point)`.

**Vectors** `vec2`, `vec3`: `+ - * /`, `-v`, `==`, `length`, `normalized`, `dot`, `distance`, `lerp`, `with_x`, `with_y`; `vec3` also has `with_z` and `cross`. They cannot be changed by parts: `self.transform.position = p:with_x (3)`.

**Rotations**: `quat.angles`, `quat.around (axis, degrees)`, `quat.look`, `quat.slerp`; `q * v` turns a vector and `q * q` adds two turns.

**Input**: `input.is_down ("jump")`, `was_pressed`, `was_released`, `direction ("move")`, `mouse_delta ()`, `is_menu_open ()`.

**Other**: `log`, `print`, `warn`, `time ()`, `random ()`, `math.clamp`, `math.lerp`, and of Lua `math`, `string`, `table`, `utf8` and `coroutine`.

Not there yet: components, `find`, `spawn`, `destroy`, events, collisions and clicks, physics, sound, timers, `require` and `load_scene`. Using them says so.

## Saving while it runs

A file that is saved is read again in less than a second, also during Play. The values stay; a field that still had its old initial value takes the new one.

A file with a mistake leaves the last good version running. The console and the card of the script say what is wrong and where; a click opens that line. An error while running stops that script in that object until the file is saved, and is said once.

## Limits

A script cannot reach the disk or other programs: there is no `io`, `os`, `package`, `debug`, `load` or `require`, the libraries and globals cannot be changed, and `__gc` is refused. A coroutine that ended in an error is not closed, so its `__close` does not run.

The memory of all scripts is limited to 256 MB. In the editor and with `--play`, one call that takes more than a second is stopped. This limit is off in an exported game, where scripts are also not watched for changes.

The limit counts instructions of Lua, so it cannot cut one very slow operation inside the library, such as a text pattern that backtracks a lot.

Scripts are plain text in an exported game.
