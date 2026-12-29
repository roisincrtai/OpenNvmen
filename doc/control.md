# Control

Every program built with Open Nvmen can be driven from outside while its window is shown. This is how the tests play and check a program, and how tools and scripts automate it.

## Focus

Every program has a Dock icon and shows its window at the normal level. Whoever starts it, the window comes to the front, becomes the key window and the program becomes the active app. The program draws one frame for each refresh of the display, and keeps drawing at that rate while it is behind other windows. Tests never rely on focus: input for a program will be sent through control commands, which the host delivers to the engine as key and mouse events.

## Sessions and sockets

- A program starts as a named session, `--session NAME`; the name is 1 to 40 letters, digits, `-`, `_` or `.`. The default is `default`.
- A program always shows its window: it comes to the front at the normal level and becomes the active app. Input for tests comes through control commands.
- The program listens on a Unix domain socket at `$TMPDIR/open-nvmen-UID/NAME.sock`. The folder and the socket can be opened only by the user who started the program.
- Two programs cannot share a session. A socket file left by a program that ended is replaced.

## Requests and answers

- A request is one line of text: a command and its arguments, separated by spaces. An argument with spaces, quotes or backslashes is written in double quotes, with `\"` and `\\` inside.
- The answer is one line of JSON. It begins `{"ok":true` when the command succeeded, or is `{"ok":false,"error":"..."}`.
- Commands are carried out on the program's main thread between frames, so an answer always describes a whole frame.
- A program that does not answer within 10 seconds gives the error `the program gave no answer in time`.

## Commands every program answers

| Command | Answer |
|---|---|
| `ping` | `{"ok":true}` |
| `status` | engine, version, session, title, graphics (`metal` or `opengl`), frames drawn, seconds running, window size in points, picture size in pixels, scale, whether the window is visible, whether the program is the `active` app and its window the `key` window, the window `level` (0, the normal level), the stage (`picture`, `scene` or `canvas`), the frame rate `fps`, the display's `refresh_hz`, whether the frame rate `overlay` is shown, and frame timings: `frame_ms` (time between frames), `cpu_ms` (time to prepare and submit a frame) and `gpu_ms` (time the GPU spends on a frame), each averaged over the last 60 frames. A scene also reports its `time`, whether it is `paused`, and its `meshes` and `triangles`; a canvas reports its `time`, whether it is `paused`, its fixed-step `ticks`, and its `layers` and `sprites` |
| `pixel X Y` | `rgba` of the pixel at X, Y, counted in pixels from the top left |
| `screenshot PATH` | writes the picture as a PNG file at its full pixel size; answers the path and size |
| `resize WIDTH HEIGHT` | sets the window's content size in points |
| `fullscreen [on \| off]` | enters or leaves full screen; without a word, says whether the window is in full screen and whether its button allows it |
| `key` | answers the keys and gamepad buttons held down, by name |
| `key down NAME...` | holds keys down, as if pressed, without any real key event; names are those `key names` lists, such as `left`, `right`, `up`, `down`, `space`, `shift`, `z`, `x` or `a` |
| `key up NAME...` | lets keys go |
| `key release` | lets every held key go |
| `key names` | lists every key name |
| `mouse` | answers the pointer's `position` in points from the top-left of the picture, its `ndc` (-1 to 1, y up), the `buttons` held, and any running `drag` with its start and total movement |
| `mouse move X Y` | moves the pointer, as a real mouse would; with a button held this drags |
| `mouse down X Y [left\|right\|middle]`, `mouse up X Y [BUTTON]` | presses or lets go of a button at a point |
| `mouse drag X0 Y0 X1 Y1 [MS] [BUTTON]` | presses at the first point, moves to the second over MS milliseconds (200 when left out) at 60 steps a second, and lets go; the answer comes at once and `scripted` stays true until the drag ends; while it runs, the real pointer is ignored |
| `mouse scroll DX DY` | scrolls by points; vertical scrolling also zooms |
| `mouse zoom FACTOR` | pinches by a factor, above 1 to zoom in |
| `overlay` | answers whether the frame rate overlay is shown |
| `overlay on` or `off` | shows or hides the small label in the window's top-left corner with the frame rate, frame time and GPU time; it is on when a program starts, and it is never part of a screenshot or a pixel |
| `quit` | answers, then ends the program |

