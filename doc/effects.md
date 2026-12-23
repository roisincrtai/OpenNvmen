# Effects

The effects module, `src/numen/effects` (library `numen_effects`), computes natural phenomena from small recipes, so the examples store no pictures or meshes for them. Every piece is plain C++ that runs on the processor and packs into a few rows of `float4` constants; shaders that draw it on the GPU can repeat the same formulas, and the unit tests check the C++ side number by number. Swift imports the headers as `NumenEffectsCore`.

## Pieces

| Header | Contents |
|---|---|
| `effects/particles.hpp` | `Emitter`: stateless particles. A particle's position, speed, size and colour are a closed-form function of its slot and the time, so any instant can be drawn without simulation and a paused frame is exact. Point, sphere, disc, box and line shapes; cones and rims; gravity, drag, wind and turbulence; one-shot bursts, timed windows, moving emitters, wrapped boxes that follow the camera for snow and rain; additive or lit alpha blending |
| `effects/volume.hpp` | `Volume`: ellipsoid, plume and tower forms filled with 3D value noise; billowing, drift, swirl, lean, glow from below and lightning flashes; slab entry and transmittance for ray marching |
| `effects/lightning.hpp` | `bolt()`: a forked bolt by midpoint displacement with branches; `boltMesh()`; `strike()` and `flicker()` for a repeatable strike schedule |
| `effects/flow.hpp` | `downhill()`: a lava or water path that follows the slope of a heightfield with inertia and meander; `ribbon()`: a draped ribbon along it |
| `effects/aurora.hpp` | `Aurora`: folding curtains of light; `radiance()` finds the crossings of a ray with every curtain sheet |
| `effects/plants.hpp` | `pine()`: a conifer with drooping tiers and snow |
| `effects/galaxy.hpp` | `Galaxy`: a density-wave spiral of stars on rotated elliptical orbits, with arms and dust lanes |
| `effects/meadow.hpp` | `Meadow`: rolling ground and grass blades that bend with sweeping gusts |
| `effects/collision.hpp` | `Encounter`: two galaxies with dark-matter halos; `trace()` follows their cores with dynamical friction until they merge; stars are test particles pulled by both, and gas bursts into new stars inside the other galaxy |
| `effects/merger.hpp` | `Merger`: two galaxies, each a Hernquist halo and bulge and a Miyamoto-Nagai disc, on a near-parabolic orbit with dynamical friction; it moves the cores and a sample of stars on the processor and hands the core path to the GPU in blocks (`nextBlock`), where a million and more test-particle stars are seeded, stepped and given their light (old and young stars, gas knots, dust lanes on the arms); `grab()` holds a core on a spring and its stars follow; `stress()` measures the tidal pull |
| `effects/stream.hpp` | `stream()`: a mesh unrolled into eight floats per triangle corner, for drawing from a GPU buffer |

## Determinism

Random numbers come from `random(seed, slot, cycle, channel)`, an integer hash that the shaders repeat bit for bit, so the processor and both GPU back ends pick the same values. Nothing reads the clock: every function takes the time as an argument.

## Drawing on the GPU

The host draws effects through features. A `Feature` names the slots it takes part in (`compute`, `sky`, `opaque`, `offscreen`, `blended`, `post`), carries its Metal and GLSL sources, and in `encode` asks its `FeatureContext` for constant rows (`bytes`), lasting per-item state (`state`), pipelines and draws, and compute steps over its state (`step`). A program appends features to `scene.features`.

| Slot | Metal | OpenGL 4.1 |
|---|---|---|
| `compute` | compute kernels over a shared buffer, one thread per item | a vertex shader per item reads the state as a buffer texture and writes the next state by transform feedback into a second buffer; the two swap |
| `sky` | drawn after the sky, before the meshes, in the same pass | the same |
| `opaque` | drawn after the meshes, with depth test and write | the same |
| `blended` | drawn into the HDR picture over the finished scene, depth tested; a copy of the depth is bound for ray marching through volumes | the depth is blitted into a texture first |
| `offscreen` | draws into the feature's own targets after the scene's depth is copied, before `blended`; nothing reaches the picture | the same, through framebuffers |
| `post` | full-screen passes, each reading a copy of the HDR picture so far and the depth (heat haze, bloom) | the same, with blits |

Constant rows bind at buffer 3 (Metal) or uniform block `FeatureBlock0` (OpenGL), state at buffer 4 or the `state0` buffer texture, the scene depth at texture 5 or `featureDepth`, and the picture at texture 6 or `featureColour`. Metal compiles a feature's shaders in the background and draws it once they are ready; a screenshot waits for them, so pictures from the control socket always include every feature.

A step (`step(state, function:, bytes:, reads:, items:)`) sees the frame constants (buffer 1 or `FrameBlock`), the depth of the last frame (texture 5 or `featureDepth`) and up to three other states it only reads (buffers 5 to 7, or `state1` to `state3`). Each item writes only its own entry, so Metal stepping in place and OpenGL stepping into the second buffer agree. `items` runs the step over the first items only; the rest keep their values.

`target(name, format:, scale:)` keeps an offscreen picture by name (`r32Float` or `rgba16Float`, the picture's size times `scale`). `draw(pipeline, into:, clear:, ...)` draws into it in the `offscreen` slot, with no depth. Any draw can read up to four targets through `textures:`, at texture 7 onwards (Metal, vertex and fragment) or `featureTexture0` to `featureTexture3` (OpenGL). The `minimum` blend keeps the smaller value, for nearest depth splats.
