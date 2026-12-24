# Light

The light module traces rays. `numen_light` in `src/light` builds the acceleration structures, packs a scene for the GPU, and holds the processor tracer, the reference that every GPU picture is checked against. `NumenLight` adds the Metal and OpenGL back ends. The same shading code runs on all three: it is written once in the `.shade` files and compiled as C++, as Metal Shading Language, and as GLSL 4.1.

## Worlds

A `World` holds materials, meshes and instances of meshes, a sun, a sky, point lights, a camera and the render settings.

- `addMaterial`, `addMesh` and `addInstance(mesh, transform)` build it. `setTransform`, `setVisible`, `setMaterial` and `updateMesh(mesh, positions, normals)` change it from frame to frame.
- `commit()` brings the acceleration structures and the packed buffers up to date. Only what changed is rebuilt or refitted: a moved instance rebuilds the top-level tree, a deformed mesh refits its own tree, and a new mesh builds one.
- `advance()` moves on to the next frame. It keeps the progressive sum while nothing has changed and starts it again when anything has.
- A material has a colour, roughness, metallic, specular level, emission, transmission with an index of refraction, and a caustics flag for water and glass that light may pass through.
- `Settings` picks the `mode` (`Raster`, `Hybrid` or `Path`), the picture size, samples per frame, bounces, the depth where Russian roulette starts, exposure, seed, and whether to denoise.

## Acceleration structures

Each mesh has its own bottom-level tree, and the instances share one top-level tree. Both use the same 32-byte node layout: bounds, then either a child index or a first primitive and a count.

- **Build.** Binned surface-area heuristic with 16 bins on the axis of greatest centroid extent. Large nodes are split in parallel on the core job system. A node of 4 or fewer primitives becomes a leaf, and up to 16 stay in one leaf when no split is cheaper.
- **Refit.** A deformed mesh keeps its topology and refits bounds from the leaves up, in a fraction of the build time.
- **Packing.** Nodes, triangles, normals, instances, materials and lights are packed into flat arrays of four floats. They go into GPU buffers on Metal and 4096-wide RGBA32F textures on OpenGL, read with `texelFetch`. Every array has a version, so a frame uploads only what changed.

## Tracing

