# Effects

The effects module, `src/effects` (library `nvmen_effects`), computes natural phenomena from small recipes, so the samples store no pictures or meshes for them. Every piece is plain C++ that runs on the processor and packs into a few rows of `float4` constants; shaders that draw it on the GPU can repeat the same formulas, and the unit tests check the C++ side number by number. Swift imports the headers as `NvmenEffectsCore`.

## Pieces

| Header | Contents |
|---|---|
| `effects/particles.hpp` | `Emitter`: stateless particles. A particle's position, speed, size and colour are a closed-form function of its slot and the time, so any instant can be drawn without simulation and a paused frame is exact. Point, sphere, disc, box and line shapes; cones and rims; gravity, drag, wind and turbulence; one-shot bursts, timed windows, moving emitters, wrapped boxes that follow the camera for snow and rain; additive or lit alpha blending; `System`: particles with lasting GPU state, simulated each frame (see Particle systems below) |
| `effects/volume.hpp` | `Volume`: ellipsoid, plume and tower forms filled with 3D value noise; billowing, drift, swirl, lean, glow from below and lightning flashes; slab entry and transmittance for ray marching |
| `effects/lightning.hpp` | `bolt()`: a forked bolt by midpoint displacement with branches; `boltMesh()`; `strike()` and `flicker()` for a repeatable strike schedule |
| `effects/flow.hpp` | `downhill()`: a lava or water path that follows the slope of a heightfield with inertia and meander; `ribbon()`: a draped ribbon along it |
| `effects/aurora.hpp` | `Aurora`: curtains of light 95 to 330 km up that fold over themselves, green below, dim red above, violet at the foot where they are bright; `radiance()` adds the light of every soft sheet along a ray, stretch by stretch |
| `effects/plants.hpp` | `pine()`: a simple conifer with drooping tiers and snow; `tree()`: spruce, fir, Scots pine, birch, beech, larch, shrubs and dead trunks grown branch by branch from a seed, with `detail` for simpler ones far away and autumn colours; `scene.instances(levels:transforms:)` swaps them by distance, and Metal draws only the groups that each view and each shadow map can see |
| `effects/galaxy.hpp` | `Galaxy`: a density-wave spiral of stars on rotated elliptical orbits, with arms and dust lanes |
| `effects/meadow.hpp` | `Meadow`: rolling ground and grass blades that bend with sweeping gusts |
| `effects/collision.hpp` | `Encounter`: two galaxies with dark-matter halos; `trace()` follows their cores with dynamical friction until they merge; stars are test particles pulled by both, and gas bursts into new stars inside the other galaxy |
| `effects/merger.hpp` | `Merger`: two galaxies, each a Hernquist halo and bulge and a Miyamoto-Nagai disc, on a near-parabolic orbit with dynamical friction. It moves the cores and a sample of stars on the processor and hands the core path to the GPU in blocks (`nextBlock`), where a million and more test-particle stars are seeded, stepped and given their light. Every tenth step the sample's disc stars are binned on a polar grid in each disc's current plane; the noise-cleaned excess mass gives a softened self-gravity field (`selfGravity`, the active share of the disc) that both the sample and the GPU stars feel, so the discs answer a passage with their own tidal arms (`arms()`), where young stars light up. `disc()` gives a disc's current plane and how coherently it still turns; `dustDepth()` and `opticalDepth()` give the dust column from a star to the eye through both discs, which the drawing repeats per star so dust dims only what lies behind it; `grab()` holds a core on a spring and its stars follow; `stress()` measures the tidal pull |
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
| `offscreen` | draws into the feature's own targets after the scene's depth is copied, before `blended`; nothing reaches the picture | the same, through framebuffers |
| `blended` | drawn into the HDR picture over the finished scene, depth tested; a copy of the depth is bound for ray marching through volumes | the depth is blitted into a texture first |
| `post` | full-screen passes, each reading a copy of the HDR picture so far and the depth (heat haze, bloom) | the same, with blits |

