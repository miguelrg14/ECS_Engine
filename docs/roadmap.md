# Roadmap

What is missing to make whole games and interactive applications with Genesis Engine, in the order in which I plan to do it. Each phase leaves the engine working, with its tests and its documentation.

The order follows two rules: first what a finished game cannot do without, and nothing that depends on a later phase.

## First: from a demo to any game

| Phase | Goal | Why here |
|---|---|---|
| 19 · Projects and export ✅ | A project is a folder with its settings, scenes and assets. The editor creates and opens projects, and *Build game* writes a folder with the game, which starts without the editor. Input as named actions (`jump`, `move`) whose keys are data and not code. | Without it the engine only makes its own demo. |
| 20 · Game interface ✅ | Text, images, buttons and bars as components, with anchors for any screen size, edited in the scene window and usable with a gamepad. | The HUD of the demo was written in Dear ImGui, which is for tools. |
| 21 · Editor for large scenes | Several objects selected at once, prefabs whose copies keep their differences, folders, renaming and moving assets without breaking what uses them (each asset gets a permanent identifier). | Later phases add content; it has to be manageable before. |
| 22 · Physics and characters | Spheres, capsules and meshes as colliders, joints, layers, a character that climbs steps and slopes, queries by shape. | |
| 23 · Animation | State machine with blending, layers by body part, events in the clips, inverse kinematics for feet and hands, a window to edit it. | |
| 24 · Scripting language | Scripts in Lua, reloaded while the game runs, with the same events and fields in the inspector as the C++ ones. | Needs the input, interface and physics that it exposes. |
| 25 · Navigation and behaviour | Navigation mesh made from the scene, paths, avoidance and behaviour trees. | |

## Then: graphics that do not depend on one API

| Phase | Goal | Why here |
|---|---|---|
| 26 · Graphics layer | The renderer talks to an interface of devices, buffers, pipelines and command lists. OpenGL becomes its first implementation, with the same image as before, checked by comparing captures. A frame graph decides the order of the passes. | Vulkan and DirectX 12 need it. Without it there would be three renderers. |
| 27 · Vulkan | Second implementation: explicit memory and synchronisation, commands recorded in several threads. | It is the closest to the new interface, and also works on Linux. |
| 28 · DirectX 12 | Third implementation, with shaders compiled from the same source as the others. | By then the interface is already proven with two. |
| 29 · Ray tracing | Acceleration structures for the scene, and shadows, reflections and ambient occlusion with the hardware of the card (DXR and `VK_KHR_ray_tracing_pipeline`). The current techniques stay for the cards that do not have it. | Only exists in the two previous APIs. |
| 30 · Path tracing | A mode that follows the light until the image converges, as a reference and for renders, and a real-time one with few rays per pixel, reuse of samples and a denoiser. | Uses the structures and materials of phase 29. |

## In parallel, when a phase needs it

- **Rendering:** transparency, decals, reflection probes, temporal antialiasing, levels of detail, terrain and vegetation.
- **Assets:** a cooked format with compressed textures and fast loading, streaming of large levels.
- **Sound:** buses and effects, long music read from disk.
- **Platforms:** CMake, then Linux.
- **Networking:** replicated components with a server that has authority, and prediction in the client.
- **Quality:** captures compared in CI, reports of crashes, and a second demo of another kind to prove that the engine is not made for the first one.
