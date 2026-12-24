# Genesis Engine

[![Build](https://github.com/miguelrg14/ECS_Engine/actions/workflows/build.yml/badge.svg)](https://github.com/miguelrg14/ECS_Engine/actions/workflows/build.yml)

A small game engine written from scratch in **C++20 and OpenGL 3.3 (Core Profile)**, built around a data-oriented **Entity Component System**, with physically based rendering, skeletal animation, a level editor, a playable demo and unit tests.

<p align="center">
  <img src="docs/images/demo.gif" alt="Gameplay: a blocky character runs across a wooden arena followed by a fox, collects two glowing orbs that burst into sparks, jumps over a crate, and is caught by a patrolling drone" width="720">
</p>

It revisits the final assignment of the *Graphics Engines and Plugins* course (Game Design & Development degree): a task kernel, an entity/component subsystem and a messaging subsystem, split into an `Engine` static library and a `Game` executable. This version replaces the object-oriented entity model of the original assignment with a real ECS, and draws with my own renderer from [VS_3D-Renderer](https://github.com/miguelrg14/VS_3D-Renderer).

**[Download the latest build](https://github.com/miguelrg14/ECS_Engine/releases/latest)** (Windows x64, unzip and run the program).

---

## Features

| Area | What it does |
|---|---|
| **ECS core** | Entities are 32-bit IDs with a generation counter. One sparse-set pool per component type: O(1) add, remove and lookup, components packed contiguously. `view<A, B>()` walks the rarest component first. |
| **Task kernel** | Systems run in priority order every frame, with a clamped delta time and per-task timing. Those that declare what they read and write, and do not conflict, run at the same time. |
| **Threads** | Job system with parallel loops for movement, transforms, animation, particles and culling; textures are decoded in the background. With 50,000 moving cubes they cut the frame time by half. |
| **Transforms** | Position, quaternion rotation and scale with parent/child hierarchy; world matrices resolved once per frame in any creation order. |
| **Renderer** | OpenGL 3.3 Core: shaders with cached uniforms, interleaved meshes, mipmapped textures, materials shared between entities. Instancing and frustum culling: 50,000 cubes take 64 draw calls, shadows included. Independent of the ECS. |
| **Lighting** | Physically based materials (Cook-Torrance, GGX) with normal, roughness and metallic maps, 16 point lights, sun with 4 cascaded shadow maps, HDR with 4x MSAA. |
| **Sky and image** | Physical sky that follows the sun and lights the scene (image-based lighting), ambient occlusion, bloom, distance fog, ACES tone mapping. |
| **Animation** | glTF models with skeleton and clips, cross-fades, skinning on the GPU. |
| **Scenes** | Levels, prefabs and materials are JSON files. A copy of a prefab keeps only what is different in it, in any of its parts, and receives the rest from the file. One `reflect` function per type is enough to save it, load it and edit it. |
| **Editor** | Windows that dock, resize, stack as tabs or leave the main window; five layouts and your own, nine colour themes and your own, made from one colour and always readable, with gradients of two to eight colours that flow like liquid paint, keys that can be changed, a command palette, and any size, sharp at any scale of Windows. Create, select several objects, change them together, group and undo; folders with a colour and an icon that hide or lock what is inside, and filters by kind; play inside the editor and stop to get the scene back; inspector for any component or script, with visual editors for curves and gradients; a window for materials with a live preview; first steps for who opens it the first time; a toolbar that fits any width and size; hot reload of shaders and textures. |
| **Game interface** | Text, images, buttons, bars and lists as components, with anchors for any screen size, moved with the mouse in the scene. Menus work with mouse, keyboard and gamepad; a button can do the same as any input action. |
| **Sound and particles** | Own mixer with volume, pitch and position over SDL audio; instanced particles with emitters in the scene, whose size and colour over their life are a curve and a gradient. |
| **Projects** | A game is a folder with its assets and a `project.json`. *Build game* writes a folder with the finished game, which starts without the editor. |
| **Input** | Keyboard, mouse and gamepad, as actions with a name (`jump`, `move`) whose keys are changed in the editor. |
| **Scripts** | Gameplay logic as C++ classes or as [Lua files of the project](docs/scripting.md) attached to entities (`on_create`, `on_update`, `on_destroy`), several per entity, deferred destruction. Lua scripts are made and added from the editor, show their fields in the inspector and are reloaded while the game runs. |
| **Events** | Typed publish/subscribe: any struct is an event, delivered once per frame; subscribing and unsubscribing from inside a handler is safe. |
| **Collisions** | Boxes, spheres, capsules, cylinders, hulls and meshes, solid or as triggers with enter and exit events; 16 named layers that say which ones touch; rays, sweeps and overlaps for the scripts. |
| **Physics** | Optional rigid bodies simulated with Bullet, with a fixed time step: they fall, roll, stack and get pushed. Joints of five types (fixed, ball, hinge, slider, spring) with limits, motors and a force that breaks them. |
| **Characters** | A capsule that goes up steps and slopes, slides along walls, rides what moves under it and pushes bodies. A script only says at which speed it wants to go. |
| **Stats** | Frame-time graph, what is drawn and simulated, and the time of each system. |
| **Profiler** | What each thread and the graphics card did in each of the last 300 frames, with a pause at the first slow one. Traces open in Perfetto. |
| **Console** | Log and commands with completion: open scenes, spawn prefabs, read and change any field of an entity. The game adds its own. |
| **Asset browser** | Thumbnails of models, materials and textures, dragged to the scene or to a field; a material is edited with a double click and deleted after choosing what takes its place. Folders with a menu on the right button to create, add, copy, move and delete, favourites, sorting, back and forward, and files dropped from Windows. What is moved or renamed is changed in everything that uses it; what is deleted goes to the recycle bin. |
| **Tests and CI** | 394 unit tests run after every build; GitHub Actions builds Debug and Release with Visual Studio 2026 on every push. |

<p align="center">
  <img src="docs/images/editor.png" alt="The editor: a bar of liquid paint in many colours, the hierarchy at the left, the arena in the middle with the handles of the selected object, the inspector at the right with a coloured card for each component, and the materials as spheres at the bottom" width="900">
  <br><em>The editor. Every kind of object, component and asset has the same icon and colour everywhere</em>
</p>

<p align="center">
  <img src="docs/images/materials.png" alt="The window of a material over the editor: a sphere of wood in the preview, buttons to change its shape, and cards with its colour, relief, surface and light" width="900">
  <br><em>A material with its preview, as it looks in the game</em>
</p>

<p align="center">
  <img src="docs/images/curves.png" alt="An emitter of golden sparks in the arena while the popup that edits their size over life is open, with a curve shaped like a bell and its presets" width="900">
  <br><em>The size of the particles along their life is a curve</em>
</p>

<p align="center">
  <img src="docs/images/themes.png" alt="Four themes of the editor, each with a different layout: a dark one with every colour, a light one, a green one and a red one" width="900">
  <br><em>Reef, Pearl, Jungle and Ember, each with a different layout</em>
</p>

<p align="center">
  <img src="docs/images/interface.png" alt="The menu of the end of a round while it is edited: a violet panel with a title and two buttons, one pink and selected, over the darkened arena; its components are in the inspector" width="900">
  <br><em>The interface of a game is edited in the scene. What is hidden, like this menu, appears when it is selected</em>
</p>

<p align="center">
  <img src="docs/images/sky.png" alt="The arena at midday and at sunset: in the second image the sun is low over the horizon, the sky is orange around it, the shadows are long and the wood of the floor shines" width="800">
  <br><em>The same scene with the sun in two places: sky, ambient light, fog and shadows follow it</em>
</p>

---

## Scripts in Lua

A script is a file of the project. What it leaves in its table is shown in the inspector, saving it changes the running game, and the editor has the help of everything that it can use, with examples. VS Code completes the same names. More in **[docs/scripting.md](docs/scripting.md)**.

```lua
local Spinner = script ()

Spinner.speed = range (90, 0, 360)

function Spinner:on_update (dt)
    self.transform:turn (vec3 (0, 1, 0), self.speed * dt)
end
```

<p align="center">
  <img src="docs/images/scripts.png" alt="The window of script help over the editor, with the groups at the left and the fields a script can declare with their examples; at the right, the inspector shows the fields of the script of a door" width="900">
  <br><em>The help of the scripts, and the fields of one of them in the inspector</em>
</p>

---

## The demo

Collect the 5 orbs in the arena within 90 seconds. Patrolling drones send you back to the start; one orb waits on top of the crate stairs. The tower of crates at the back is there to be knocked down, and the fox follows you around.

<p align="center">
  <img src="docs/images/physics.gif" alt="The player walks into a tower of wooden crates, which topples over and scatters across the arena floor" width="640">
  <br><em>Rigid bodies: the player pushes the base and the tower comes down</em>
</p>

| Keyboard and mouse | Action |
|---|---|
| `W` `A` `S` `D` | Move (relative to the camera) |
| `Shift` (hold) | Run |
| `Space` | Jump |
| Right mouse (hold) + move | Orbit the camera |
| Mouse wheel | Zoom |
| `R` | New round |
| `F1` | The game in the whole window, or inside the editor |
| `F2` / `F3` | Play or stop / pause |
| Key to the left of `1` | Console |
| `Tab` | Free fly camera (`W` `A` `S` `D` + `Q` / `E`, right mouse to look) |
| `C` | Add / remove 1,000 spinning cubes (stress test) |
| `T` (hold) | Time of day: the sun moves, and the sky, the light and the shadows with it |
| `L` / `F` / `X` / `V` / `M` | Pause light / fog / wireframe / vsync / mute |
| `Esc` | Stop, or quit if the game has the whole window |

With a gamepad: left stick to move, `X` to run, right stick to orbit, `A` to jump and `Start` for a new round.

The program starts in the editor; `--play` starts the game directly. In the editor: click to select, `W` `E` `R` for the move, rotate and scale gizmos (in steps with `Ctrl` or the magnet), right mouse + `W` `A` `S` `D` `Q` `E` to fly, `F` to focus, `Ctrl` or `Shift` + click or a drag over the scene to select several, `Ctrl+A` for all, `Ctrl+G` to group, `Ctrl+D` to duplicate, `Delete` to delete, `Ctrl+Z` / `Ctrl+Y` to undo and redo, `Ctrl+S` to save, `Ctrl+N` for a new scene, `Ctrl+P` for the command palette, which finds any command, object or asset, `Ctrl+,` for the preferences: themes, size, corners, spacing, less motion, keys and layouts. The keys of this list are the ones at the start; any of them can be changed. Models, prefabs, materials, sounds and textures are dragged from the assets to the scene or to the hierarchy; windows are dragged by their tab. With the focus in the assets, `Ctrl+X` `Ctrl+C` `Ctrl+V` `Ctrl+D` `Ctrl+A` and `Delete` act on files, and `Alt` + arrows go back, forward and up. *Help > Keys and mouse* has the whole list.

In the console, `help` lists the commands. For example, `set Player Transform.position 0 5 0`, `spawn prefabs/drone.json`, or `sun 5` for a sunset.

---

## How a frame runs

```mermaid
flowchart LR
    L["Loading_System<br/>5"] --> A["Input_System<br/>10"]
    A --> U["Ui_System<br/>15"]
    U --> B["Script_System<br/>20"]
    B --> C["Movement_System 30<br/>Animation_System 40"]
    C --> D["Transform_System<br/>50"]
    D --> P["Physics_System<br/>52"]
    P --> E["Collision_System<br/>55"]
    E --> K["Particle_System 57<br/>Audio_System 58"]
    K --> F["Event_System<br/>60"]
    F --> G["Render_System<br/>90"]
    G --> H["Debug_UI_System<br/>100"]
    H --> I["Present_System<br/>1000"]
```

Every name is a `Task` registered in the `Kernel` with its priority; the two in the same box run at the same time. Scripts move things, transforms are resolved, rigid bodies are simulated, collisions push solids apart and queue trigger events, events are delivered, and only then is the frame drawn, so what you see is always consistent with that frame's logic.

---

## The code at a glance

A scene object is an entity with components; the engine's systems do the rest:

```cpp
engine::Entity cube = registry.create ();
registry.add< engine::Transform     >(cube).position = { 0.f, 1.2f, 0.f };
registry.add< engine::Mesh_Renderer >(cube, cube_mesh, checker_material);
registry.add< engine::Velocity      >(cube, glm::vec3(0.f), glm::vec3(0.f, 0.8f, 0.f));   // spins
registry.add< engine::Box_Collider  >(cube);                                                // solid

engine::Entity moon = registry.create ();
registry.add< engine::Transform     >(moon).parent = cube;                                  // orbits with it
```

Systems are loops over the components they need:

```cpp
registry.view< Transform, Velocity >().each ([dt] (Transform & transform, Velocity & velocity)
{
    transform.position += velocity.linear * dt;
});
```

Behaviour goes in scripts, which talk through events without knowing each other:

```cpp
struct Landed { engine::Entity entity; float impact_speed; };          // any struct is an event

class Player_Controller : public engine::Script
{
    void on_update (float dt) override
    {
        // ... move, jump, fall ...
        if (just_landed) publish (Landed{ entity (), fall_speed });
    }
};

class Squash_And_Stretch : public engine::Script
{
    void on_create () override
    {
        subscribe< Landed >([this] (const Landed & event) { if (event.entity == entity ()) squash (event.impact_speed); });
    }
};

registry.add< engine::Script_Component >(player).bind< Player_Controller >(camera);
registry.get< engine::Script_Component >(player).bind< Squash_And_Stretch >();
```

---

## Design decisions

- **Sparse sets instead of objects with component maps.** The original assignment stored components in `std::map<std::string, std::shared_ptr<Component>>` per entity. Here components of one type are packed in one array, found by C++ type at compile time instead of by string, and systems walk only the entities that have what they need.
- **The renderer knows nothing about entities.** `Render_System` is the only place where the ECS meets OpenGL; the renderer can be tested or reused without the ECS.
- **Typed, queued events.** A typo in an event name is a compile error, and handlers run at a fixed point of the frame instead of in the middle of the sender's update.
- **Own collision system for the game, Bullet only for rigid bodies.** Blocking, standing on platforms and trigger zones need a few hundred lines of tested code, not a physics library. Rigid bodies do need one, so `Physics_System` wraps Bullet behind the same `Box_Collider` and the same events: `Game_Rules` did not change by a line when it was added.
- **One description per type.** The `reflect` function of a component or script serves the scene files, the inspector, undo and duplicating. A new script is editable without any editor code.
- **Safe by default with threads.** A system that declares nothing runs alone. Forgetting to declare is slow, never wrong.
- **The sky is computed, not loaded.** Moving the sun is enough to change the time of day, and there is no image whose light contradicts the scene.
- **The editor has a language of its own.** Icons are short texts drawn as vectors, so they are sharp at any size and take the colour of the theme; the tests check that text and icons can be read in every theme.
- **Assets are named by their path.** Scenes can be read and compared in Git, with no hidden identifier in a second file per asset. The price is that moving one rewrites the files that name it, and the editor does it.
- **Undo by copies of the scene.** Slower and heavier than recording commands, but no change can be forgotten.
- **Bullet stays behind one source file.** No engine header includes it, and the Bullet world exists only while some entity has a `Rigid_Body`.
- **Tests on every build.** A failing test fails the build locally and on GitHub.

Full write-up of each part in **[docs/architecture.md](docs/architecture.md)**.

---

## Building

**Requirements:** Windows 10/11 x64, Visual Studio 2026 with *Desktop development with C++* (toolset v145), a GPU with OpenGL 3.3.

```text
1. git clone https://github.com/miguelrg14/ECS_Engine.git
2. Open Genesis_Engine.sln
3. Select x64 and Debug or Release
4. Press F5
```

`Game` is the startup project and builds `Engine` first. Building the solution also builds and runs `Tests`. Everything the engine needs is in [`libraries/`](libraries/); there is nothing to install. Details and troubleshooting in **[docs/building.md](docs/building.md)**.

### Project layout

```text
Genesis_Engine/
├── Genesis_Engine.sln
├── props/Common.props        # settings shared by every project (C++20, /W4, paths)
├── Engine/                   # static library: core/, ecs/, components/, systems/, scripting/, events/, scene/, renderer/, animation/, audio/, editor/, resources/
├── Game/                     # the demo: scene, gameplay scripts, assets and shaders
├── Tests/                    # unit tests, run after every build
├── tools/                    # scripts that generate the sounds and the relief of the textures
├── libraries/                # third-party code, each with its license
├── docs/                     # architecture, building, roadmap, images
└── .github/workflows/        # Windows build, tests and releases
```

### Tech stack

| Library | Use |
|---|---|
| [SDL2](https://www.libsdl.org/) 2.30.9 | Window, OpenGL context, input, audio output |
| [GLAD](https://glad.dav1d.de/) 0.1.36 | OpenGL 3.3 Core loader (compiled from source) |
| [GLM](https://github.com/g-truc/glm) 1.0.1 | Vectors, matrices, quaternions |
| [stb_image](https://github.com/nothings/stb) 2.34 | Image decoding (header-only) |
| [tinyobjloader](https://github.com/tinyobjloader/tinyobjloader) 2.0.0rc13 | .obj loading (header-only) |
| [cgltf](https://github.com/jkuhlmann/cgltf) 1.15 | glTF parsing (header-only) |
| [nlohmann/json](https://github.com/nlohmann/json) 3.12.0 | Scene, prefab and material files (header-only) |
| [Dear ImGui](https://github.com/ocornut/imgui) 1.93.0, docking branch | Editor. Its copy of [stb_truetype](https://github.com/nothings/stb) reads the fonts of the game |
| [Bullet](https://github.com/bulletphysics/bullet3) 3.25 | Rigid-body simulation (compiled from source) |
| [Lua](https://www.lua.org/) 5.4.9 | The scripts of a project, compiled from source |

---

## Roadmap

| Phase | Goal | Status |
|---|---|---|
| 1 · Solution skeleton | `Engine` library + `Game` executable, SDL2 window, OpenGL 3.3 context | ✅ |
| 2 · Kernel, timer, input | Priority-ordered tasks, frame timer, keyboard and mouse state | ✅ |
| 3 · Renderer module | Shaders, meshes, textures, materials, resource cache, .obj models | ✅ |
| 4 · ECS core | Sparse-set pools, registry, views, unit tests | ✅ |
| 5 · Components and systems | Transform hierarchy, camera, light, movement and render systems | ✅ |
| 6 · Scripts and events | Native scripts, typed event bus, player controller | ✅ |
| 7 · Collisions and demo | Box colliders and triggers, the orb arena | ✅ |
| 8 · Debug tools and release | Dear ImGui tools, CI, packaged build, documentation | ✅ |
| 9 · Physics | Optional Bullet `Physics_System` with rigid bodies, behind the same components and events | ✅ |
| 10 · Performance | Instanced rendering, frustum culling, benchmark | ✅ |
| 11 · Scenes | Levels, prefabs and materials as JSON, type registry | ✅ |
| 12 · Lighting | Physically based materials, shadows, 16 lights, HDR | ✅ |
| 13 · Editor | Play mode, gizmos, undo, generic inspector, hot reload | ✅ |
| 14 · Content | glTF animation, sound, particles, gamepad | ✅ |
| 15 · Threads | Job system, parallel systems, background loading | ✅ |
| 16 · Image | Normal maps, physical sky with image-based lighting, cascaded shadows, ambient occlusion, bloom | ✅ |
| 17 · Tools | Profiler of threads and graphics card, console, asset browser | ✅ |
| 18 · Editor interface | Docked windows, layouts, themes, scene inside a window, menus to create anything | ✅ |
| 19 · Projects and export | A folder per game, *Build game*, input as actions | ✅ |
| 20 · Game interface | Text, images, buttons and bars as components, edited in the scene, for mouse, keyboard and gamepad | ✅ |
| 21 · Editor for large scenes | Several objects at once, prefabs with differences in any part, folders and assets that can be moved | ✅ |
| 22 · Physics and characters | More shapes, joints, layers, a character that climbs steps and slopes | ✅ |
| 23 · Interface of the editor | Themes and layouts of the user, keys that can be changed, a palette of commands, visual editors, first steps | ✅ |
| 24 · Scripting language | Scripts in Lua, reloaded while the game runs | ✅ |
| 25 · Animation | State machine with blending, events in the clips, inverse kinematics | Next |

Later come navigation, a launcher, other platforms, and a graphics layer with Vulkan, DirectX 12, ray tracing and path tracing. The whole plan is in **[docs/roadmap.md](docs/roadmap.md)**.

---

## Credits

- **Fox** (`Game/assets/models/Fox.glb`), from the [glTF Sample Assets](https://github.com/KhronosGroup/glTF-Sample-Assets/tree/main/Models/Fox): model by PixelMannen (CC0 1.0), rigging and animation by tomkranis (CC BY 4.0), conversion to glTF by @AsoboStudio and @scurest (CC BY 4.0).
- Umbrella and plant models, their textures, and the wood and UV-checker textures: from my [VS_3D-Renderer](https://github.com/miguelrg14/VS_3D-Renderer) assignment, as was the Blinn-Phong and fog shader the first versions of this engine used.
- Normal and roughness maps of the wood: generated by [`tools/make_surface_maps.js`](tools/make_surface_maps.js).
- Sounds: generated by [`tools/make_sounds.js`](tools/make_sounds.js).
- Third-party libraries listed above, each under its own license in `libraries/`. A built game carries those licenses in its `licenses/` folder.

## License

My code is released under the [MIT License](LICENSE).