## Commands every scene answers

A program that shows a 3D scene plays it in real time: every frame the scene's update runs, the sun and camera follow their paths, and the whole picture is simulated and drawn again. These commands look into it and steer it. Everything a scene shows depends only on its time, so a paused scene draws the same picture on every back end.

| Command | Answer |
|---|---|
| `pause` | stops scene time; answers `time` and `paused` |
| `resume` | lets scene time run again |
| `time` | answers the scene time in seconds and whether it is paused |
| `time SECONDS` | sets the scene time; with `pause` this picks one instant to look at |
| `step SECONDS` | moves time on by SECONDS, between 0 and 600, while paused or running |
| `camera` | answers the camera's `position`, `target`, vertical `fov` in degrees, and whether it follows its `path` |
| `camera X Y Z TARGET_X TARGET_Y TARGET_Z [FOV]` | places the camera, in metres and degrees, and stops it following its path |
| `camera path` | lets the camera follow its path again |
| `sun` | answers the sun's `azimuth` and `elevation` in degrees, its `direction`, and whether it follows its `path` |
| `sun AZIMUTH ELEVATION` | places the sun and stops it following its path (its day cycle) |
| `sun path` | lets the sun follow its path again |
| `features` | answers the scene's GPU features by kind (`Lava`, `Particles`, `Volumes`, ...), whether each is drawn, `ready` once its shaders have built or failed, and `failed`, the kernels and vertex-fragment programs that did not build (`library` when the whole Metal library failed) |
| `features NAME on`, `features NAME off`, `features all off` | draws or leaves out one kind of feature, or all of them |

A program that shows a picture answers these with an error.

## Commands every canvas answers

A program that shows a 2D canvas runs its game or animation in fixed steps of 1/120 second, so the same keys over the same steps always give the same picture.

| Command | Answer |
|---|---|
| `pause` | stops the canvas; answers `time`, `paused` and `ticks` |
| `resume` | lets the canvas run again |
| `time` | answers the canvas time, whether it is paused and its ticks; a canvas cannot jump to a time, since its state depends on everything before |
| `step SECONDS` | runs the canvas on by SECONDS, between 0 and 600, in fixed steps, while paused or running |

A canvas answers `camera` and `sun` with an error. A program adds its own commands with `Host.handle(name) { arguments in ... }`.

## Light commands

The palace and pharaoh samples draw a light-traced stage (`stage` is `light`, see [light.md](light.md)) and answer these commands. Every answer carries `mode`, `samples` per frame, `time`, `paused`, `denoise`, `accumulated` samples, `triangles`, `light_ms` (the time to encode or render a frame on the processor side), `fps` (frames drawn per second, averaged) and `hardware` (whether Metal hardware ray tracing is in use).

| Command | Answer |
|---|---|
| `light` or `light status` | the fields above |
| `light mode raster`, `hybrid` or `path` | picks how light is drawn; hybrid when the program starts |
| `light samples N` | samples per pixel per frame, 1 to 64 |
| `light denoise on` or `off` | turns the denoiser on or off |
| `light hardware on` or `off` | uses Metal's hardware ray tracing, or the tree walk that the other back ends use |
| `pause` and `resume` | stop and start the scene clock; a paused picture keeps adding path samples |
| `time` or `time SECONDS` | answers or sets the scene clock; the camera walk, the sun and everything that moves follow it |

An unknown mode, a sample count outside 1 to 64, and a negative time are errors.

Every other scene answers `light` too, for the traced passes of its scene renderer (see [light.md](light.md)). Every answer carries `mode`, `shadows`, `reflections`, `ao`, `gi`, `samples`, `denoise` and `hardware`.