- **Tree walk.** A loop with a short fixed stack walks the top tree, moves the ray into the instance's space, and walks the bottom tree. Ray-box tests use the slab method with precomputed inverse directions, and the nearer child is visited first. Ray-triangle tests are watertight. Each triangle is moved into the ray's frame (the ray's longest axis becomes depth and the other two are sheared out), and the three edge functions are taken in 2D. An edge function within rounding of zero counts as zero, and zero counts as inside. So a ray through an edge or a corner shared by triangles always hits at least one of them. Box exits are widened by a few units of rounding, so such a ray also reaches the leaf.
- **Metal hardware ray tracing.** On a GPU that supports it, the same instances become a Metal instance acceleration structure over primitive acceleration structures, and `intersect` replaces the tree walk. The tests check that both return the same hits, apart from rays that graze an edge shared by two triangles.
- **Masks.** Each instance is marked solid or clear (transmissive). Shadow rays first ask whether any solid surface is in the way, then walk through the clear ones to tint the light. On Metal the mask is part of the instance; the tree walk checks it.
- **Processor.** `closestHit`, `anyHit` and `traceRays` run the same walk on the processor, spread over every core.

## Shading

- **Path tracing.** A GGX microfacet specular lobe with visible-normal sampling and a Lambertian diffuse lobe. The lobe is chosen by Fresnel weight. Next-event estimation samples the sun's cone, point lights and emissive triangles, and multiple importance sampling with the power heuristic combines it with the BSDF sample. Smooth dielectrics refract and reflect by Fresnel. Russian roulette starts at the third bounce. Samples come from a Sobol sequence scrambled per pixel with Owen scrambling. Frames add up into a progressive sum while the picture is still.
- **Raster.** Every pixel is shaded from the first hit with the sun, the point lights and a sky ambient term. The sun is shadowed by a 2048x2048 map seen from the sun around the camera, filtered over 3x3 texels; the processor traces a shadow ray instead. Sky ambient and sky reflection are scaled by each vertex's openness, the share of cosine rays from it that reach the sky past solid geometry. `bakeOpenness(world)` measures it once on the processor, over up to four instances of each mesh, so rooms and halls lose the sky's fill light. Point lights are not shadowed.
- **Hybrid.** The first hit is shaded with traced shadows from the sun, the point lights and the emissive surfaces. Clear surfaces show a traced reflection and refraction. Opaque surfaces get one secondary ray from the GGX lobe or a cosine bounce, chosen by the specular weight, which gives one bounce of reflected and indirect light. Secondary rays are cast in two-row bands that take turns from frame to frame, so the GPU's SIMD groups stay coherent. The denoiser fills in the rows that were skipped.
- **Sky.** A gradient from horizon to zenith with a ground colour, an optional glow around the sun, and optional procedural clouds from four octaves of value noise.

## Denoiser

Hybrid frames, and path frames until `denoiseUntil` samples, go through a spatiotemporal variance-guided filter:

1. **Guides.** Position, normal, motion and the surface's albedo come from the first hit, and lighting is divided by albedo.
2. **Temporal pass.** The previous frame is reprojected through the previous view-projection. A sample is rejected when its position or normal disagrees. Colour and its first two moments are blended with an exponential average whose weight grows with the sample's history length.
3. **Variance.** Per-pixel variance comes from the moments. While the history is short, a 7x7 spatial estimate stands in.
4. **À-trous.** Five passes of a 3x3 B-spline kernel at spacings 1, 2, 4, 8 and 16, weighted by depth, normal (to the power 128) and luminance against the filtered variance.
5. **Remodulation.** The result is multiplied by albedo again.

Working textures are half-float on both GPUs.

## Back ends

| | Processor | Metal | OpenGL 4.1 |
|---|---|---|---|
| Tracing | tree walk on every core | hardware ray tracing, or the tree walk | tree walk in a fragment shader |
| Passes | C++ | compute kernels | full-screen fragment passes into float textures |
| Frame loop | blocking | encodes into the host's command buffer; per-frame buffers rotate through three slots | draws into the host's context |

`MetalLight.encode(world, commands:)` and `present(into:commands:)` add a frame to a command buffer without waiting. `OpenGLLight.render(world)` and `present(framebuffer:width:height:)` do the same on the current context. `LightShow` wraps a showcase world with the `light`, `pause`, `resume` and `time` commands for the samples.

## Tracing any scene

A host `Scene` can be traced too. `scene.tracing` (a `Tracing`) turns on `shadows`, `reflections`, `ao` (ambient occlusion) and `gi` (one bounce of indirect light) inside the raster frame, or `path` for a path-traced picture of the whole scene. `samples`, `denoise`, `hardware` and `occlusionRadius` (metres) tune it. All of it is off until a program or the `light` command turns it on.

- **Mirror.** `light::Mirror` copies the scene into a `World` each frame. A mesh is copied again only when its revision or its look changes; otherwise only its transform moves, so a moved mesh refits or rebuilds just the trees it needs. Vertex albedo, the look's tint, the albedo map at a coarse level, terrain colours from the terrain palette, roughness and metalness all become per-vertex colours and a small set of shared materials. Emissive looks become emitting materials. Water becomes a clear surface that shadow rays pass through and that is left out of the guides, since the scene renderer draws it itself. Meshes that cast no shadow and blended looks stay out. The sun, the sky colours of the daylight model and the scene's point, spot and area lights come across with the same units as the raster lights.
- **Passes.** The traced passes run at half the picture size on Metal and a quarter on OpenGL. The tracer draws its own guides (position, normal, material, motion) from the mirror, then one kernel traces, for each pixel:
  - **sun shadow**, a ray into a cone around the sun, so shadows soften with distance from the caster;
  - **local light shadow**, one ray to a point on one light. The light is picked from up to 64 candidates in proportion to its unshadowed light at the pixel, and the visibility of the picked light stands for the visibility of all of them;
  - **ambient occlusion**, a cosine ray out to `occlusionRadius`;
  - **indirect light**, a cosine ray whose hit is lit by the sun, one local light and the irradiance cache, and whose miss samples the scene's environment cube;
  - **reflection**, a ray from the GGX lobe on surfaces smoother than the roughness cutoff (0.6), with a weight that fades in below it.
- **Rays taking turns.** Occlusion, indirect and reflection rays can be traced at every other pixel, in a checkerboard that alternates each frame, or at one pixel of each 2 x 2 block, in turn over four frames. A fill pass then gives each skipped pixel the mean of its traced neighbours, weighted by depth and normal, and the denoiser's history gathers the turns over time. Scene tracing uses every other pixel for all three on Metal. On OpenGL it uses one pixel in four for occlusion and indirect light and every other pixel for reflections. Shadow rays are traced at every pixel.
- **Irradiance cache.** A 16 x 8 x 16 grid of probes follows the camera and holds first-order spherical harmonics. A probe traces 32 rays and blends them in with a hysteresis of 0.97 a frame. Scene tracing updates each probe every 4th frame on Metal and every 8th on OpenGL, taking turns, with the hysteresis raised to that power. A probe that is new to its cell is updated at once. Its spacing comes from the size of the scene. Probes inside geometry lose weight, and a hit far from any valid probe falls back to the sky. This gives indirect light more than one bounce.
- **Denoising and resolve.** Each signal goes through the temporal, variance and à-trous passes of the denoiser, with no albedo to divide out. A full-size guide is drawn from the mirror, and a joint bilateral upsample by depth and normal brings the three results to the picture size: `shade` (sun visibility, local light visibility, occlusion), `indirect` (premultiplied by the scene's ambient scale) and `reflection` (colour, weight).
- **Path mode.** The mirror is traced with the path tracer at the picture size, with progressive sums while nothing moves, and the linear picture goes into the scene's HDR target before tone mapping. Its sky is the daylight gradient, not the atmosphere cube.
- **Timing.** The traced work comes in named stages: `trace.gbuffer` (the low guides), `trace.probes`, `trace.rays`, `trace.denoise`, `trace.resolve` (full guide and upsample), and `trace.path` in path mode. On Metal, `MetalSceneTrace.timeRender` and `timeCompute` are handed every render and compute pass descriptor with its stage name before the pass is encoded, so a pass clock can attach its counters. On OpenGL, `OpenGLSceneTrace.mark` is called with the stage name at the end of each stage. The renderer feeds these to its pass clock, so the stages show in `gpu_passes_ms`.

`MetalSceneTrace.encode(scene, commands:, width:, height:, environment:)` and `OpenGLSceneTrace.render(scene, width:, height:, environment:)` return a `TracedFrame` with the three textures and the flags that are on, or nothing when no pass is on. `path` draws the path-traced picture. Both live in `NumenHost`; the scene renderer calls them and mixes the results into its lighting.

## Samples

- **Palace** (`samples/palace`) is a Roman atrium. It has fluted Corinthian columns with acanthus capitals and a rippling impluvium under an opening in the roof. Fresco walls are painted cell by cell, and the floor is marble. Bronze braziers flicker, arched doorways look out onto cypresses, and the sun crosses the sky while the camera walks.
- **Pharaoh** (`samples/pharaoh`) opens outside in late-afternoon light. Tapering pylons carry relief friezes and cornices, with a painted portico between seated and standing colossi and obelisks. Palms sway, robed figures walk, fallen blocks lie in the sand, and hazy mountains sit under soft clouds. The camera then climbs the stair into a hypostyle hall with papyrus-bundle columns and painted capitals and walls. Inside are a star ceiling and a polished floor. Lotus pools lie either side of the nave, and a gilded throne stands on a lapis dais. Lamps and braziers flicker, dust motes drift, and roof slits and clerestory grilles let in shafts of sun that sweep as the sun moves.

Every surface, carving, painting and moving part of both is computed when the program starts. Neither stores any mesh or picture file.

## Tests

- `numen.light.bvh`, `numen.light.sampling` and `numen.light.render` are unit tests. They cover build quality and validity, refit, the parallel build, the Sobol and Owen sampler, BSDF energy and sampling, the tracer against brute force, and processor throughput.
- `numen.light.tracing` checks the traced passes on the processor: sun and lamp shadows and their softening, the pick among lamps, occlusion beside a wall, colour bleeding from a red wall, reflection weights and colours, rays from inside closed meshes and onto a floor through every shared edge and corner (none may miss), and the mirror of a scene (tints, materials, water, transforms, lights and meshes that are gone).
- `numen.light.metal` and `numen.light.opengl` check each GPU back end against the processor offscreen. They compare closest and any hits for random rays, the Cornell box with the same samples and after convergence, raster and hybrid, the denoiser, and the palace and pharaoh in every mode. They also measure rays per second and frame times.
- `numen.sample.palace.*` and `numen.sample.pharaoh.*` start each example with its window shown and drive it through `numen`. They check that the window is shown, the frame budget per mode, what the pictures show, that no mode is blown out (under 3% near-white pixels and a mean brightness inside each view's band), that hybrid differs from raster and path from hybrid, and that path noise falls as samples build up.
