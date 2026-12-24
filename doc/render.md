# Render

The render module draws scenes in real time. `numen_render` in `src/render` holds the processor side: meshes, cameras, the sun and sky, textures, the light list, the shadow cascades and the per-frame constants. `NumenHost` in `src/host/macos` draws them on Metal and on OpenGL 4.1. Both back ends share one shader source, written once with a few macros and compiled as Metal Shading Language and as GLSL 4.10, so every feature looks the same on both.

## Meshes and surfaces

A mesh has one vertex stream of 14 floats per vertex: position, normal, colour, roughness, metalness, sunlight, occlusion and a wetness or sand weight. Meshes that carry textures add a second stream of 6 floats: a UV pair and a tangent with its handedness in `w`.

- `MeshData.layout()` is `Base` when there is only the first stream and `Surface` when both are there. Old meshes keep working unchanged.
- `box`, `sphere`, `cylinder`, `cone`, `plane` and `quad` fill in UVs measured in metres, so a texture keeps its real size on any shape, and they fill in tangents.
- `projectSurface(mesh, projection, tilesPerMetre)` adds UVs to any mesh by box, planar, cylindrical or spherical projection. `computeTangents` then builds tangents from the triangles with Gram-Schmidt orthogonalization.
- `append` carries the second stream along, turns tangents with the part's rotation and flips their handedness for a mirrored part.

Normal maps follow the glTF convention: green points up the image, toward decreasing `v`.

## Exposure

By default the picture uses the fixed exposure `environment.tone.exposure`. With `rendering.post.exposure.automatic = true` the exposure is metered from the HDR picture on the GPU, on Metal and OpenGL, just before tone mapping:

- **Metering.** A 32 x 32 map of log luminance is taken from the picture, with 16 samples per cell. A 64-bin histogram of it, weighted towards the centre, is averaged between the `lowPercent` (default 0.5) and `highPercent` (default 0.95) of its weight, so dark corners and small bright lights do not decide the exposure.
- **The value.** The exposure in EV is `log2(target / average) + compensation`, with `target` defaulting to 0.18 (middle grey), clamped to `minimum`..`maximum` EV (default -4..6). Each scene can set these limits.
- **Adapting.** The exposure moves towards that value smoothly in EV: at `speedUp` per second when the picture gets brighter (default 3) and `speedDown` when it gets darker (default 1).
- **Exact frames.** A screenshot or other exact frame uses the settled value for its own picture, so tests repeat. So does the first frame after automatic exposure is turned on.
- **Cost.** The two passes show in `gpu_passes_ms` as `exposure luma` and `exposure`. When automatic, the exposure replaces `tone.exposure` and does not multiply it.

## Sky openness

`Vertex::occlusion` (float 12 of the 14 vertex floats) is the vertex's baked sky openness: 1 under open sky, towards 0 deep indoors or in a pit. Terrain meshes bake it from the heightfield, and an indoor scene can bake it per vertex the same way. It scales only the light that comes from the sky:

- the sky ambient (irradiance map, or the analytic sky without image lighting);
- the environment reflection;
- the clear coat's sky reflection.

It never scales the sun or local lights. So that nothing is darkened twice:

- **Contact shading.** It combines with the contact occlusion (GTAO, or traced ambient occlusion) as the smaller of the two, `min(openness, contact)`, not their product. Occlusion maps still multiply.
- **Traced light.** Where traced indirect light replaces the irradiance map, the diffuse ignores the openness, because the trace already sees the walls. The same holds for the part of a reflection that is traced.

## Clear coat

`SurfaceLook.clearCoat` (0 to 1, default 0) puts a thin clear layer over a surface, as on car paint, varnished wood or lacquer. The layer is a second, smooth dielectric lobe (f0 0.04) with roughness `clearCoatRoughness` (default 0.04). It reflects the sun through GGX, and the image light (or the sky, without image light) through the split-sum. It follows the surface's geometric normal, so a normal-mapped base keeps a smooth coat. Everything under it is dimmed by the light the coat reflects, 1 - F_coat x clearCoat. With `clearCoatMask` and an ORM map, the ORM map's alpha scales the coat. Terrain has no coat.

## Ambient occlusion

`rendering.post.occlusion` turns on screen-space ground-truth ambient occlusion (GTAO), on Metal and OpenGL. It is off by default.

