# Render

The render module draws scenes in real time. `numen_render` in `src/numen/render` holds the processor side: meshes, cameras, the sun and sky, textures, the light list, the shadow cascades and the per-frame constants. `NumenHost` in `src/numen/host/macos` draws them on Metal and on OpenGL 4.1. Both back ends share one shader source, written once with a few macros and compiled as Metal Shading Language and as GLSL 4.10, so every feature looks the same on both.

## Meshes and surfaces

A mesh has one vertex stream of 14 floats per vertex: position, normal, colour, roughness, metalness, sunlight, occlusion and a wetness or sand weight. Meshes that carry textures add a second stream of 6 floats: a UV pair and a tangent with its handedness in `w`.

- `MeshData.layout()` is `Base` when there is only the first stream and `Surface` when both are there. Old meshes keep working unchanged.
- `box`, `sphere`, `cylinder`, `cone`, `plane` and `quad` fill in UVs measured in metres, so a texture keeps its real size on any shape, and they fill in tangents.
- `projectSurface(mesh, projection, tilesPerMetre)` adds UVs to any mesh by box, planar, cylindrical or spherical projection. `computeTangents` then builds tangents from the triangles with Gram-Schmidt orthogonalization.
- `append` carries the second stream along, turns tangents with the part's rotation and flips their handedness for a mirrored part.

Normal maps follow the glTF convention: green points up the image, toward decreasing `v`.

## Textures

`Texture` (Swift) and `TextureData` (C++) hold RGBA8 images with their whole mip chain.

- **Encodings.** `Srgb` for colour, `Linear` for data such as ORM, and `Normal` for normal maps. Colour mips are averaged in linear light, and normal mips are renormalized. The GPU textures are `rgba8Unorm_srgb` or `GL_SRGB8_ALPHA8` for colour, and are sampled with trilinear filtering and 16x anisotropy.
- **Loading.** `Texture.load(url)` and `Texture.load(data)` read PNG, JPEG, HEIC, TIFF and the other formats ImageIO reads. Colour is converted to sRGB; data keeps its own values.
- **Computed surfaces.** `SurfaceTextures.computed(kind, seed:, size:)` builds tileable albedo, normal and ORM maps in code for bricks, planks, tiles, cobbles, concrete, rock, metal, rust, sand, marble, plaster and asphalt. They are made from periodic gradient and cellular noise, a height field, normals taken from its slopes and cavity occlusion. The same recipe and seed always give the same maps, and the maps are cached.
- **Dressing a mesh.** `mesh.dress(textures, scale:)` sets the maps and the UV scale from the maps' real size. `Material.surface` (`SurfaceLook`) adds UV scale and offset, a tint, normal strength, occlusion strength, roughness and metalness factors, an emissive colour and intensity, and triplanar scale and sharpness.
- **Without UVs.** A mesh that has maps but no second stream is textured by triplanar projection with whiteout normal blending. A mesh with neither keeps its former shading exactly.

## Lighting

Surfaces are lit with a GGX microfacet specular lobe (height-correlated Smith visibility, Schlick Fresnel) and a Lambertian diffuse lobe.

- **Image-based light.** The sky, with its sun and clouds, is baked into a 128-pixel cube map whenever it changes, and every 8 frames while clouds drift. Six levels are prefiltered for GGX roughness by filtered importance sampling with 48 samples, and a 32-pixel irradiance cube is made with 96 cosine samples. Ambient light uses the split-sum approximation with specular occlusion and a horizon fade. `scene.rendering.image` sets its strength or turns it off. Space scenes keep their own ambient light.
- **Local lights.** `scene.lights` takes `SceneLight.point`, `.spot` and `.area` (rectangle or disc, one or two sided) lights, built on `numen.scene.Light`. Their colour may come from `SceneLight.colour(kelvin:)`, a blackbody computed from Planck's law and the CIE colour matching functions. Lights fall off with the inverse square of distance and are windowed to their range. Area lights use the representative-point method for both lobes, and spot lights have a smooth cone between their inner and outer angles.
- **Clusters.** Each frame the view is divided into 16 x 9 x 24 clusters, with exponentially spaced depth slices, and every light is listed in the clusters its sphere reaches (up to 96 a cluster, 1024 in all). Pixels read only their own cluster's list: buffers on Metal, texture buffers on OpenGL.

## Shadows

- **Sun.** Up to 4 cascades split the view between the near plane and the shadow distance with the practical split scheme (`lambda = 0.8`). Each cascade fits a bounding sphere of its slice, so it does not change size as the camera turns, and moves only in whole texels, so edges do not crawl. The cascades share one 2 x 2 atlas.
- **Soft edges.** Percentage-closer soft shadows: a 12-tap blocker search estimates the penumbra from the sun's angular size, then a 16-tap Vogel disc, rotated per pixel, filters it. Contact edges stay sharp and distant ones grow soft. Neighbouring cascades blend across a band so there is no seam.
- **Local lights.** Spot lights take one tile and point lights six cube faces in a 2048-pixel atlas of 512-pixel tiles. Tiles go to the lights that matter most on screen. Lookups use a normal offset and a 5-tap filter.
- `scene.rendering.cascades` and `scene.rendering.localShadows` hold the counts, sizes, distances and biases. The former single shadow map remains for scenes that turn cascades off.

## Settings

`scene.rendering` (`numen.render.Rendering`) gathers the render settings: `image`, `cascades`, `clusters`, `localShadows`, `post` and `volumetric`. Defaults suit an outdoor scene at full Retina resolution. Settings for features that are not yet drawn are already in place, and changing them has no effect until those features are drawn.

## Tests

`numen.render` and `numen.render.surfaces` check meshes, tangents, mipmaps, sRGB averaging, computed surfaces, the light grid, the shadow atlas, the cascades, jitter, exposure and the tone curve. The program tests compare every sample's picture on Metal and OpenGL.