Constant rows bind at buffer 3 (Metal) or uniform block `FeatureBlock0` (OpenGL), state at buffer 4 or the `state0` buffer texture, the scene depth at texture 5 or `featureDepth`, and the picture at texture 6 or `featureColour`. Metal compiles a feature's shaders in the background and draws it once they are ready; a screenshot waits for them, so pictures from the control socket always include every feature.

A step (`step(state, function:, bytes:, reads:, items:)`) sees the frame constants (buffer 1 or `FrameBlock`), the depth of the last frame (texture 5 or `featureDepth`) and up to three other states it only reads (buffers 5 to 7, or `state1` to `state3`). Each item writes only its own entry, so Metal stepping in place and OpenGL stepping into the second buffer agree. `items` runs the step over the first items only; the rest keep their values.

`target(name, format:, scale:)` keeps an offscreen picture by name (`r32Float` or `rgba16Float`, the picture's size times `scale`). `draw(pipeline, into:, clear:, ...)` draws into it in the `offscreen` slot, with no depth. Any draw can read up to four targets through `textures:`, at texture 7 onwards (Metal, vertex and fragment) or `featureTexture0` to `featureTexture3` (OpenGL). The `minimum` blend keeps the smaller value, for nearest depth splats.

## Caption

`Caption` (Swift, `NvmenEffects`) sets plain, solid text over the picture. `add(id, text:, font:, colour:, centre:)` prepares a line, `show(id, for: seconds)` fades it in and out, `hideAll()` takes everything away. Letters are drawn at the exact size of the window, so they stay sharp, and a soft shade behind them keeps them readable over bright skies. For words made of glowing dust, see `Lettering`.

## Lettering

`Lettering` (Swift, `NvmenEffects`) builds words, symbols and pictures out of glowing dust. `add(id, text:, font:, colour:, centre:)` or `add(id, size:, centre:) { size in ... }`, whose closure draws with AppKit, samples the drawing into points, one every `spacing` pixels of a 1406-pixel-high window; sizes and places are in window heights, from the middle of the picture. `show(id, for:)` gathers the points out of a turning cloud of embers into the drawing, and `hide(id)`, or the end of the time given, blows them away on a gust. `Style` sets how long each takes, the wind, the turning and the brightness. The points sit in one GPU buffer and their motion is a closed form of the time since `show`, so nothing is simulated. Set `exposure` to the scene's own, so the words keep their brightness while the scene fades.

### Roman capitals

`nvmen.effects.inscribe(text, recipe)` cuts text into stone: capitals in the manner of Roman inscriptions, with strokes that flare at their ends, small serifs and the two faces of a V-cut. It returns polygons with a light value each, so any renderer can fill them, and `romanised` turns modern spelling into theirs (V for U, I for J). In `Lettering`, `add(id, inscription:height:colour:centre:)` gathers such words out of embers. `logos/nvmen.svg` holds the engine's name in these letters, for use beside the logo.

## Flames and rain

`Flames` draws fires as camera-facing columns whose shape comes from rising noise: each `Flame` has a place, height, width, strength, seed and lean. `Rain` draws streaks of falling drops in a cylinder round `centre`, between `floor` and `top`; `strength` is the share of drops that fall, `hollow` an inner radius kept dry (rain seen from under a roof), `splash` the size of the droplets thrown up where a drop lands, and `ambient` the light they carry, which a lightning flash can raise.

On the water itself, `scene.water.rain` covers the surface in small rings, `rainHeavy` adds the wide rings of heavy drops, and `setImpact(index, place, age, strength)` sends out the waves of a single strike, up to sixteen at a time.

In `Lettering`, `Style.flame` sets words on fire: tongues of that height (in screen heights) rise from the letters and flicker.

`Lightning` follows a repeatable schedule; set `forced` to a bolt's index and brightness to strike on a cue instead.

## A falling galaxy

`Skyfall` draws a spiral galaxy of stars and glowing gas in the sky, behind everything else. It hangs `distance` away in `direction` and turns by `spin` about `normal`; `fall` (0 to 1) loosens its stars so they stream to the ground, `burst` is the time since it struck, `cloud` how much of it the clouds hide, and `meteors` the share of falling stones. Everything is closed form, so any moment can be shown directly.

Features in the `.sky` slot (night skies, auroras, `Skyfall`) are also drawn in the water's reflection.

An aurora is costly to draw. `NightSky.auroraScale` below 1 draws it into a smaller picture (0.25 is a sixteenth of the work) and blends that over the sky; it is then left out of the water's reflection.

`Atmosphere.tint` colours the sun, the sky and the light they give; a pale blue makes moonlight.

## Deep space

`DeepSpace` (Swift, `NvmenEffects`) draws the sky of space, with everything in it computed:

- `stars` sets the brightness of the stars; `band` and `bandStrength` place the band of the Milky Way.
- `light`, `lightColour` and `disc` are the sun that lights the scene, its colour and the brightness of its disc.
- `bodies` holds up to five `HeavenlyBody` values: `star`, `giant`, `moon`, `ocean`, `galaxy`, `cluster` and `hole`, each with a place, radius, two colours, axis, turn and rings (`ring` is the inner and outer radius).
- The nebula is a volume marched in `steps` steps at `resolution` times the picture's size, then blended over it. `density`, `scale`, `coverage`, `floor` and `thickness` shape it; `inner`, `outer` and `dust` colour it; up to six `glowing` stars light it from inside; `clearing` opens a space around the camera and `flash` (a place and a strength) lights it like lightning.
- `motes` specks of dust drift past the camera in a box of `moteBox` metres. Add the camera's motion to `travel` and they stream by.

`Thrusters` draws engine plumes (`plumes`) and signal lights (`beacons`).

## Particle systems

`Emitter` particles are closed-form and cost nothing to keep, but they cannot react to anything. A `System` keeps every particle in GPU state and steps it each frame, so particles can be born and die at any time, feel force fields, hit the scene and each other, and spawn other particles. The Swift feature is `ParticleSystems([system, ...])`; a program changes a system's emitter (`systems[i].source.origin`) as it likes and calls `burst(i, count)` for one-off bursts.

```swift
var sparks = ParticleSystem(Emitter())
sparks.capacity = 20000
sparks.rate = 3000
sparks.source.origin = nvmen.Vec3(x: 0, y: 1.2, z: 0)
sparks.source.speed = 9
sparks.source.lifetime = 1.4
sparks.sprite = .Spark
sparks.shutter = 1.0 / 60
var wall = nvmen.effects.Collider()
wall.kind = .Plane
wall.position = nvmen.Vec3(x: 0, y: 0, z: -2)
wall.normal = nvmen.Vec3(x: 0, y: 0, z: 1)
sparks.addCollider(wall)
sparks.response.bounce = 0.35
sparks.addColour(0, nvmen.Vec4(x: 9, y: 5, z: 1.5, w: 1))
sparks.addColour(1, nvmen.Vec4(x: 0.8, y: 0.1, z: 0, w: 0))
scene.features.append(ParticleSystems([sparks]))
```

### State and spawning

Each particle is sixteen floats: position and age, velocity and lifetime, rotation, spin, a seed and a size factor, and the frames of its last death and collision with two values the interactions use (density and the PBF multiplier for fluids, the depth of smoke toward the sun). A negative age marks a free slot.

Slots form a ring. `advance()` turns the system's rate (or the emitter's count over its lifetime) into a whole number of particles per frame, carrying the fraction to the next frame, and adds pending bursts; the new particles take the slots after the last frame's, so a system holds up to `capacity` particles and a full ring recycles its oldest. Each new particle is placed along the emitter's path during the frame and pre-aged by its share of the frame, so fast emitters leave smooth trails. The emitter's shape, cone, rim, speed, lifetime, sizes, colours, gravity, drag and wind all carry over from `Emitter`; its windows, wrapping and moving origin belong to the closed form only. Every random number is the same `random(seed, slot, cycle, channel)` hash as the closed form.

