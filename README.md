<p align="center"><img src="doc/logo.svg" alt="Open Numen" width="560"></p>

# Open Numen

Open Numen is a general-purpose, open-source game engine for 2D and 3D games, written from scratch in C++20. Its aim is the scale and quality of the large commercial engines: physically based rendering, ray-traced light, large streamed worlds, skeletal animation, physics, spatial audio, scripting and tools, in one coherent codebase with no third-party dependencies.

The project is at its very beginning. This first version holds the build, the layout, the design, the core math, the control socket with its command-line tool, and a windowed example drawn with Metal or OpenGL. Everything else is planned in [doc/architecture.md](doc/architecture.md).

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
build/examples/hello/Release/hello --session demo --graphics opengl &
build/src/numen/tools/Release/numen --session demo status
build/src/numen/tools/Release/numen --session demo screenshot hello.png
build/src/numen/tools/Release/numen --session demo quit
```

The commands and answers are described in [doc/control.md](doc/control.md).

## License

MIT. See [LICENSE](LICENSE).
