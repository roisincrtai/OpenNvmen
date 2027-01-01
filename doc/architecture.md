# Open Nvmen architecture

This document is the design of the engine: its modules, how they depend on each other, the rules every module follows, how it is tested, and the order in which it is built.

## Goals

- Games of any size in 2D and 3D, from a tile-based story game to a large streamed open world.
- Pictures that hold up next to the best commercial engines: physically based materials, real-time global light, ray-traced shadows and reflections, and film-quality anti-aliasing and scaling.
- Metal and OpenGL as complete, general-purpose back ends from the start, with the same features and the same pictures, plus a processor back end that defines the exact answer.
- Predictable speed and memory: every frame has a time budget and every module a memory budget, and both are tested.
- A whole game can be driven and checked by a script from the command line, without a person at the keyboard, while the game's window is shown.

## Layers

Each module may use only the modules below it.

| Layer | Modules |
|---|---|
| Tools | editor, asset cooker, command-line control client |
| Game framework | gameplay, scripting, user interface, save data |
| World | scene, animation, physics, navigation, audio, particles |
| Rendering | render graph, materials, lighting, ray tracing, 2D renderer, post-processing |
| Graphics devices | device interface; Metal, OpenGL and processor back ends |
| Platform | windows, input, files, threads, timing, sockets |
| Core | math, memory, containers, jobs, logging, reflection, serialization |

## Modules

### core
- **math:** vectors, matrices, quaternions, transforms, bounding volumes, colour spaces; single and double precision for large worlds.
- **memory:** frame and scratch allocators, pools, per-module budgets with counters that tests read. Budgets are named and count bytes, peak, live allocations and failures; the control `status` command reports them.
- **jobs:** one shared worker pool for the whole engine, with task graphs, priorities and a main-thread queue. Nothing else creates threads: blocking work such as sockets runs as a service thread owned by the pool. Each thread has work-stealing queues, and a thread that waits runs other work meanwhile.
- **containers and utilities:** small vectors, slot maps with generation-checked handles, ring buffers, interned names, 64-bit hashing, half floats and fixed-point numbers, logging with sinks, and result types for errors.
- **reflection and serialization:** types describe their fields once; saving, loading, the editor and scripting all use that description. Objects are saved through a tree of plain values, as a checked binary format or as JSON; fields are matched by name and each type carries a version with an upgrade function, so old saves load into new types.
- **files and time:** folders and packages joined in one mount table, mapped reading, loading on the worker pool; a high-resolution clock and a fixed-step game clock with interpolation.

The interfaces are described in [core.md](core.md).

### platform
- Windows, displays (with their real pixel scale), keyboard, mouse, game controllers, files, timing, threads.
- **control:** a local socket server inside every program built with the engine, and the `nvmen` command-line tool that talks to it. Commands today: ping, status, pixel, screenshot, resize, quit; next: key and mouse input, waits on conditions, recordings, speed, pause, and each module's own state. This is how tests play a game. See [control.md](control.md).

### graphics devices
- One device interface: buffers, textures, samplers, shaders, pipelines, command lists, render passes, fences, queries, acceleration structures.
- **Metal** and **OpenGL** back ends, each complete. Shaders are written once in the engine's own shading language and translated to Metal Shading Language and GLSL.
- **processor** back end: the same interface, run on the worker pool. It is slower, and exact: picture tests compare Metal and OpenGL against it.
- Multisampling, mipmaps, anisotropic filtering and colour management behave the same on every back end.

