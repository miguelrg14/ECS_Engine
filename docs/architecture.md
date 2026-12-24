# Architecture

How the engine is put together, phase by phase. The [README](../README.md) has the overview.

## Overview

```text
Game (executable)        main.cpp, scenes, scripts
   │  creates entities, components and scripts
   ▼
Engine (static library)
   ├── Kernel            runs the systems in priority order every frame        (phase 2)
   ├── Systems           Input → Script → Movement → Transform → Physics
   │                     → Collision → Event → Render → Debug UI             (phases 2–9)
   ├── Registry (ECS)    entity IDs + one sparse-set pool per component type  (phase 4)
   ├── Event_Bus         typed publish / subscribe, dispatched once per frame (phase 6)
   └── Renderer          OpenGL 3.3: shaders, meshes, textures, materials     (phases 1, 3)
                         It does not know about the ECS; Render_System translates.
   ▼
libraries/               SDL2 · GLAD · GLM · stb_image · tinyobjloader · Dear ImGui · Bullet · Lua
```

## Design rules

- **The game only talks to the engine through the registry and its own scripts.** Nothing in `Game/` calls OpenGL or SDL directly once the kernel exists.
- **The renderer is independent of the ECS.** Systems translate components into renderer calls, so the renderer can be reused or tested on its own.
- **Components are plain data.** No inheritance, no virtual functions, no back-pointer to an owner.
- **Typed, compile-time checked APIs.** Components and events are identified by their C++ type, never by string keys.

## Main loop (phase 2)

`Application` owns SDL, the `Window`, the `Input` state and the `Kernel`, and registers the engine's own tasks. The game adds its tasks to the kernel and calls `run()`:

```cpp
engine::Application application ({ .title = "Genesis Engine" });

Demo_Scene scene (application);             // a Task defined in Game/

application.get_kernel ().add (scene);
application.run ();                         // returns when the kernel stops
```

Each frame the `Kernel`:

1. Applies tasks added or removed during the previous frame (`initialize` / `finalize` run then), so the list never changes while it is iterated.
2. Measures the previous frame with a monotonic `Timer` and clamps it to 0.25 s, so a breakpoint or a window drag does not produce one huge step.
3. Calls `execute(delta_time)` on every task in priority order. Equal priorities keep the order in which they were added.

When `stop()` is called the loop ends and every task is finalized in reverse order.

| Priority | Task | Phase |
|---|---|---|
| 10 | `Input_System` — SDL events → `Input`, resize, window close | 2 |
| 15 | `Ui_System` — what the player does with the interface | 20 |
| 20 | `Script_System`, then the game's `Demo_Scene` task | 6 |
| 30 | `Movement_System` | 5 |
| 50 | `Transform_System` | 5 |
| 52 | `Physics_System` | 9 |
| 55 | `Collision_System` | 7 |
| 60 | `Event_System` | 6 |
| 90 | `Render_System` | 5 |
| 100 | `Debug_UI_System` | 8 |
| 1000 | `Present_System` — swaps the window buffers | 2 |

`Input` stores the current and previous state of every key (by scancode, so WASD keeps its place on any layout) and mouse button. That gives three queries per key: held (`is_key_down`), went down this frame (`was_key_pressed`) and went up this frame (`was_key_released`). Losing focus clears the state, because keys released outside the window never send a key-up event.

## Renderer (phase 3)

The renderer draws meshes with materials and knows nothing about entities. A frame is:

```cpp
renderer.begin_frame (camera, light, fog);              // view, projection, light and fog for this frame
renderer.submit (mesh, material, model_matrix);         // one call per object
```

| Class | Responsibility |
|---|---|
| `Shader` | Compiles and links a vertex + fragment program; throws with the driver's log on error. Caches uniform locations by name. |
| `Texture` | RGBA8 2D texture with mipmaps, loaded with stb_image (flipped so the first row is the bottom one, as OpenGL expects). |
| `Mesh` | One VAO with an interleaved vertex buffer (position, normal, uv at locations 0, 1, 2) and an index buffer. Computes its bounds. Factories for a cube and a plane. |
| `load_obj` | Reads an .obj with tinyobjloader, merges all its objects, shares identical vertices and generates smooth normals when the file has none. |
| `Material` | Shader, albedo texture, colour, UV tiling and Blinn-Phong parameters. Shared by any number of meshes. |
| `Camera` | Position, yaw and pitch, perspective parameters → view and projection matrices. No input: a controller moves it. |
| `Renderer` | Sends per-frame uniforms once per shader per frame and per-object uniforms (model-view and normal matrices, material) on each submit. Counts draw calls and triangles. |
| `Resource_Manager` | Loads shaders, textures and meshes on first request and returns the same `shared_ptr` afterwards. Owned by `Application`, declared after the window so GPU objects are deleted before the OpenGL context. |

Shaders live in `Game/assets/shaders/` as `.vert` / `.frag` files. Lighting is computed in eye space: the light position is transformed by the view matrix once per frame.

## ECS core (phase 4)

### Entity

`Entity` is a `std::uint32_t`: the low 24 bits are an index (a slot in the registry) and the high 8 bits a version. Destroying an entity frees its slot and increments the version stored there, so the next entity created in that slot has a different handle. `Registry::valid` compares the whole handle, which is how a stale handle is rejected instead of silently reaching the new entity. The version wraps after 256 reuses of one slot.

### Component_Pool<T>: a sparse set

```text
sparse  [entity index] -> position in dense/data  (or absent)
dense   [position]     -> entity
data    [position]     -> component T
```

- `add`: append to `dense` and `data`, write the position in `sparse`. O(1).
- `get` / `has`: one lookup in `sparse`; `has` also checks that `dense` holds the same handle, version included. O(1).
- `remove`: move the last component into the gap (swap and pop) and fix that entity's `sparse` entry. O(1); order is not kept.
- Components of one type are contiguous, so iterating them walks memory in order.

### Registry

Owns the entity slots, the free list and one pool per component type. A type gets a small consecutive id the first time it is used (`detail::component_id<T>()`), which indexes the array of pools, so looking up a pool is an array access. Pools are created on first `add`.

| Call | Effect |
|---|---|
| `create()` / `destroy(e)` / `valid(e)` | Entity lifetime. `destroy` removes every component of the entity. |
| `add<T>(e, args...)` | Builds T in place; plain structs are built with braces, so `add<Position>(e, 1.f, 2.f, 3.f)` works. |
| `get<T>(e)`, `try_get<T>(e)`, `has<T>(e)`, `all_of<Ts...>(e)`, `remove<T>(e)` | Component access. |
| `view<Ts...>()` | Every entity with all of `Ts`. |

### View

`view<A, B, C>().each(callback)` takes the pool with the fewest components among A, B and C, walks its entities and checks the others, so the cost depends on the rarest component. The callback receives `(Entity, A&, B&, C&)` or just `(A&, B&, C&)`. It iterates from the last element to the first, so the callback can remove components from, or destroy, the entity it is visiting.

### Tests

`Tests/` holds a minimal test runner (`TEST` / `CHECK`). `Test_Registry.cpp` has 18 tests: unique and valid handles, version reuse, `clear`, add/get/remove, swap-and-pop integrity, destroy removing every component, view membership, smallest-pool selection, destroying during iteration, 10,000 entities with half destroyed, and (phase 8) `Registry::each`. `Test_Systems.cpp` (phase 5) has 10 more for the transform hierarchy (parent rotation and scale, creation order, destroyed parents, cycles) and for `Movement_System`. `Test_Events_Scripts.cpp` (phase 6) has 14 more: event queueing and delivery, unsubscribing from inside a handler, events published during dispatch, the script lifecycle, deferred destruction, automatic unsubscription and scripts created during an update. `Test_Collisions.cpp` (phase 7) has 9 more: sweep and prune against brute force on 400 random boxes, separation along the least-penetration axis, standing on a platform, two dynamic boxes, static pairs, trigger enter/exit, exit on destruction and rotated boxes. `Test_Physics.cpp` (phase 9) has 15 more: separation of rotated boxes in 200 orientations, falling and resting, the same fall at 30, 60 and 240 FPS, a stack that stays up and falls asleep, waking when the support is removed, teleports, kinematic bodies, characters pushing and standing on bodies, and contact and trigger events.

### Differences from the original assignment