- **Passes.** When it is on, the opaque meshes are first drawn depth-only at half resolution. A GTAO pass then reconstructs positions and normals from that depth and, for `directions` slices (default 4) with `steps` samples on each side (default 4), finds the horizons within `radius` metres (default 1.2) and integrates the cosine-weighted visible arc. A 4 x 4 depth-aware blur removes the 4 x 4 pattern of slice rotations. With TAA, the rotations also change every frame.
- **Applying it.** The opaque pass reads the result with a depth-aware upsample and multiplies it into the image-light and ambient occlusion only, so sunlight and local lights are not darkened. `strength` raises the result to a power.
- **Other passes.** The water reflection does not use it. While traced ambient occlusion is on, GTAO is skipped.
- **Cost.** The extra passes show in `gpu_passes_ms` as `occlusion depth`, `occlusion` and `occlusion blur`.

## Instances

`scene.instances(data, transforms:, material:, sway:, fadeDistance:, cellSize:)` adds one mesh drawn once per transform with a single instanced draw call, on Metal and OpenGL, in every pass (picture, reflection, cascades, local shadows). Use it for grass blades, pebbles, rocks or trees.

- **Culling.** Instances are grouped in square cells of `cellSize` metres. Only cells within `fadeDistance` of the camera are drawn. The instance list is uploaded again only when that set of cells changes. The whole set is culled against each pass's view by its combined bounds.
- **Wind.** With `sway` (metres of bend at the mesh's top), each copy bends along the scene's wind (`water.wind`). The bend grows with the square of the height above the mesh's base, slow gusts travel across the field, and each copy flutters at its own phase. The top drops slightly as it bends.
- **Variation.** Each copy gets its own brightness between 0.82 and 1.18.
- **Changes.** `mesh.instances?.update(transforms)` replaces the transforms.

## Textures

`Texture` (Swift) and `TextureData` (C++) hold RGBA8 images with their whole mip chain.

- **Encodings.** `Srgb` for colour, `Linear` for data such as ORM, and `Normal` for normal maps. Colour mips are averaged in linear light, and normal mips are renormalized. The GPU textures are `rgba8Unorm_srgb` or `GL_SRGB8_ALPHA8` for colour, and are sampled with trilinear filtering and 16x anisotropy.
- **Loading.** `Texture.load(url)` and `Texture.load(data)` read PNG, JPEG, HEIC, TIFF and the other formats ImageIO reads. Colour is converted to sRGB; data keeps its own values.
- **Computed surfaces.** `SurfaceTextures.computed(kind, seed:, size:)` builds tileable albedo, normal and ORM maps in code for bricks, planks, tiles, cobbles, concrete, rock, metal, rust, sand, marble, plaster, asphalt, grass, earth, snow, ripstop (a woven nylon with a heavier thread every sixteenth) and fleece. They are made from periodic gradient and cellular noise, a height field, normals taken from its slopes and cavity occlusion. The same recipe and seed always give the same maps, and the maps are cached.
- **Dressing a mesh.** `mesh.dress(textures, scale:)` sets the maps and the UV scale from the maps' real size. `Material.surface` (`SurfaceLook`) adds UV scale and offset, a tint, normal strength, occlusion strength, roughness and metalness factors, an emissive colour and intensity, and triplanar scale and sharpness.
- **Without UVs.** A mesh that has maps but no second stream is textured by triplanar projection with whiteout normal blending. A mesh with neither keeps its former shading exactly.
- **Terrain layers.** `mesh.dressTerrain(rock:ground:shore:snow:)` gives a `.Terrain` mesh four surfaces, by default computed rock, grass, sand and snow. They are packed into one 2 x 2 atlas per map, so they take no more texture units than one surface. They are blended by the palette's own weights: rock on steep slopes, ground on gentle slopes, shore near the water line and snow above the snow line. Each layer is triplanar, with its own normal and ORM, and is sampled with gradients kept within its tile. With `matchPalette` (the default) each layer's average colour is set to its palette colour. The layers keep their detail at every distance. Each layer is drawn at a scale chosen by distance: near the camera it uses its own tiles, and every time the distance grows about 3.45 times it moves to a 3.45 times larger scale, turned by 37 degrees and shifted. The two nearest scales are blended, so a texel stays about the same size on screen and the repeat is broken up. Within the first band, patches about 40 m across mix in the next scale as well, so the near ground does not show a grid. The textures fade to the palette's colours between 60% and 100% of `palette.layerFade` metres (12 km by default). `palette.layerTiles` holds the tiles per metre of the four layers. `palette.macro` (0 to 1, default 0) adds broad changes of brightness and hue across the terrain, about `palette.macroScale` metres across (default 150), so large areas do not look uniform. `terrainAtlas` is the C++ builder.

## Lighting

Surfaces are lit with a GGX microfacet specular lobe (height-correlated Smith visibility, Schlick Fresnel) and a Lambertian diffuse lobe.

- **Image-based light.** The sky, with its sun and clouds, is baked into a 128-pixel cube map whenever it changes, and every 32 frames while clouds drift. A drifting-cloud bake is spread over 4 frames (faces, sharp levels, rough levels, irradiance), so no frame pays for all of it. Six levels are prefiltered for GGX roughness: the sharpest is copied, and the others are filtered by importance sampling with 48 samples, and a 32-pixel irradiance cube is made with 96 cosine samples. Ambient light uses the split-sum approximation with specular occlusion and a horizon fade. `scene.rendering.image` sets its strength or turns it off. Space scenes keep their own ambient light.
- **Local lights.** `scene.lights` takes `SceneLight.point`, `.spot` and `.area` (rectangle or disc, one or two sided) lights, built on `numen.scene.Light`. Their colour may come from `SceneLight.colour(kelvin:)`, a blackbody computed from Planck's law and the CIE colour matching functions. Lights fall off with the inverse square of distance and are windowed to their range. Area lights use the representative-point method for both lobes, and spot lights have a smooth cone between their inner and outer angles.
- **Clusters.** Each frame the view is divided into 16 x 9 x 24 clusters, with exponentially spaced depth slices, and every light is listed in the clusters its sphere reaches (up to 96 a cluster, 1024 in all). Pixels read only their own cluster's list: buffers on Metal, texture buffers on OpenGL.

## Shadows

- **Sun.** Up to 4 cascades split the view between the near plane and the shadow distance with the practical split scheme (`lambda = 0.8`). Each cascade fits a bounding sphere of its slice, so it does not change size as the camera turns, and moves only in whole texels, so edges do not crawl. The cascades share one 2 x 2 atlas, whose tiles are half the shadow size, so the atlas is as large as a single shadow map.
- **Soft edges.** Percentage-closer soft shadows: a 12-tap blocker search estimates the penumbra from the sun's angular size, then a 16-tap Vogel disc, rotated per pixel, filters it. Contact edges stay sharp and distant ones grow soft. Neighbouring cascades blend across a band so there is no seam.
- **Local lights.** Spot lights take one tile and point lights six cube faces in a 2048-pixel atlas of 512-pixel tiles. Tiles go to the lights that matter most on screen. Lookups use a normal offset and a 5-tap filter.
- **Caching.** A cascade or a light's tile is drawn again only when its matrix or one of its casters (identity, revision or transform) changes, so a still view draws no shadows at all. Only the changed tiles are cleared and drawn. While the camera moves, the nearest cascade follows every frame, the second every other frame and the outer two every fourth frame, unless one drifts too far. Screenshots draw every cascade and tile at that exact instant.
- `scene.rendering.cascades` and `scene.rendering.localShadows` hold the counts, sizes, distances and biases. The former single shadow map remains for scenes that turn cascades off.

## Traced light

With `scene.tracing` on (see [light.md](light.md)), the traced passes run before the opaque pass at the picture's size, and surfaces take what was traced:

- **Shadows.** Sun visibility replaces the sun's shadow cascades, and local-light visibility scales the local lights.
- **Occlusion.** Traced occlusion multiplies the surface's own occlusion for diffuse and specular image light.
- **Bounce.** Indirect light replaces the irradiance map.
- **Reflections.** Traced reflections are blended over the prefiltered environment by their weight.

Each signal comes in only when its pass is on, so the raster result is unchanged otherwise. In path mode the path tracer draws the picture before tone mapping, in place of the scene passes. The textures are on Metal fragment textures 16 to 18 and OpenGL units 27 to 29, and its stages show in `gpu_passes_ms` on both back ends as `trace.gbuffer`, `trace.probes`, `trace.rays`, `trace.denoise` and `trace.resolve`, or `trace.path` in path mode.

## Anti-aliasing

Temporal anti-aliasing is on by default (`scene.rendering.post.antiAliasing = .Taa`) for scenes without a space backdrop.

- **Jitter.** Each frame moves the projection by a sub-pixel offset from an 8-sample Halton (2, 3) sequence, so the frames together sample every pixel at many points.
- **Reprojection.** For each pixel the resolve takes the nearest depth in its 3 x 3 neighbourhood, rebuilds the world position, and projects it with the previous frame's view, which gives the motion vector of the camera.
- **History clipping.** The previous result is sampled there and clipped to the neighbourhood's colour box in YCoCg (mean plus or minus 1.25 standard deviations). So a moving object or a newly uncovered surface leaves no ghost.
- **Blend.** The clipped history is blended with the new frame (`taaBlend`, 0.1 by default), each weighted by `1 / (1 + 0.1 * brightness)`. That keeps tiny bright highlights from flickering without darkening edges.
- **Screenshots.** A still edge settles to its true coverage without shimmer, which `numen.render.surfaces` checks with the processor version of the same resolve. Screenshots are drawn without jitter or history, so they are exact and the same on both back ends.
- **MSAA.** `post.multisamples = 2` or `4` draws the sky, opaque surfaces and water with that many samples per pixel and resolves colour and the nearest depth before blended surfaces, features and tone. Temporal anti-aliasing is then off. Scenes with a space backdrop, looks or bloom draw one sample.
- **FXAA.** `antiAliasing = .Fxaa` smooths edges in the tone pass instead: it finds each edge's direction and ends from the graded brightness, then samples the picture across the edge by the pixel's distance along it. With `.None`, the tone pass only softens single-pixel steps.

## Tone curve

`post.curve = .Aces` (the default) uses the ACES fitted curve. `.Filmic` uses a filmic curve shaped by `post.filmic`: `contrast` is the linear section, `shoulder` and `toe` are the highlight and shadow roll-off, `whitePoint` is the brightness that maps to white, and `saturation` follows. `filmicCurve` is the processor version.

## Timing

Each frame measures the GPU time of its passes: sky, cascades, local shadows, shadows, reflection, opaque, water, blended, features, temporal and tone. Metal uses stage-boundary timestamp counters and OpenGL uses timestamp queries. The averages over the last 60 frames are in the status as `gpu_passes_ms`, next to the whole frame's `gpu_ms`.

## Settings

`scene.rendering` (`numen.render.Rendering`) gathers the render settings: `image`, `cascades`, `clusters`, `localShadows`, `post` and `volumetric`. Defaults suit an outdoor scene at full Retina resolution. Settings for features that are not drawn yet (screen-space occlusion and reflections, depth of field, motion blur, auto-exposure, volumetric fog) are already in place. Changing them has no effect until those features are drawn.

## Lit sprites

A canvas layer can be lit per pixel on both back ends. Set `layer.normals` to a texture whose atlas has the same frame layout as the layer's colour texture, holding each pixel's normal as `n * 0.5 + 0.5` with +z toward the viewer, premultiplied by alpha like any atlas. Set `layer.ambient` to the light every pixel gets, and `layer.lights` to up to 24 `CanvasLight`s, each with `x`, `y` in the layer's own coordinates, a `height` toward the viewer, a linear `colour`, an `intensity`, a `radius` and a source `size`. A pixel at `P` takes `colour * intensity * (1 - d²/r²)² * max(0, n · normalize(L - P))` from each light, on top of the ambient, and keeps its alpha. A layer without normals but with lights is lit as if flat.

`layer.shadows` is a `CanvasShadows`: a `mask` texture laid over a rectangle (`x`, `y`, `width`, `height`) of the layer's coordinates, whose alpha marks what blocks light. Each light then marches 16 steps from the pixel to the light through the mask, three taps wide, with the penumbra growing with the light's `size` toward it, so shadows are soft. A pixel inside a solid part of the mask is lit until the march leaves it, so the faces of walls toward a light stay lit. Layers that set none of this draw exactly as before.

## Tests

`numen.render` and `numen.render.surfaces` check meshes, tangents, mipmaps, sRGB averaging, computed surfaces, the light grid, the shadow atlas, the cascades, jitter, exposure and the tone curve. The program tests compare every sample's picture on Metal and OpenGL.