### rendering
- **render graph:** each frame is a graph of passes with declared inputs and outputs, so memory is reused and passes are reordered and culled automatically.
- **materials:** physically based metal/roughness shading, plus unlit, toon, glass, skin, hair, cloth and terrain materials; material graphs for artists.
- **lighting:** clustered forward and deferred paths, shadow maps with filtering, image-based light, light maps, real-time global light.
- **text:** vector fonts. The engine reads TrueType and OpenType outlines and font collections itself, and draws every letter from its curves at the exact size asked for, so text stays sharp when a window grows; letters are never scaled pictures. The module stands on its own and needs no other module; see [text.md](text.md).
- **ray tracing:** the engine's own bounding volume hierarchy; hybrid mode traces shadows, reflections and transparency over the rasterized picture; path-traced mode traces the whole picture with a denoiser.
- **2D:** sprites, sprite sheets, tile maps, 2D light and shadow, vector shapes and text, sharing the device, render graph and post-processing with 3D.
  Built so far: a sprite atlas painted from computed drawings, sprite batches, autotiled tile layers, 2D particles and a 2D camera with look-ahead, smoothing and shake (render/sprites); a canvas stage that runs a game in fixed 1/120 s steps and draws its layers with alpha or additive blending on Metal and OpenGL from ring-buffered vertex memory (host Canvas).
- **post-processing:** tone mapping, bloom, depth of field, motion blur, temporal and multisample anti-aliasing, and an edge-adaptive scaler with contrast-adaptive sharpening for showing a picture at another size.

### world
- **scene:** entities with components, a transform hierarchy, cameras, lights, prefabs, and levels that stream in and out by distance.
- **animation:** skeletal animation, blend trees, state machines, inverse kinematics, morph targets, vertex animation, timelines for cut scenes.
- **physics:** rigid bodies, collision shapes, triggers, joints, a character controller, ray and shape queries.
  Built so far: tile-grid collision with solid, one-way and hazard cells, moving and one-way solids that carry what stands on them (physics/tiles), and a platformer controller with accelerated running, coyote time, jump buffering and variable jump height (physics/platformer).
- **navigation:** navigation meshes built from level geometry, grid navigation for 2D, path search, steering, crowds.
- **audio:** a mixer with buses and effects, streamed music, 3D positional sound, reverb zones.
  Built so far, among the rest: sound effects synthesised from tones with sine, square, triangle, saw and noise waves, sweeps, vibrato and a low-pass filter (audio/synth).
- **particles:** GPU particle systems with the same results on the processor back end.
- **effects:** natural phenomena computed from recipes: stateless particles, ray-marched volumes, lightning, lava flows, aurora curtains, plants, galaxies and galaxy encounters; see [effects.md](effects.md).

### game framework
- **scripting:** Lua through tiny-lua, with engine types bound through reflection; scripts can be paused and resumed for cut scenes and tests.
- **user interface:** retained widgets with layout, styles, text with full Unicode shaping, and an immediate mode for tools.
- **save data:** versioned, reflection-based saving of any part of the world.

### tools
- **asset cooker:** imports glTF 2.0, PNG, JPEG, WAV and the engine's own formats, and cooks them into fast-loading packages.
- **editor:** a level and asset editor built on the engine itself, first on macOS.

## Rules

- C++20 only, plus the platform's own system frameworks; no third-party code.
- One build file per module; each module builds and tests on its own.
- Every public interface has unit tests before it is used by another module.
- Back ends never diverge: a feature lands on Metal, OpenGL and the processor together.
- A frame's time and a module's memory are measured in tests, against stated budgets.

## Testing

| Kind | What it checks |
|---|---|
| Unit tests | each module's interface, run by ctest |
| Picture tests | each back end against the processor reference, within stated tolerances |
| Program tests | samples started as real windowed programs and driven through the control socket: input, waits, screenshots, status |
| Budget tests | frame time and memory per module, at stated window sizes |
| Soak tests | long runs that must keep memory flat |

A change is accepted only when the whole set passes.

## Order of work

1. Core, platform and the control socket; a windowed example driven from the command line.
2. The device interface with Metal, OpenGL and processor back ends; picture tests.
3. The render graph, materials and lighting; the 2D renderer.
4. Scene, animation, audio and the asset cooker.
5. Ray tracing, the denoiser and the scaler.
6. Physics, navigation and scripting.
7. The editor.