### Forces

Up to six `ForceField`s act besides gravity, drag toward the wind, and the emitter's turbulence (curl noise of strength `turbulence` at `turbulenceRate` cycles per metre):

| Kind | Acts as |
|---|---|
| `Attractor` | pull of `strength` / (r² + `scale`²)^(`falloff`/2) toward its position; negative strength repels |
| `Vortex` | swirl of `strength` around `axis` through its position, an inward pull of `scale` times that, and a lift of `rate` along the axis |
| `Noise` | curl-noise acceleration of `strength`, `scale` cycles per metre, drifting at `rate`; free of divergence, so it stirs without bunching |
| `Wind` | inside the box of half size `extent`, pulls velocity toward `axis` times `strength` at `scale` per second |
| `Drag` | slows particles by `strength` per second inside `radius` |

Fields with a finite `radius` fade out over its last fifth (boxes over a border `radius` wide). Particles are moved by semi-implicit Euler, which keeps orbits and bounces stable.

### Collisions

Up to eight `Collider`s (`Plane`, `Sphere`, `Box`, and `InsideSphere` and `InsideBox` that keep particles in), the emitter's floor height, a baked `DistanceGrid` (`bake()` of spheres, boxes, capsules, tori and cylinders, joined smoothly or carved), and, with `depthCollision`, the scene as the camera last saw it: the particle is projected into the previous frame's depth, and if it lies less than `depthThickness` behind the surface, the surface normal is rebuilt from the neighbouring depth pixels. `radius` keeps particles that far off every surface. The `Response` sets the share of speed kept off the surface (`bounce`), the share lost along it (`friction`), the chance to stay where it hit (`stick`), and whether it dies (`kill`).