The course's entity was an object holding `std::map<std::string, std::shared_ptr<Component>>`. Here an entity holds nothing: components of one type are packed together, they are found by type at compile time instead of by string, and systems iterate over the components they need instead of over every entity.

## Components and systems (phase 5)

Components are plain data in `Engine/code/headers/components/`:

| Component | Data | Used by |
|---|---|---|
| `Name` | Label | Logs, debug inspector (phase 8) |
| `Transform` | Position, rotation (quaternion), scale, `parent`; `world` matrix written by `Transform_System` | Every system that places things |
| `Velocity` | Linear (units/s) and angular (rad/s around local axes) | `Movement_System` |
| `Mesh_Renderer` | Shared `Mesh` and `Material`, `visible` | `Render_System` |
| `Camera_Component` | Field of view, near/far planes, `active` | `Render_System` |
| `Light_Component` | Colour and intensity of a point light | `Render_System` |

Each frame, after the game's tasks:

1. **`Movement_System`** (30) — `view<Transform, Velocity>`: moves and rotates.
2. **`Transform_System`** (50) — computes `world = parent's world × local` for every `Transform`. A parent is computed on demand the first time one of its children needs it, and each entity is computed once per frame (a stamp per entity index), so it does not matter in which order the pool holds them. An invalid parent (destroyed, or without a `Transform`) makes the child a root; cycles and chains deeper than 64 stop instead of hanging.
3. **`Render_System`** (90) — the only place where the ECS meets the renderer. It takes the first active `Transform + Camera_Component` (view matrix = inverse of its world matrix, without scale) and the first `Transform + Light_Component`, then submits every visible `Transform + Mesh_Renderer`.

All of them derive from `System`, a `Task` that holds the `Registry`. `Application` owns the registry and registers these systems, so a game only creates entities.

Destroying a parent does not destroy its children: they become roots. Destroying a whole branch is left to the game for now.

## Scripts and events (phase 6)

### Scripts

A script is a C++ class derived from `engine::Script`, attached to an entity through a `Script_Component`. An entity can have several scripts; they run in the order they were bound.

| Callback | When |
|---|---|
| `on_create()` | Once, the first frame the script runs |
| `on_update(dt)` | Every frame (`Script_System`, priority 20) |
| `on_destroy()` | When the entity is destroyed with `destroy()`, or when the game ends |

From inside a script: `entity()`, `registry()`, `get<T>()` / `try_get<T>()` / `has<T>()` for its own components, `input()`, `window()`, `resources()`, `publish(event)`, `subscribe<T>(handler)` and `destroy(entity)`.

`Script_System` lists the entities with scripts before running any of them, and looks each `Script_Component` up again before every script, so a script can create entities and bind scripts (they start the next frame) without invalidating the loop. `destroy()` is deferred to the end of the pass: calling `registry().destroy(entity())` from a script would delete the script while it is running.

### Event bus

`Event_Bus` is typed: an event is any struct, and handlers receive it as `const T &`. There is no base class and no string id, so a typo is a compile error.

- `publish(event)` queues it; `Event_System` (priority 60) delivers every queued event once per frame, after scripts, movement and transforms and before rendering. The sender never runs other code in the middle of its own update.
- Events published while dispatching wait for the next dispatch, so a handler that publishes cannot create an endless loop within one frame.
- `emit(event)` calls the handlers immediately, for the rare case that needs it.
- Handlers may subscribe and unsubscribe while being called: removals are marked and applied once no handler of that type is running, and new handlers are added after the current dispatch.
- A script's subscriptions are cancelled automatically when the script is deleted. `Application` declares the bus before the registry, so it outlives every script.

### The demo

| Script | On | Does |
|---|---|---|
| `Player_Controller` | Player root | Moves relative to the camera, turns towards the movement, jumps with gravity. Publishes `Jumped` and `Landed`. |
| `Squash_And_Stretch` | Player root | Listens to `Jumped` / `Landed` and deforms the root's scale; it does not know how the player moves. |
| `Follow_Camera` | Follow camera | Orbits the player with the mouse, zooms with the wheel, eases towards its ideal position. |
| `Fly_Camera` | Fly camera | Free debug camera, active after `Tab`. |
| `Bob` | Checker cube | Moves it up and down. |

`Demo_Scene` also subscribes to `Landed` and counts landings: a second listener of the same event, added without touching the player.

## Collisions and the demo game (phase 7)

### Box_Collider

An axis-aligned box in the entity's local space: `half_extents`, `offset`, `is_trigger`, `is_static`. It follows the entity's world matrix; a rotated entity gets the smallest axis-aligned box that contains its rotated box.

| Kind | Behaviour |
|---|---|
| Static (`is_static`) | Never pushed. Walls, crates, platforms. A script may still move it (the floating cube). |
| Dynamic (neither flag) | Pushed out of what it overlaps. Should be a root entity. |
| Trigger (`is_trigger`) | Never blocks; reports `Trigger_Enter` / `Trigger_Exit`. Triggers ignore each other. |

### Collision_System (priority 55)

It runs after `Transform_System` because it needs this frame's world matrices.

