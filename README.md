<p align="center"><img src="doc/logo.svg" alt="Open Numen" width="560"></p>

# Open Numen

Open Numen is a general-purpose, open-source game engine for 2D and 3D games, written from scratch in C++20. Its aim is the scale and quality of the large commercial engines: physically based rendering, ray-traced light, large streamed worlds, skeletal animation, physics, spatial audio, scripting and tools, in one coherent codebase with no third-party dependencies.

The project is at its very beginning. This first version holds the build, the layout, the design, the core math, the control socket with its command-line tool, and a windowed example drawn with Metal or OpenGL. Everything else is planned in [doc/architecture.md](doc/architecture.md).

## Gallery

Every picture is a `numen screenshot` of a running example at 1280x720 points, Metal on the left and OpenGL on the right. A scene was paused at the same instant on both, so the two back ends show the same picture. The scenes are live: every frame is simulated and drawn again.

| Example | Metal | OpenGL |
|---|---|---|
| **ocean**: wind waves at many scales with foam that builds and fades, sun glitter, buoys riding the waves and rippling the water, drifting clouds, a moving sun | <img src="doc/screenshots/ocean-metal.png" width="400"> | <img src="doc/screenshots/ocean-opengl-small.png" width="400"> |
| **mountains**: snow peaks in a 22 km range under a day's sun, drifting clouds with moving shadows, haze, a slow flight through the valleys | <img src="doc/screenshots/mountains-metal.png" width="400"> | <img src="doc/screenshots/mountains-opengl-small.png" width="400"> |
| **lake**: a mountain lake mirroring its peaks and clouds, with ripples, wind gusts, rain showers ringing the water and a drifting boat | <img src="doc/screenshots/lake-metal.png" width="400"> | <img src="doc/screenshots/lake-opengl-small.png" width="400"> |
| **platformer**: Sorrel the fox explorer runs, jumps and stomps through a dusk forest and a crystal cave, collecting glowing seeds past rolling beetles, hopping slimes, crates, springs and moving platforms; every sprite, tile and sound is computed, and nothing is stored | <img src="doc/screenshots/platformer-metal.png" width="400"> | <img src="doc/screenshots/platformer-opengl.png" width="400"> |
| **soundscape**: spatial audio | <img src="doc/screenshots/soundscape-metal.png" width="400"> | <img src="doc/screenshots/soundscape-opengl.png" width="400"> |
| **hello**: a 2D picture | <img src="doc/screenshots/hello-metal.png" width="400"> | <img src="doc/screenshots/hello-opengl.png" width="400"> |

Live frame rate while playing at 1280x720, measured through `numen status` on an Apple silicon Mac:

| Example | Metal | OpenGL |
|---|---|---|
| ocean | 60 fps (GPU 8.9 ms a frame) | 60 fps (GPU 10.0 ms) |
| mountains | 60 fps (GPU 11.8 ms) | 56 to 60 fps (GPU 13.2 ms) |
| platformer | 60 fps (GPU 0.5 ms) | 60 fps (GPU 8.7 ms) |

## Principles

- **One engine for 2D and 3D.** Sprites, tile maps and 2D light share the renderer, scene and tools with full 3D.
- **Several graphics back ends behind one interface.** Metal and OpenGL first, both complete and general purpose, with a processor back end as the exact reference that every picture test compares against.
- **Light first.** Rasterized physically based shading, hybrid ray-traced shadows, reflections and transparency, and a full path tracer with a denoiser, on every back end.
- **Tested in full.** Every module has unit tests; every back end must match the reference picture; every example runs as a real windowed program driven from the command line through a local socket, so a whole game can be played and checked by a script.
- **Nothing borrowed.** Standard C++20, the platform's own system frameworks, and code written for this project. No third-party packages.

## Layout

```
CMakeLists.txt    build definition (standalone or add_subdirectory)
src/numen/        the engine, one folder per module
tests/            unit, picture and program tests
examples/         small programs that show and test the engine
doc/              design, guides and the logo
```

## Building

```
cmake --preset default
cmake --build --preset default
ctest --preset default
```

Open Numen builds with CMake alone: no other build tool is used. It requires CMake 3.25 and a C++20 compiler; on macOS also Xcode with Swift 5.9 or later. macOS is the first platform; Windows and Linux follow the same interfaces.

The tests open real windows: each example is started, driven and checked through its control socket.

## Driving a program from the command line

Every program built with Open Numen listens on a local socket named by its session. The `numen` tool talks to it:

```
build/unsigned/Hello.app/Contents/MacOS/Hello --session demo --graphics opengl &
build/unsigned/numen --session demo status
build/unsigned/numen --session demo screenshot hello.png
build/unsigned/numen --session demo quit
```

The commands and answers are described in [doc/control.md](doc/control.md).

## License

MIT. See [LICENSE](LICENSE).