| Command | Answer |
|---|---|
| `light` or `light status` | the fields above |
| `light mode raster` | turns every traced pass and the path-traced picture off |
| `light mode hybrid` | draws the raster frame with the traced passes that are on, or all four when none is |
| `light mode path` | draws a path-traced picture of the scene |
| `light shadows`, `reflections`, `ao` or `gi` `on` or `off` | turns one traced pass on or off |
| `light samples N` | path samples per pixel per frame, 1 to 64 |
| `light denoise on` or `off` | turns the denoiser on or off |
| `light hardware on` or `off` | uses Metal's hardware ray tracing, or the tree walk |

## Options every program takes

| Option | Meaning |
|---|---|
| `--session NAME` | the session name, `default` when left out |
| `--graphics metal` or `opengl` | the back end, Metal when left out |
| `--size WIDTHxHEIGHT` | the window's content size in points, 960x540 when left out |
| `--resolution points` or `retina` | one pixel per point, or the display's full pixel density; when left out, pictures, scenes and canvases draw at full density and light-traced stages one pixel per point |
| `--render-scale full` or `adaptive` | a scene renders at the drawable's full size (the default), or lets the render size shrink to six tenths when the GPU needs more than 80% of a frame; screenshots are always full size |

## Audio commands

A program that plays sound through `nvmen::audio::Engine` answers `audio` by handing its arguments to `Engine::answer` (see [audio.md](audio.md)). Buses are `master`, `music`, `effects`, `voice` and `ambience`.

| Command | Answer |
|---|---|
| `audio status` | `device` (`audiotoolbox` or `anull`), `endpoint` (the output's name), `running`, `silent` and `output` (0 when silent, else 1), `rate`, `channels`, `buffer` in frames, `latency` in seconds, `played` frames and `underruns` of the device; the mixer's `frames`, `voices`, `fading`, `maxVoices`, `started`, `stolen`, `rejected`, `music` (decks playing) and `load` (its share of real time); `buses`, each with `volume`, `muted`, `duck`, and `peak`, `rms` and `hold` as `[left,right]`; `reverb` with `size`, `decay` and `wet`; `sounds`, the names loaded |
| `audio play NAME [BUS] [VOLUME]` | plays a loaded sound, on `effects` unless a bus is named; answers its `voice` id and the mixer frame `at` which it was asked |
| `audio stop VOICE` or `audio stop all` | fades a voice, or every voice, out in 20 ms |
| `audio volume BUS VALUE` | sets a bus's volume, ramped over 20 ms |
| `audio mute BUS on` or `off` | mutes or unmutes a bus |
| `audio music NAME [FADE]` | starts loaded music, crossfading from what plays over FADE seconds (1 unless given) |
| `audio sounds` | the names of the loaded `sounds` and `music` |

A missing sound or bus, or a word where a number belongs, is an error. The soundscape example also answers `scene`: the drone's `emitter` position, its `angle`, `occlusion`, the number of `chimes` and its `voice` id.

## Mouse in programs

`host.mouse` is a `Mouse`. It answers `position` (points from the top-left), `ndc`, `buttons`, `inside` and the current `drag` (`button`, `start`, `current`, `delta` since the last move, `total`), and calls `onMove`, `onDown`, `onUp`, `onDragStart`, `onDrag`, `onDragEnd`, `onScroll` and `onZoom`. A press becomes a drag once the pointer moves three points. `mouse.ray(scene)` is the ray from the scene's camera through the pointer, for picking in 3D; `mouse.point(on: layer)` is the pointer in a canvas layer's own coordinates. Real events and the `mouse` commands go through the same path, so a test drives a program exactly as a hand would.

## The nvmen tool

```
nvmen [--session NAME] COMMAND [ARGUMENT...]
nvmen sessions
```

It prints the answer. Its exit status is 0 when the answer is ok, 1 when the answer is an error, 2 when no program runs as the session, and 3 when the program gave no answer. `nvmen sessions` lists the sessions that answer.

## Recording

`nvmen record start [PATH]` films the window to an MP4 (HEVC picture at the window's own pixels, AAC sound), `nvmen record stop` finishes the file, and `nvmen record` reports its path, length and dropped frames. A program started with `--record PATH` films from the start, and `--record off` keeps a program that records by itself from doing so. Film is written in fragments of five seconds, so a program that ends early leaves a playable file.