1. **Gather**: one world-space box per `Transform + Box_Collider`.
2. **Broad phase, sweep and prune**: boxes sorted by their minimum x; each box is tested only against the boxes after it whose x range starts before its own ends. In the 400 random boxes of the unit test that is under a quarter of the 79,800 possible pairs, with exactly the same result as testing them all.
3. **Narrow phase and response**: for each overlapping solid pair, the penetration on each axis is measured and the boxes are separated along the smallest one: all of it for a dynamic box against a static one, half each for two dynamic boxes. The push is accumulated in `Box_Collider::last_push`.
4. If anything moved, world matrices are recomputed so children (the player's body and head) follow in the same frame.
5. **Events**: pairs are compared with the previous frame's to publish `Trigger_Enter`, `Trigger_Exit` and `Collision_Enter` only when something changes. A destroyed entity produces an exit event with its old handle.

Limitations, by design for this scope: axis-aligned boxes only, no continuous detection (a very fast object can cross a thin wall in one frame). Rigid bodies are in phase 9.

### How the player used it

Until phase 22, which gave it a `Character`, `Player_Controller` moved the player without knowing about walls and `Collision_System` pushed it back out. Gravity always pulled, so on a crate the system pushed the player up every frame, and `last_push.y > 0` was how the controller knew it was standing. A dynamic `Box_Collider` still works like that.

### The game

| Piece | Kind | Role |
|---|---|---|
| `Game_State` | Component on the "Game" entity | Orbs collected, time, round state. The window title reads it. |
| `Game_Rules` | Script on the "Game" entity | Spawns orbs, runs the timer, listens to `Trigger_Enter`: an orb is destroyed and counted (`Orb_Collected`), a drone sends the player back to the start (`Player_Caught`). Ends the round with `Round_Over`. R restarts. |
| `Orb`, `Drone` | Empty tag components | Tell `Game_Rules` what the player touched. |
| `Patrol` | Script on drones | Follows a loop of waypoints and faces its direction; combined with `Bob` for hovering. |
| `Follow_Camera` | Script | Keeps the camera inside the arena by moving closer along its line of sight instead of going behind a wall. |

## Debug tools and release (phase 8)

### Debug_UI_System (priority 100, F1)

Dear ImGui is compiled into `Engine` with its SDL2 and OpenGL 3 backends. `Debug_UI_System` runs after `Render_System`, so the tools are drawn over the finished frame. These were the first windows; phase 18 arranged them again and gave most of them more to do.

| Window | Contents |
|---|---|
| Stats | Frame-time graph, FPS, entities, draw calls and triangles, rigid bodies and how many are awake, colliders and the boxes tested by the broad phase against all possible pairs, and the time spent in each task (the `Kernel` measures every `execute` and keeps a moving average). |
| Scene | Every live entity (`Registry::each`) as a tree built from `Transform::parent`, with a name filter and a button to create entities. |
| Inspector | The selected entity's components, editable while the game runs: name, transform (rotation as Euler angles, written back only when edited), velocity, mesh renderer and its shared material, camera, light, box collider, rigid body, the names of its scripts. Entities can be destroyed from here. |
| Render | Fog, clear colour, wireframe, vsync, and collider boxes drawn in wireframe (red static, green dynamic, yellow trigger, blue rigid body) with a flat-colour shader embedded in the engine. |

Two extension points let the game use the same tools without the engine knowing about it:

```cpp
debug_ui.add_overlay ([this] { draw_measurements (); });                 // always drawn, over the scene

debug_ui.add_inspector< Game_State >("Game State", [] (Game_State & state)
{
    ImGui::SliderFloat ("Time limit", &state.time_limit, 10.f, 300.f);  // game components in the inspector
});
```

ImGui needs the window's events. `Input_System` accepts an event filter that sees every event first and says whether the UI took the keyboard or the mouse; if it did, that input does not reach the game (key and button releases always do, so nothing stays held).

### Continuous integration and releases

`.github/workflows/build.yml` runs on GitHub's Windows runners with Visual Studio 2026 on every push and pull request: it builds Debug and Release, and the `Tests` project runs the unit tests as part of the build, so a failing test fails the workflow. Pushing a tag such as `v1.0.0` also packages `Genesis_Engine.exe`, `SDL2.dll`, the assets and the third-party licenses into a zip and publishes it as a GitHub release.

## Physics (phase 9)

### Rigid_Body

A component with `mass`, `friction`, `restitution` and `is_kinematic`. The shape is the entity's `Box_Collider`, so making a crate fall is one line: `registry.add< Rigid_Body >(crate)`. Who moves an entity depends on what it has:

| Entity | Moved by | In the Bullet world |
|---|---|---|
| `Box_Collider` + `Rigid_Body` | Bullet | Dynamic body |
| `Box_Collider` + kinematic `Rigid_Body` | Its `Transform` | Kinematic: pushes, is never pushed |
| Static `Box_Collider` | Nothing, or a script | Static; becomes kinematic the first time it moves |
| Dynamic `Box_Collider` (the player) | Its script and `Collision_System` | Kinematic, without friction |
| Trigger | — | Absent: `Collision_System` handles every trigger |

### Physics_System (priority 52)

1. **Mirror**: bodies are created, resized, moved or removed to match the solid colliders. A `Transform` that does not hold what physics last wrote was changed by someone else: the body is teleported there and stopped. Bullet does not wake a body whose support disappears, so any such change wakes them all.
2. **Step**: `stepSimulation` in fixed steps of 1/60 s, up to 8 per frame. Bullet interpolates between steps, so motion is smooth at any frame rate.
3. **Copy**: poses go back to the `Transform`s and the world matrices are recomputed.
4. **Events**: `Collision_Enter` for new contacts between bodies or with static colliders. A contact lasts while Bullet keeps the pair together, so a resting crate does not report one every frame.

The Bullet world is created with the first `Rigid_Body` and destroyed with the last. Bullet types only appear in `Physics_System.cpp`.

### Sharing the work with Collision_System

Pairs of rigid bodies, and bodies against static colliders, belong to Bullet; `Collision_System` skips them. A character against a body needs both: Bullet sees the character's box moving into the crate and pushes the crate, then `Collision_System` takes the character out of what still overlaps.

That last step cannot use the axis-aligned boxes of phase 7: a crate turned 45 degrees would stop the player before Bullet saw any contact, and could never be pushed. `find_separation` tests the rotated boxes with the separating axis theorem (3 + 3 face axes and 9 edge pairs). The push is then made vertical or horizontal, so the player stands on a tilted crate instead of sliding off.

### The tower

`Crate_Tower` is a script that stacks seven floors of two long crates, each floor turned 90 degrees from the one below. Like `Game_Rules`, it listens to R and builds the tower again.

Limitations: boxes only, no joints, no continuous detection, and the player pushes with unlimited strength whatever the mass.

## Scalable renderer (phase 10)

Measured first: with 10,000 cubes, `Render_System` took 93 % of the frame, one draw call and nine uniforms per object, visible or not.

`Renderer::submit` now only records the object; `flush` does the work:

1. **Frustum culling**: `Frustum` takes the six planes from `projection * view` and rejects the objects whose box is entirely outside one of them.
2. **Batching**: what is left is grouped by material and mesh, and the groups are sorted by shader and material, so state changes once per group.
3. **Instancing**: the model matrices of every group go to one buffer, read as a per-instance attribute (locations 3 to 6). Each group is one `glDrawElementsInstanced`.

The normal matrix is computed in the vertex shader from the cofactors of the model-view matrix, so an instance only carries its model matrix.

`Genesis_Engine.exe --benchmark` fills the view with spinning cubes and writes the time of every system to `benchmark.csv`. Release, vsync off, GTX 1660 Ti, 1280 x 720:

| Cubes | Before | After | Draw calls after |
|---|---|---|---|
| 10,000 | 41.17 ms | 3.26 ms | 20 |
| 50,000 | not measured | 8.42 ms | 22 |

## Scenes and prefabs (phase 11)

The level was C++ code. Now it is `assets/scenes/arena.json`, and the engine can save, load and copy entities.

- **One description per type.** `reflect (Archive &, T &)` visits the fields of a component or a script. The same function saves it, loads it and (phase 13) draws its editor, depending on the archive: `Json_Writer`, `Json_Reader`, or the inspector.
- **`Type_Registry`** finds types by the name used in the file. The engine registers its components and the game adds its own in `register_game_types`.
- **References between entities** are saved as identifiers inside the file. Loading creates every entity first and fills them later, so the order does not matter.
- **Assets** are saved by the name the `Resource_Manager` knows them by. Materials live in a library, `assets/materials.json`.
- **Prefabs** use the same format. An instance stores the path and only the fields that differ, so a change in the prefab reaches every copy.
- **`Transient`** marks what is created while playing (orbs, crates of the tower): it is not saved.

After loading, every old handle is invalid. `Scene_Loaded` tells whoever kept one to look it up again. A file with broken JSON throws before the current entities are touched.

The JSON library (nlohmann/json) is only included by the engine's `.cpp` files.

## Physically based lighting (phase 12)

One Blinn-Phong point light became a complete lighting model:

- **Materials** have `metallic`, `roughness` and `emission`. The shader is Cook-Torrance: GGX for the microfacets, Smith for the ones that hide each other, Schlick for the reflectance at grazing angles.
- **Up to 16 point lights**, the nearest to the camera. They fall with the square of the distance, brought to exactly zero at `radius`. Drones and orbs carry one each.
- **A sun with shadows** (`Directional_Light`): a 2048 x 2048 depth map of the area in front of the camera, compared with a 3 x 3 filter. Its projection moves in whole texels, so edges do not shimmer when the camera moves.
- **Ambient light** from a sky colour and a ground colour, for the diffuse part and for the reflection.
- **HDR**: the scene is drawn to a 16-bit float target with 4 samples per pixel, resolved, and taken to the screen with the ACES curve. Textures are read as sRGB, so all the maths is linear.

A frame of the `Renderer` is now `begin_frame`, `submit`, `flush` (shadow map, then objects) and `end_frame` (tone mapping). `Render_System::add_pass` lets others draw into the HDR scene: the collider boxes use it.

It is not free. With the same benchmark as phase 10, 10,000 cubes went from 3.3 ms to 9.8 ms per frame, because every object is culled and drawn twice and there are 4 samples per pixel.

## Editor (phase 13)

F2 stops the game and turns the debug tools into a level editor. F2 again plays the level as it is; stopping brings back what was there before playing.

- **Simulation on and off.** Tasks marked with `set_simulation` (scripts, movement, physics, collisions) are skipped by the `Kernel` while the game is stopped or paused. The rest keep running, so the image and the tools stay alive. *Step* runs them for one frame.
- **Selection** is a ray against the boxes of what is drawn. The first click takes the whole object; the next one, the part under the mouse.
- **Gizmos** to move, rotate and scale. Every frame of a drag is computed from the state at its start, so errors do not add up, and Ctrl snaps.
- **Undo** keeps copies of the whole scene as text. A step is recorded when a widget or a gizmo is released and the text is different. It takes more memory than recording commands, but no change can be forgotten and it needs no code per operation.
- **Inspector for any type.** `Ui_Archive` draws a widget for every field that `reflect` visits, so scripts and game components are editable without writing an editor for them. Components and scripts can be added and removed.
- **Hot reload.** Shaders and textures are loaded again when their file changes. A shader that does not compile logs the error and the old one stays.

`raycast` is also available to the game: it only knows boxes. Since phase 22 the follow camera sweeps a ball with `Physics_System`, which knows every shape.

Loading a scene destroys every entity, so undo, redo and stop wait for the start of the next frame of the editor instead of acting in the middle of a window.

## Content (phase 14)

**Models with a skeleton.** `load_gltf` turns a glTF file into a `Model`: mesh, texture, skeleton and animations. `Animation_System` samples the clip of every `Animator` on the CPU and leaves one matrix per bone; the vertices are moved in the vertex shader.

- The bones of every object of the frame go in one buffer that the shaders read as a texture, so two foxes with different poses still share a draw call.
- Where the bones of an object start is written in the last row of its model matrix, which is always 0 0 0 1. It saves an instance attribute, at the price of one line in every shader that places vertices.
- Changing `Animator::clip` fades from the old clip.
- Limits: one mesh and one texture per file, 256 bones, no morph targets, and cubic splines are read as linear.

**Sound.** `Mixer` adds up the voices that are playing (volume, pitch, loop, position) and knows nothing about the sound card, so its tests run without one. `Audio` connects it to SDL, which asks for samples from its own thread. `Audio_Source` is for what repeats and `Script::play_sound` for what happens once. Volumes are interpolated along each block because a jump is heard as a click. `tools/make_sounds.js` generates all the sounds of the demo.

**Particles.** A `Particle_Emitter` keeps its own particles in world space. They are drawn in one instanced call, inside the HDR image and before the tone mapping. The same blending adds light (sparks) or covers (dust) depending on the alpha of each one, so they need no sorting by type. Dust is not sorted by depth. The size and the colour of a particle along its life are a `Curve` and a `Gradient` (see below); emitters with more than 64 particles read them from a table of 65 values made once in each frame. Scenes and prefabs with the older fields (`size_start`, `size_end`, `color_start`, `color_end`) are still read.

**Gamepad.** `Input` has the sticks, triggers and buttons of the first pad, which can be connected at any moment.

The scripts `Companion` (the fox) and `Effects` (sounds and bursts) use all of this without changes in the rest of the game: `Effects` only listens to events.

## Threads (phase 15)

`Job_System` has one worker per hardware thread, minus one. It is used at three levels.

**Loops.** `parallel_for` splits a loop in pieces that the workers and the caller take from an atomic counter. The caller always works on its own loop, so nested loops end even when every worker is busy. A loop that fits in one piece does not touch the threads at all. Movement, animation, transforms, particles, culling and the copy of the matrices to the GPU use it.

**Systems.** A system can declare the components it `reads` and `writes`. The `Kernel` runs together the tasks that follow one another and do not conflict: today movement with animation, and particles with sound. By default a task is exclusive and runs alone in the main thread, so forgetting to declare is slow, never wrong. What cannot be done at the same time as others, such as destroying entities, waits for `Task::complete`, in the main thread.

**Loading.** Textures are read and decoded by the workers. The game gets a white one at once, and `Loading_System` gives the GPU one real image per frame. Meshes, models and sounds are still loaded on the spot.

OpenGL is only called from the main thread. The workers write the matrices in memory that it has mapped before.

Transforms with a parent are still computed in one thread after the roots, because their order depends on the hierarchy. Physics and collisions run in one thread too.

Time per frame of `--benchmark`, without vsync, median of three runs of each version, alternating them (6 cores and 12 threads, GTX 1660 Ti):

| Moving cubes | Phase 14 | Phase 15 |
|---:|---:|---:|
| 0 | 1.05 ms | 0.95 ms |
| 1,000 | 1.15 ms | 1.16 ms |
| 10,000 | 2.95 ms | 1.80 ms |
| 50,000 | 8.63 ms | 4.17 ms |

With few entities there is nothing to gain: the loops fit in one piece. The first row is within the noise of the measurement.

## Image (phase 16)

A frame of the `Renderer` has more steps now:

```text
begin_frame   sky and its light, only if the sun or the settings changed
flush         4 shadow maps → depth at half resolution → ambient occlusion → objects → sky behind them
end_frame     resolve the samples → bloom → tone mapping
```

**Materials** can have a normal map, a surface map (red: light that reaches it, green: roughness, blue: metallic, as in glTF) and an emission map. The shader finds the axes of the texture from how it changes on the screen, so meshes do not store tangents. The glTF loader reads the three maps. `tools/make_surface_maps.js` computes them from a colour texture: that is where the relief of the wood comes from.

**Sky.** `Sky` integrates the light that the air scatters along each direction (Rayleigh, Mie, ozone, and an approximation of the light that turns more than once) into a cube map. The sunlight that reaches the ground comes from the same numbers, so a low sun is orange by itself. Two more cube maps come from that one: the light on a matte surface, and the reflections, more blurred the rougher the surface. The fog takes the colour of the sky at the horizon.

**Shadows.** Four maps of 2048 x 2048, each one around a slice of the view. A slice is wrapped in a sphere, whose size does not change when the camera turns, and moves in whole texels: the edges do not shimmer. The shader takes the first map that contains the point. An object that is entirely inside one map is not drawn in the next ones.

**Ambient occlusion** only darkens the light of the sky, not the sun or the lamps. It is computed at half resolution, and each pixel takes the values of its own distance, so it does not leak from one object to another.

**Bloom** has no threshold: the image is made smaller six times and added again.

**In the scene file.** `Environment_Component` holds sky, fog, shadows and exposure, so each level keeps its own and the editor can undo its changes.

A value that is not a number in one pixel becomes a black square after the bloom. Two operations could give it by rounding, a power of a number slightly under zero; both are fixed at the source, and the bloom also ignores such pixels, because a shader being edited can produce them.

Time per frame of `--benchmark`, without vsync, median of 12 alternating runs of each version (GTX 1660 Ti, 1280 x 720), all in the same session:

| Moving cubes | Phase 15 | Phase 16 | Phase 17 |
|---:|---:|---:|---:|
| 0 | 1.18 ms | 1.45 ms | 1.44 ms |
| 1,000 | 1.22 ms | 1.74 ms | 1.68 ms |
| 10,000 | 1.92 ms | 3.05 ms | 3.04 ms |
| 50,000 | 5.11 ms | 6.68 ms | 6.73 ms |

Limits: no transparency, no reflections of the scene itself (only of the sky), and no light from the moon.

## Tools (phase 17)

The key to the left of the `1` opens the console. It works by position, not by letter, so it is the same key on every keyboard layout.

**Profiler.** A `Profile_Scope` measures a block. Each thread writes its spans in a list of its own, and the `Kernel` collects them at the start of the next frame, so threads do not wait for each other. The kernel already measures every task, and a worker that helps with a loop uses the name of whoever asked for it. The last 300 frames are kept.

While stopped, a scope costs about 7 ns. While recording, about 170 ns, with some 30 scopes per frame in the demo. With the panel closed, the frame takes the same as in phase 16: the differences in the table of that phase are smaller than those between two runs.

`Gpu_Timer` does the same for the graphics card, with timestamp queries that are read when they are ready, some frames later. Its lane shares the time axis with the threads. The clocks are matched once, when recording starts, because asking the card for its time makes the program wait. After that, one rule corrects them: nothing starts in the card before the program asks for it.

*Pause at frames over* stops at the first frame that takes longer than a limit, to look at it calmly. *Save trace* writes `profile.json` for [Perfetto](https://ui.perfetto.dev).

**Console.** `Log_History` keeps the last thousand messages of `log_info` and the rest. `Console` runs commands:

```cpp
application.get_console ().add ({ "gravity", "<value>", "Changes the gravity", [&] (const Console::Arguments & arguments)
{
    world.set_gravity (Console::to_float (arguments.at (0)));
}, {} });
```

A command that throws only leaves an error in the log. Commands wait until no system is running over the entities, because one of them can load another scene. `get` and `set` reach any field of any component or script through the same `reflect` functions as the scene files.

**Asset browser.** It lists the folder once per second. Models and materials are drawn to small textures with a simple light of their own, one new file per frame. Dropping a model in the scene creates an entity with the material of the same name, or a new one with the textures of the file, and scales it by tens if it is larger than 10 units. The browser asks before opening a scene over unsaved changes.

Limits: assets are not renamed or deleted from here, and the thread that mixes the sound is not measured.

## Editor interface (phase 18)

Until here the tools were windows floating over the game. Now the game is one more window of the editor, and `Workspace` is the frame around it: menus, toolbar, status bar, and eight windows (scene, hierarchy, inspector, world, assets, console, profiler, stats) that Dear ImGui docks between them.

**The scene in a window.** `Render_System::set_output` takes a framebuffer and a size, and `Scene_View` gives it a texture as large as its window. The aspect ratio, the rays through the mouse, the handles and the names of the objects use that rectangle (`View_Area`) instead of the window of the program. With the tools hidden there is no texture: the game is drawn straight to the window, so a finished game pays nothing for the editor. The change of mode waits one frame when the editor appears, because the frame that has just been drawn is in the other place; without that, one frame would be empty.

**Who has the keys.** The events reach Dear ImGui first. With the editor visible, the game gets the keyboard only while the scene window has the focus and nobody is writing, and the mouse only while it is over the scene. Pressing Play gives the focus to the scene.

**A language for the eyes.** There are eight tints, and each kind of thing always has the same one: lights are yellow, cameras violet, meshes blue, in the hierarchy, in the inspector, in the assets and over the scene (`Look`). A theme is a small table: backgrounds, text, a gradient of two to eight colours and the eight tints, tuned to each theme with the same meaning in all of them. The tests compute the contrast of each combination as the WCAG guidelines define it, so a built-in theme that cannot be read does not build.

**Icons without images.** An icon is a line of text such as `"f 4 2.5 13.5 8 4 13.5"`: a letter for the shape and its coordinates in a square of 16. They need no texture or font, and are sharp at any size.

**Widgets.** `Widgets` has the few pieces that every window shares: a value with its label at the left, a switch, a vector with a colour per axis, a card that folds, a button with an icon. `Ui_Archive` uses them, so any component of the game gets them through its `reflect` function.

**Large scenes.** The hierarchy makes a flat list of the visible rows and draws only the ones that fit in the window.

**What is remembered.** `editor.ini`, next to the assets folder, keeps the place of each window and which ones are open. Without the file, the first layout is *Classic*. The theme and the size belong to the person (see phase 23).

**Losing work.** Opening a scene, starting a new one and closing the window go through `Workspace::protect_changes`: if something is not saved, it asks. A new scene has no file until it gets a name.

Limits: one object can be selected at a time, and there is one view of the scene.

## Projects and finished games (phase 19)

Until here the engine opened one game, its demo. Now a game is a folder with `assets/` and `project.json`: name, first scene, window, and input actions. The program takes the folder from `--project`, or the working folder if it has a project, or its own folder. Everything else already used paths relative to the working folder, so that is all that changes.

**Actions.** A script asks for `input ().was_pressed ("jump")` or `input ().get_direction ("move")`. `Input_Map` says which keys, buttons and sticks are behind each name. Pressing a second key of an action that is already active does not press it again, and two directions at once are not faster than one. An action that does not exist is reported once in the log.

**Another project is another process.** Opening one starts the program again with that folder and closes this one, after asking about the changes. Emptying every cache, panel and system of the running one would be more code, and each thing forgotten would be an error that is hard to find.

**Build game.** `export_project` copies the program with the name of the game, its libraries and their licenses, and the assets, and marks the copy as `exported`. The program then starts with the first scene and `Debug_UI_System` locked: no editor, no console, no `editor.ini`. It only writes in an empty folder or over a game that it exported before, never over anything else.

Limits: the code of the editor is still inside the program, although it cannot be opened. All the assets are copied, also the ones that no scene uses. A new project has the C++ scripts that were compiled into the program, which are those of the demo; its own logic is written in Lua (phase 24). The folder dialogs are the ones of Windows.

## Game interface (phase 20)

Dear ImGui is made for tools: it has the look of a tool, and what it draws is in the code. The interface of a game is now made of entities, like the rest of the scene, so saving, prefabs, undo, the hierarchy and scripts already work with it.

| Component | What it is |
|---|---|
| `Ui_Canvas` | Root of a group. Its lengths are the ones of a screen of 1920 x 1080 units, or any other, and everything is scaled by one factor to fit the real one. With `menu`, it has the keyboard and the gamepad. |
| `Ui_Element` | A rectangle inside the one of its parent: anchors, pivot, position, size, opacity and order. |
| `Ui_Image`, `Ui_Text`, `Ui_Bar` | What is seen. |
| `Ui_Button` | Makes it react. In a `Ui_Bar`, the player can move it. |
| `Ui_List` | Places its children one after another, and can be as long as them. |
| `Ui_Follow` | Keeps an element over something of the world. |

**Where things are.** `lay_out_ui` goes through the tree from the parents to the children and returns a flat list of rectangles, sorted from back to front. It is a function without a window or OpenGL: the tests, the drawing, the mouse and the editor use the same list. The parent is the one of `Transform`, whose position is not used; having two hierarchies would be worse than a component with fields that do nothing.

**Drawing.** Everything is an instance of one square: the shader rounds the corners, draws the border and the gradient. Rectangles in a row with the same texture go in one call. It happens after tone mapping (`Render_System::add_screen_pass`), so exposure and bloom do not change the colours that were chosen. The HUD of the demo is 121 rectangles in 5 calls, and about 0.03 ms of processor.

**Text.** `Font` turns each character into an image with the distance to its edge, once, at 48 pixels. With it the text is sharp at any size and has an outline without another image. The letters of the western languages are prepared when the font is first used, shared between threads (about 20 ms); any other is made when it appears, in about 0.5 ms. Texts are UTF-8. Without a font of its own, a text uses Segoe UI from the computer of the player: its license does not allow copying it with the game.

**Using it.** `Ui_System` runs after the input and before the scripts, with the rectangles of the last frame, which are the ones that the player sees. A click needs the button to be pressed and released over the same element. It publishes `Ui_Clicked`, and it can also press an action of the project: the button *Play again* has the action `restart`, and `Game_Rules` does not know that there is a button. While a menu is open, `input ().is_menu_open ()` says it, so the player of the game can stay still; what is under it is not clicked. During its first quarter of a second a menu does not take keys, because the last jump would choose its first button.

**Editing it.** The frame over an element moves it and changes its size, and stops at the sides and the middle of its parent and its siblings (`Alt` avoids it). A grid of sixteen places sets the anchors. What is hidden is shown while it is selected, so a menu that only appears at the end can be edited without leaving it visible by mistake.

Limits: text goes from left to right and without ligatures; there are no fields to write in, no scrolling areas, and nothing is cut by its parent.

## Editor for large scenes (phase 21)

**Several objects.** The selection is a list in `Debug_UI_System`, and the last one is the active one: the inspector shows its values and the gizmo is on it. A change in a field is given to the others, and only that field: `Scene::share_changes` compares the component before and after. What moves is the outermost of each branch, or a child would move twice.

**Prefabs with differences in any part.** Each entity of a copy has a `Prefab_Part`: the root of the copy and its identifier in the file (`3`, or `3/2` inside a nested prefab). The scene file has one entry for each copy:

```json
{ "id": 7, "prefab": "prefabs/drone.json", "removed_parts": ["5"],
  "components": { "Transform": { "position": [6.0, 1.1, 4.0] } },
  "parts": [ { "part": "2", "components": { "Light": { "intensity": 8.0 } } } ] }
```

To know what is different, `Scene_File` keeps the prefab as its file says (`Prefab_Base`), made in a registry of its own and read again when the file changes. The inspector marks the components that differ and can take one back to the prefab, or take the copy to the prefab so that all of them change. A part that is dragged out of its copy stops being a part.

**Assets that move.** An asset is still named by its path. The alternative was a permanent identifier for each one, kept in a second file next to it. It was left out because scenes would no longer say what they use, and a lost second file breaks everything that pointed to it. Instead, `Asset_Paths::move` does the work when something is moved or renamed in the editor:

- The path is changed in every JSON file of the project, in the open scene and in every step to undo. What is loaded stays loaded.
- `moved.json` remembers the old path, for what cannot be rewritten: a path in the C++ code, or a scene from another branch.
- A file moved outside the editor is looked for by its name. If there are two, nothing is guessed.
- What would break is refused before touching anything: a name that exists, another extension, a scene outside `scenes/`, a `.gltf` without the files next to it.

Materials are not files, so they change name in the library and in the fields whose name contains "material". Deleting sends the file to the recycle bin, after showing what uses it.

**Cost.** With 1,000 copies of the drone (7,068 entities) in Release, on the development machine:

| | Before | After |
|---|---|---|
| Frame of the editor | 32.6 ms | 8.9 ms |
| Copy of the scene, after each change | 320 ms | 33 to 59 ms |
| Loading it, or undoing | 830 ms | 175 to 185 ms |

The frame was lost in the labels of the scene, which looked for the children of each entity among all of them. The copy made a JSON of each component to compare it; `Json_Comparer` compares without making it, and almost nothing is different. Loading read the file of the prefab once for each copy. The windows of the editor are now in the profiler, each with its name.

Limits: shaders and the folders `scenes`, `prefabs` and `shaders` keep their names. Moving an asset cannot be undone with `Ctrl+Z`; it is moved back. A path built in the code from pieces is only found through `moved.json`.

## Physics and characters (phase 22)

**Shapes.** `Shape_Collider` is a sphere, a capsule, a cylinder, the hull of a mesh or its triangles. `Box_Collider` stays as it was, and is the one used if an entity has both. `Physics_Shapes` turns any of them, with the scale of the entity, into what Bullet needs, and is also what the debug wires and the triggers read, so what is drawn is what collides. The triangles of a mesh are sorted once for all its copies with the same mesh. A mesh that the simulation moves becomes a hull, because Bullet cannot simulate loose triangles.

`Collision_System` still moves dynamic boxes and answers for all triggers. The other shapes only enter there when the scene has a trigger: first their boxes, then a close look with the real shape. What it moves goes through the new shapes; a `Character` does not.

**Layers.** `Collision_Layers` has 16 names and which ones touch, kept in `project.json` and edited in a table of the *Project* window. The two systems and the queries ask the same object. In Bullet it is an `btOverlapFilterCallback`: a pair needs a simulated body and two layers that touch. When a rule changes while the game runs, the pairs are looked for again.

**Queries.** `physics ()` in a script gives `raycast`, `sweep` and `overlap`, with a filter of layers, an entity to ignore and *only what does not move*. The world of Bullet is only made when there is a body or a character, or when somebody asks; then it stays for 120 frames. `push`, `set_velocity` and `set_turn` are kept until the next step, so they also work on a body made in the same frame.

**Joints.** `Joint` ties a body to another one or to a point of the world, as they are when the game starts. The ball is a `btPoint2PointConstraint`; the other four are the same constraint of six axes with some of them locked. A joint is made again if its type, its place or one of its bodies changes; limits and motor change on the go. With more than `break_force` it breaks: the component is removed and `Joint_Broken` is published.

**Characters.** `Character` is a capsule that is not simulated: it is moved with sweeps, before the step of the world.

1. It goes with what is under it, by how much the matrix of the ground has changed.
2. It leaves what has moved into it.
3. It walks: the sweep stops at a wall and goes on along it. If something is in the way, it also tries from `step_height` higher, and keeps the way that goes further. A step counts by where its edge is, because the round end of a capsule rests on edges that are too high.
4. If it was on the ground, it looks for the ground down to the height of a step: that is how it goes down stairs without jumping. If not, it falls.
5. It pushes the bodies it walked against, never faster than it goes.

For the bodies it is a kinematic capsule. The script reads `is_grounded`, `ground`, `ground_normal` and `landing_speed`, and writes `velocity`.

**In the demo:** stairs, a terrace and a ramp, balls, a weight that hangs from a chain and a turnstile.

A query from a script can arrive before the first frame has placed anything. The bodies were born at the origin and the joints with them; now the matrices are computed before making the world.

Limits: a `Character` has no parent and is always upright; two characters do not push each other; a trigger with the triangles of a mesh counts as its box; `is_fast` is needed for a small body that crosses thin walls.

## Interface of the editor (phase 23)

### Actions
Everything that the editor can be asked to do is an `Action`: an id, a name, an icon, its keys and what it runs. Menus, tooltips, the list of keys and the command palette read them from the same place, so a key is written only once. `Actions::find_pressed` decides which ones run from a `Key_Moment` (modifiers, playing, typing, flying, popups), without Dear ImGui, and that is what the tests use.

- The modifiers have to be exactly the ones of the action.
- While a text is being written only function keys and combinations with `Ctrl` that the field does not use work. `Ctrl+Alt` never does: it is `AltGr`.
- An open popup stops everything except `F1`, `F2` and `F3`; a dialog that waits for an answer stops those too.

### Command palette
`Ctrl+P` finds commands, objects, assets, and components to add to the selection. The letters do not need to be together: `fuzzy_match` gives more points to whole words and to their starts, and says which letters to highlight. What is chosen runs at the start of the next frame, outside of the popup.

### Files of the user
Keys and preferences belong to the person, not to the project: they are in `%APPDATA%/Genesis Engine`, or in the folder of the variable `GENESIS_USER`. A file is written whole with another name and then takes the place of the old one, so an error in the middle does not break it. A finished game never touches this folder.

### Themes of the user
`make_theme` builds a whole theme, dark or light, from one colour: backgrounds, gradient, accent and the eight tints in OKLCH, so that all of them look equally light. `find_problems` says in plain words what cannot be read, and `fix_contrast` moves colours a little at a time until it can. `Theme_Library` keeps the built-in themes and one JSON file for each of the user in `themes/`, and a file with a mistake is reported and left out. While a theme that cannot be read is edited, the editor is shown with its text put right, so there is always a way back.

### Paint and gradients
There are nine built-in themes; *Reef* is the one at the start and *Pearl* the light one. The colours of a gradient are mixed in OKLab keeping their strength (`mix_colors`), so that two opposite colours do not meet in grey. `Paints` turns a gradient into two kinds of texture: a ramp of 256 pixels, filled by the processor, for sliders, buttons and cards, and the liquid paint of the menu bar and the headers, drawn by a fragment shader at the exact size in pixels where it is shown. A paint is drawn again only when its colours or its size change, and the few that move (first steps and *About*, while they have the focus and *less motion* is off) at most thirty times a second. Text over the paint has a dark or light glass under it, and the tests measure the contrast over that glass and over a filled slider.

`Preferences` keeps the number of the look. A file without it that names the old default theme gets *Reef*; any other choice is kept, and a theme file with three colours in its gradient still loads.

### Preferences
One window (`Preferences_View`, `Ctrl+,`) with five pages: appearance, your theme, keys, layouts and code editor. It only asks `Workspace` to change things, which applies them between frames, because a style or a layout cannot change in the middle of one. An `editor.ini` of an older version, with `Theme=` and `Size=`, is read once if there are no preferences yet.

### Layouts of the user
A layout with a name is the text that Dear ImGui writes for its windows and docks, in `layouts/`. `find_layout_problem` checks it before it is loaded, and a broken one changes nothing and says why. It keeps `Screen=`, so it is resized on a screen with another scale.

### Notices
`Notices` shows up to four small messages in a corner: what was done (saved, files added or recycled, the game built) and the warnings and errors written while the console is not on the screen. The same message again only counts. `Log_History` gives each entry the version in which it was written, so each one is announced once.

### Sharp on any screen
`Genesis_Engine.manifest` tells Windows that the program is DPI aware (per monitor), so Windows does not stretch its picture. Window, mouse and drawable are then measured in the same real pixels. A manifest works before any code runs, and an exported game is a copy of the same program. `SDL_HINT_WINDOWS_DPI_SCALING` must stay off: it would give points and pixels different sizes again.

The program now applies the scale of Windows by itself:

- The size asked for a window is for a screen at 100 %. `choose_window_size` makes it larger, or as large as fits. `--benchmark` asks for an exact size, so its numbers do not depend on the screen.
- The interface is scaled by the size that the user chose and by the scale of the monitor of the main window, checked between frames. Floating windows use the same one. Sizes that do not come from `em ()` go through `ui::px`; the handles over the scene use `View_Area::scale`.
- Docked windows keep their size in pixels, so `editor.ini` stores `Screen=` and they are resized when it differs. A file without it was saved at 100 %.
- Letters start on whole pixels, icons and the image of the scene are drawn on whole pixels, and thumbnails have mipmaps.

At 125 % the scene has 1.56 times more pixels than when Windows stretched it, so it costs more to draw.

### Folders of the scene
A folder is an entity with a `Name` and a `Scene_Folder`: no `Transform`, so no system sees it, and saving, loading, undo and old scenes work without code of their own. What is in it has an `In_Folder`. Folders only put things in order: going into one does not move anything. Only objects without a parent are in a folder; the rest goes with its parent, so `set_parent` removes `In_Folder`. An element of an interface stays in its canvas.

- **A folder is never in the selection.** `set_selection` leaves them out, and a click on one selects what is inside. So deleting, duplicating, grouping, the handles and the inspector know nothing about folders.
- **Hidden and locked are only of the editor, while stopped.** `mark_folders` gives the tags `Editor_Hidden` and `Editor_Locked` in one pass at the end of each frame; the renderer, the layout of the interface and the picking skip them. The tags are never saved, and `play` removes them before the first image of the game.
- **A prefab does not keep a folder.** Its file is written without `In_Folder`, it is not a difference of a copy, and a copy that goes back to its prefab stays in its folder.
- `Scene::find` leaves folders out: a folder called `Player` is not the player.
- After an undo every entity is a new one. The folders that were open are found again by their order or, if the number of folders changed, by their names, so a removed folder that comes back is open.

The rules are plain functions of `editor/Scene_Folders`, tested without a window.

### Files of the project
The asset browser creates, copies, moves and deletes files. What decides the names and what goes where is in `editor/Asset_Files`, without Dear ImGui and tested on temporary folders.

- **A copy is planned before it starts.** `plan_copy` says what goes where, what cannot go and which names are already there, so the question is asked once and cancelling leaves nothing half done. `run_copy` never writes over a file: to replace one, it sends it to the recycle bin first.
- **Files that go together stay together.** A `.gltf` takes the files that its `uri` name, inside a folder of its own.
- **Moving is not copying.** Cut and paste, rename and drag go through `Editor::move_assets`, which changes the path in the scene, the undo history and the files that use it, once for the whole group.
- **Deleting goes to the recycle bin**, after saying what uses the files. Undo does not bring them back. The open scene and the folders that the engine needs stay. The function that recycles is a parameter, so the tests never touch the real bin.
- **The keys follow the focus.** `Delete`, `Ctrl+C`, `Ctrl+V`, `Ctrl+D` and `Ctrl+A` act on files only when the assets window had the focus in the last frame, and never while a text is written or a popup is open.
- **Files from Windows** arrive as SDL events and are added to the folder under the mouse, or to the open one. Not while the game is playing.
- **The column at the left** shows the folders (with the favourites) or the types, chosen with `ui::segmented` and kept in the preferences. While a type is chosen, the folders say so in their first row, and going into a folder takes it away.
- **The shell of Windows** only receives paths made by `platform::shell_path` (absolute, with backslashes), and a refusal is written as a warning.

### Scripts as files
A script can be a file of the project, and then its path is its type in scenes and prefabs: `scripts/door.lua`. New projects have a `scripts/` folder. `Lua_Script` runs them ([what a script can do](scripting.md)).

- **What scripts reach.** Components are read and written through the `reflect` and `with_state` of their types (`Lua_Components.cpp`), so a new component needs nothing for scripts. The rest of the scene, events, `require` and the functions of the engine are in `Lua_World.cpp`. Callbacks and events are told when the `Event_Bus` delivers them, and `load_scene` waits for the next pass of `Script_System`, when no script is running.
- **One state for the project.** `Lua_Runtime` has one Lua state, a table for each file and a table for each object. It is made before the registry, because scripts give their tables back to it.
- **The values are in C++ while editing** and in the table of the object while it runs. A file that cannot be read keeps what was saved.
- **Reload** empties and fills the same table of the file, so the objects have the new functions without being made again. `Editor::begin_frame` looks for changes; an exported game does not.
- **The sandbox** opens only the libraries that cannot reach the machine. A count hook stops long calls; while it is raising, that thread has no hooks, which is why `xpcall` runs its handler afterwards and failed coroutines are never closed.
- **Speed.** In Release, 1,000 objects that move each frame take 0.5 to 0.9 ms with the limit off and 0.7 to 1.4 ms with it on, on the machine it is written on; the same in C++ takes 0.04 ms. The test `a_thousand_scripts_fit_in_a_frame` prints them.

- **A script that nobody knows is kept.** A `Kept_Script` stands in its place and saves the values as they were, so opening and saving a scene without the file, or without the C++ class, loses nothing. Links to entities and materials are kept as links.
- **Files are a kind of asset**, so renaming and moving them changes the scenes and prefabs that use them.
- **The code editor** is chosen in the preferences. `platform::open_code` starts a `.exe` with `CreateProcessW`, without a shell, and never asks Windows to *open* a script, which could run it. A message of the console that names `file.lua:12` opens that line.
- **What a language will need** is described in `Type_Registry`: the state of a component that scripts can read and is not saved (`with_state`), and events by name (`event`).

### Curves and gradients
`core/Curve` is a line of keys joined by cubic Hermite pieces (smooth, straight, step or with free tangents). `core/Gradient` has colour stops, mixed in linear space, and opacity stops of their own. Both are plain values: the JSON archives, undo, prefabs and the console treat them like any other field.

The inspector draws them small and opens an editor in a popup, with presets. While the popup is open, `Ctrl+Z` and `Delete` act on what is in it, and a step to undo ends when the mouse is released, not when the popup closes. With several objects selected that differ, the popup says so, and the first change gives all of them the same value.

### Materials
The `Material` window shows one material of the library on a sphere, a cube, a plane, a cylinder or the mesh of the selected object, under a light of its own or the one of the scene. The preview has a second `Renderer`, with a tiny shadow map and no timers in the profiler, so the material looks as it does in the game.

Changes to a material are part of undo, like the ones of the scene. Deleting one is not: a dialog asks which material takes its place, then the files that had it are rewritten, the library is saved and the old name is recorded in `moved.json`. The library keeps at least one material.

### First steps
A window that opens by itself once for each person, and always from *Help*: recent projects, scenes of this one and seven things to try, each one ticked when it is done. `editor/First_Steps` has the rules without Dear ImGui; `Workspace` only tells it what happens. It does not appear with `--benchmark`.

### Movement
Backgrounds of buttons and rows fade, the arrow of a card turns, *Play* changes its colour little by little, and what has just been made or found shines for a moment. `editor/Motion` does the arithmetic, the same at any frame rate, and *less motion* in the preferences turns all of it off. The state changes with the click and only the drawing comes later; heights are never animated, so nothing moves away from the mouse.

The toolbar gives up, in order, the text of *Play* and the groups that are used less, which go to a menu with three dots (`editor/Toolbar_Fit`). In a narrow place the tabs that are not in front show only their icon.

## Scripts in Lua (phase 24)

A script of the project is a `.lua` file of its assets ([how to write one](scripting.md)). `Lua_Script` is one more subclass of `Script`, so order, deferred destruction, undo, prefabs and copies work as for the C++ ones, and the two kinds hear the same events. Its type in a scene is its path.

**One state, a table for each file and one for each object.** What the file leaves in its table is a field. Values live in C++ while the game is stopped and in the table of the object while it runs. A script whose file cannot be read keeps its values as text, and saving the scene does not lose them.

**Safety.** Only the libraries that cannot reach the disk or the program are opened. A count hook stops a call after a second and the allocator stops at 256 MB; the limit of time is off in an exported game. Lua is compiled as C++, so its errors run destructors.

**One description of the API.** The table in `scripting/Script_Help.cpp` is the source of the help window and of the annotations for the Lua language server, together with what each component says in `reflect`. A test compares its names with what the Lua state really has, so that a new function cannot be left out.

**Reloading** fills the same table of the file again, so objects have the new functions at once. What was asked for with functions of the old file (timers, tasks, listeners) is dropped, and `on_reload` lets the script ask again.

## Modules so far

| Module | Files | Responsibility |
|---|---|---|
| `core/Window` | `Window.hpp/.cpp` | Creates the SDL2 window and the OpenGL 3.3 Core context, loads the GL functions with GLAD, handles vsync, resize and buffer swaps. RAII: the destructor releases both handles. |
| `core/Log` | `Log.hpp` | `log_info`, `log_warning`, `log_error` over `SDL_Log` (console and Visual Studio Output window). |
| `renderer/Render_Command` | `Render_Command.hpp/.cpp` | Stateless per-frame GL calls: clear colour, clear, viewport. |
| `ecs/Entity` | `Entity.hpp` | Entity handle: index + version. |
| `ecs/Component_Pool` | `Component_Pool.hpp` | Sparse set for one component type. |
| `ecs/Registry` | `Registry.hpp/.cpp` | Entities, pools, component access, views. |
| `ecs/View` | `View.hpp` | Iteration over entities with a set of components. |
| `components/*` | `Transform`, `Velocity`, `Mesh_Renderer`, `Camera_Component`, `Light_Component`, `Name` | Engine components. |
| `systems/System` | `System.hpp` | Base class: a task with access to the registry. |
| `systems/Movement_System` | `Movement_System.hpp/.cpp` | Applies `Velocity`. |
| `systems/Transform_System` | `Transform_System.hpp/.cpp` | World matrices and hierarchy. |
| `systems/Render_System` | `Render_System.hpp/.cpp` | Camera, light and mesh entities → `Renderer`. |
| `scripting/Script` | `Script.hpp/.cpp` | Base class of native scripts. |
| `scripting/Script_Component` | `Script_Component.hpp` | Scripts attached to an entity. |
| `systems/Script_System` | `Script_System.hpp/.cpp` | Runs scripts, deferred destruction. |
| `events/Event_Bus` | `Event_Bus.hpp` | Typed publish / subscribe with a per-frame queue. |
| `systems/Event_System` | `Event_System.hpp` | Dispatches the queued events. |
| `components/Box_Collider` | `Box_Collider.hpp` | Collision box, trigger and static flags. |
| `events/Collision_Events` | `Collision_Events.hpp` | `Trigger_Enter`, `Trigger_Exit`, `Collision_Enter`. |
| `systems/Collision_System` | `Collision_System.hpp/.cpp` | Sweep and prune, separation, collision events. |
| `components/Rigid_Body` | `Rigid_Body.hpp` | Mass, friction, restitution, kinematic flag. |
| `systems/Physics_System` | `Physics_System.hpp/.cpp` | Bullet world, fixed step, transforms and contact events. |
| `components/Shape_Collider`, `Joint`, `Character` | | Other shapes, what ties two bodies, and somebody who walks. |
| `core/Collision_Layers` | `Collision_Layers.hpp` | Names of the layers and which ones touch. |
| `systems/Physics_Shapes` | private | Colliders as shapes of Bullet. |
| `systems/Character_Mover` | private | Walks, steps, falls and slides with sweeps. |
| `systems/Debug_UI_System` | `Debug_UI_System.hpp/.cpp` | Frame of Dear ImGui: who gets each event, overlays, inspectors of the game. |
| `core/Job_System` | `Job_System.hpp/.cpp` | Worker threads, parallel loops and background tasks. |
| `core/Task` | `Task.hpp` | Base class of every per-frame task: name, priority, access, `initialize` / `execute(dt)` / `complete` / `finalize`. Priority constants. |
| `core/Project`, `Input_Map` | | Description of a game, new projects, finished games, and the actions of the player. |
| `core/Platform` | `Platform.hpp/.cpp` | What depends on Windows: other programs, file and folder dialogs, the recycle bin. |
| `core/Kernel` | `Kernel.hpp/.cpp` | Main loop, priority-sorted task list, deferred add/remove, delta time, FPS. |
| `core/Timer` | `Timer.hpp` | Elapsed seconds over `std::chrono::steady_clock`. |
| `core/Input` | `Input.hpp` | Keyboard, mouse and gamepad state for the current frame. |
| `core/Application` | `Application.hpp/.cpp` | Owns SDL, window, resources, renderer, registry, input and kernel; registers the engine systems. |
| `systems/Input_System` | `Input_System.hpp/.cpp` | Fills `Input` from the SDL event queue. |
| `systems/Present_System` | `Present_System.hpp` | Swaps the window buffers at the end of the frame. |
| `renderer/*` | `Shader`, `Texture`, `Mesh`, `Model_Loader`, `Material`, `Camera`, `Renderer`, `Render_Command` | See the renderer section above. |
| `renderer/Frustum`, `Lighting`, `Render_Target` | | What a camera sees; lights and environment of a frame; HDR image and shadow maps. |
| `renderer/Sky`, `Ambient_Occlusion`, `Bloom`, `Screen_Pass` | | Sky and the light that comes from it; effects over the whole screen. |
| `components/Environment_Component` | `Environment_Component.hpp` | Sky, fog, shadows and exposure of a scene. |
| `resources/Resource_Manager` | `Resource_Manager.hpp/.cpp` | Asset cache by path, material library, background loading of textures, hot reload. |
| `systems/Loading_System` | `Loading_System.hpp` | Gives the GPU the textures that are ready. |
| `scene/*` | `Archive`, `Type_Registry`, `Scene`, `Scene_File`, `Json_Archive` | Description of the types, scenes and prefabs in JSON, and what each copy has of its own. |
| `resources/Asset_Paths` | `Asset_Paths.hpp/.cpp` | Where each asset is, moving and renaming them, and what uses each one. |
| `editor/*` | `Editor`, `Gizmo`, `Ui_Archive` | Level editor. |
| `editor/Scene_Folders` | `Scene_Folders.hpp/.cpp` | What the folders of the hierarchy do: moving, removing, marks and kinds. |
| `editor/Workspace` | `Scene_View`, `Hierarchy_View`, `Inspector_View`, `World_View`, `Stats_View`, `Console_View`, `Profiler_View`, `Asset_Browser` | Main window of the editor and what is docked in it. |
| `scripting/Lua_*` | `Lua_Runtime`, `Lua_Script` | The state of Lua, what scripts can reach, and the scripts that are files. |
| `scripting/Script_Help`, `editor/Script_Help_View` | `.hpp/.cpp` | What scripts can use, the window that shows it and the files for code completion. |
| `editor/Theme`, `Icons`, `Widgets`, `Look` | | Colours, icons, widgets, and which ones each kind of thing has. |
| `editor/Paints` | `.hpp/.cpp` | The textures of the gradients and of the liquid paint. |
| `editor/Theme_Library`, `Layout_Text` | | Themes of the user as files, and the check of a saved layout. |
| `editor/Preferences_View`, `Notices` | | Window of preferences, and the messages in the corner. |
| `editor/Actions`, `Palette_View`, `Preferences`, `User_Files` | | Commands and their keys, the palette, and what is kept for each person. |
| `editor/Thumbnails`, `Asset_List`, `Asset_Drag` | | Images of the assets, the list of files, and dragging them. |
| `editor/Asset_Files` | `Asset_Files.hpp/.cpp` | Entries of a folder, sorting, names, copies and the history of folders, without a window. |
| `core/Profiler`, `renderer/Gpu_Timer` | | Time of each thread and of the graphics card. |
| `core/Console`, `Log_History`, `Engine_Commands` | | Commands and the last messages of the log. |
| `systems/Raycast` | `Raycast.hpp/.cpp` | Rays against the box colliders. |
| `animation/*` | `Skeleton`, `Model`, `Gltf_Loader` | Skeletons, clips and glTF files. |
| `systems/Animation_System` | `Animation_System.hpp/.cpp` | Poses of every `Animator`. |
| `audio/*` | `Mixer`, `Audio` | Mixing, and the sound card. |
| `systems/Audio_System` | `Audio_System.hpp/.cpp` | Listener and `Audio_Source` components. |
| `ui/*` | `Ui_Layout`, `Ui_Renderer`, `Font` | Place, drawing and letters of the interface of the game. |
| `systems/Ui_System` | `Ui_System.hpp/.cpp` | Mouse, keyboard and gamepad on it. |
| `components/Ui_Components`, `events/Ui_Events` | | Canvas, elements, buttons, and what they publish. |
| `editor/Ui_Handles` | `Ui_Handles.hpp/.cpp` | Frame to move an element and change its size. |
| `core/Color`, `core/Curve`, `core/Gradient` | `.hpp/.cpp` | Colour spaces, and values that change along a line. |
| `editor/Curve_Editor` | `.hpp/.cpp` | The popups that edit curves and gradients. |
| `editor/Material_View`, `editor/Material_Preview` | `.hpp/.cpp` | The window of a material, its dialogs and its preview. |
| `editor/First_Steps`, `editor/First_Steps_View` | `.hpp/.cpp` | What a new user is invited to try, and its window. |
| `editor/Motion`, `editor/Toolbar_Fit` | `.hpp/.cpp` | How things move, and what fits in the toolbar. |
| `systems/Particle_System` | `Particle_System.hpp/.cpp` | Moves and draws the particles of every `Particle_Emitter`. |
| `Game` | `main.cpp`, `Demo_Scene`, `Game_Events.hpp`, `Game_Components.hpp`, `scripts/` | Builds the level and handles global keys; the game itself is scripts, components and events. |
