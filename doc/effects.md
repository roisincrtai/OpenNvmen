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
| `effects/stream.hpp` | `stream()`: a mesh unrolled into eight floats per triangle corner, for drawing from a GPU buffer |

## Determinism

Random numbers come from `random(seed, slot, cycle, channel)`, an integer hash that the shaders repeat bit for bit, so the processor and both GPU back ends pick the same values. Nothing reads the clock: every function takes the time as an argument.