### Look over life

Colour follows up to four keys (`addColour(time, rgba)`), size up to four (`addSize(time, size)`), both over the share of life lived; without keys the emitter's start and end colours and sizes apply. Particles start at a random angle within `rotation` and turn at `spin` (with `spinSpread`). The emitter's `stretch` stretches a particle along its velocity; `shutter` instead smears it over the distance it covers in that time, dimming it by the same amount, for motion-blurred sparks.

| Sprite | Look |
|---|---|
| `Round` | soft disc |
| `Smoke` | a turning puff of fractal noise with its own bumped normal |
| `Spark` | a hot white core in a coloured glow |
| `Droplet` | a little sphere that reflects the sky and the sun, with Fresnel |
| `Dust` | a soft gaussian mote |

Lit particles (`source.lit`) take the sun through a Henyey-Greenstein phase, sky light from above and below, and up to four `PointLight`s. With `shadow` above zero, smoke shades itself: each particle counts the particles in the eight grid cells toward the sun and dims by that depth. `soft` fades particles that come within that distance of the scene behind them. Alpha systems (`source.blend = .Alpha`) set `sorted` to be drawn from the farthest to the nearest.

### Time

A `ParticleSystems` feature follows the scene clock. Each frame steps by the time since the last, at most 1/20 s. A jump forward of more than a quarter of a second is stepped through from the current state in 1/20 s steps. The first frame, a jump back, or a jump forward by more than the warm span (the longest lifetime among the feature's systems, at most `warmLimit`, 12 s by default) clears every system and simulates it again over the warm span before the new time, so the same time always shows the same particles. Sorting and self-shadowing run only on the last of those steps. `inspect(system) { floats, step in }` hands back a copy of a system's particles from the GPU, sixteen floats each, with the step it was taken at, for tests and tools.

### Sub-emitters

A system whose `sub.trigger` is `Death` or `Collision` spawns only from its `sub.parent` (an earlier system of the same feature): each parent slot owns `perParent` child slots, which start where the parent died or hit, with `inherit` of its velocity, their cone around its direction when `align` is set.

### Interactions

All three use the same uniform hash grid, rebuilt each frame: a key per particle (its hashed cell and index), a bitonic sort of the keys, a table with each cell's first and last sorted key, and a sorted copy of the particles.

| `interaction` | Method |
|---|---|
| `Fluid` | position-based fluids (Macklin and Müller): particles are moved by the outside forces, then `iterations` passes each compute density and the constraint multiplier (poly6 and spiky kernels of radius `fluid.radius`, mass from a rest spacing of half the radius) and move every particle by the combined corrections, with artificial pressure against clumping, colliding as they go; velocity comes from the change in position, smoothed by XSPH viscosity |
| `Gravity` | direct summation over all pairs, with `softening`; forces are equal and opposite, so momentum is conserved exactly and semi-implicit Euler keeps the energy bounded |
| `Flock` | boids: separation inside `spacing`, alignment and cohesion within `radius`, a pull home outside `homeRadius`, and speeds held between `minSpeed` and `maxSpeed` |

### Fluid surface

A fluid with `fluid.surface` set is drawn as one liquid surface instead of particles, in screen space. In the `offscreen` slot each particle is splatted as a sphere of its size: the nearest distance into one target (the `minimum` blend) and the summed depth through the spheres into another (the thickness). The distance is smoothed by two passes of a separable bilateral blur, across and down, whose width follows the particle size on screen and which keeps edges between near and far water (`smoothing` scales it). In the `post` slot the surface normal is rebuilt from the smoothed distances, and the picture behind is bent by the normal times `refraction` and the thickness, dimmed by Beer-Lambert absorption (`absorption` per metre, per channel), with light scattered inside the water (`tint`), Schlick Fresnel reflection of the sky and a sharp sun highlight; scene geometry in front of the water hides it. Give the system a size near the fluid's rest spacing.

### Passes

| Pass | Kernel | Writes | Reads |
|---|---|---|---|
| spawn, age, forces, collisions | `fx_sys_update` | particles | parent, -, distance grid |
| grid keys, bitonic steps, cell table, sorted copy | `fx_sys_cellkeys`, `fx_sys_sort`, `fx_sys_cells`, `fx_sys_gather` | keys, keys, cells, sorted particles | particles; keys; sorted keys; particles and keys |
| fluid density, fluid correction (repeated), velocity | `fx_sys_lambda`, `fx_sys_delta`, `fx_sys_final` | sorted particles, other sorted copy, particles | cells; sorted copy, cells, grid; solved copy, cells, keys |
| gravity | `fx_sys_copy`, `fx_sys_gravity` | copy, particles | particles; copy |
| flocking | `fx_sys_flock` | particles | sorted copy, cells, grid |
| self-shadow | `fx_sys_shadow` | particles | cells |
| depth order | `fx_sys_depthkeys`, `fx_sys_sort` | draw keys | particles; draw keys |
| fluid surface | `fx_sys_splat_depth`, `fx_sys_splat_thickness`, `fx_sys_blur_across`, `fx_sys_blur_down`, `fx_sys_surface` | distance, thickness, smoothed, distance, picture | particles; particles; distance; smoothed; distance, thickness, picture, depth |

Every pass writes only its own items and reads others only from states it does not write, so the Metal kernels and the OpenGL transform-feedback steps compute the same thing. A bitonic sort of n keys takes log n (log n + 1) / 2 passes, so grid and depth sorting suit systems of tens of thousands; systems without interactions or sorting take one pass and run to millions.

`Simulation` runs the same passes on the processor in the same order with the same random numbers. The tests in `tests/effects/particles_tests.cpp` check it: spawn counts and ring recycling, deaths, falling and terminal speeds, orbits in an attractor, curl noise without divergence, every collider and response, a baked torus, depth collisions, sort order, self-shadowing, a settled tank of fluid at its rest density, energy and momentum under mutual gravity, and a flock that lines up.

