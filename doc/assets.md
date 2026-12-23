# Assets

The asset module, `numen_asset` in `src/numen/asset`, reads glTF 2.0 files into engine data and prepares meshes for drawing: index and vertex order, bounding volumes and levels of detail. It depends on `numen_core`, `numen_scene` and `numen_animation`, and on nothing outside the standard library: the JSON reader, the base64 decoder and the decimal number reader are the engine's own.

## JSON and base64

`Json::parse` reads RFC 8259 JSON: objects keep their keys in order, strings are UTF-8 with every escape including surrogate pairs, numbers are read to the nearest double (ties to even, subnormals, overflow to infinity) by `scene::parseNumber`, and nesting is limited to 512 levels. Errors give the line, the column and the reason. `dump()` writes compact JSON that reads back to the same value.

`decodeBase64` accepts the standard and URL alphabets, with or without padding, and refuses anything else. `decodeDataUri` handles `data:` URIs in base64 or percent encoding.

## glTF 2.0

`loadGltf(path)` reads `.gltf` (JSON with external or embedded buffers) and `.glb` (binary with a JSON chunk and a BIN chunk), and gives a `Document` or an error that names the object at fault, such as `mesh 0 primitive 0 POSITION has 1 components` or `accessor 3 runs past its bufferView`. `parseGltf` and `parseGlb` do the same from memory.

What is read:

- **Buffers, views and accessors:** every component type, normalised integers, byte strides, matrix column padding, and sparse accessors with or without a base view. Every range is checked against its view and buffer.
- **Meshes:** positions, normals, tangents, two texture coordinate sets, colours (RGB or RGBA), joints, weights, indices, morph targets (position, normal and tangent offsets), mesh weights and target names. Triangle strips and fans become triangle lists. Missing indices are made in order.
- **Normals and tangents:** as the specification requires, a triangle mesh without normals gets flat normals, which splits its vertices per triangle, and any tangents it had are dropped. A mesh with normals and texture coordinates but no tangents gets MikkTSpace-style tangents: per triangle from the texture coordinate derivatives, with V flipped for glTF's top-left origin, summed per vertex weighted by corner angle, made orthogonal to the normal, with the sign of the bitangent in W. Both can be turned off in `LoadOptions`.
- **Materials:** metal/roughness PBR factors, the five textures with their texture coordinate set, normal scale and occlusion strength, emission, alpha mode and cutoff, double-sidedness, KHR_materials_unlit and KHR_materials_emissive_strength. Textures, samplers and images are kept as references; images in buffer views or data URIs are kept as bytes, and external images are read only when `loadExternalImages` is set.
- **Skins:** joints, inverse bind matrices and the skeleton root.
- **Cameras:** perspective, with an infinite far plane when `zfar` is absent, and orthographic.
- **Lights:** KHR_lights_punctual directional, point and spot lights.
- **Nodes and scenes:** names, transforms (a matrix is decomposed into position, rotation and scale), meshes, skins, cameras, lights and morph weights. A node with two parents or a cycle is refused.
- **Animations:** samplers with step, linear and cubic spline interpolation, and translation, rotation, scale and weight channels, checked for matching counts and for times that never go backwards.

A file that requires an extension the importer does not support, such as Draco or meshopt compression, is refused with the extension's name. KHR_mesh_quantization needs nothing special, because every attribute may use any component type. KHR_texture_transform is accepted and noted in `Document::warnings`, and is not applied yet.

## Into the scene and the animation system

- `importScene(document, scene, sceneIndex, parent)` makes one entity per node of a glTF scene, with its name and local transform, and adds a `MeshInstance` (mesh, skin and morph weights), a `scene::Camera` or a `scene::Light`. `registerAssetComponents(scene)` lets mesh instances take part in prefabs and scene files.
- `buildSkeleton(document, skin)` makes an `animation::Skeleton` from a skin with its joints sorted parents first, and records how the skin's joint order maps to it; `remapJoints` rewrites a primitive's joint indices to match. A joint's rest transform includes any non-joint nodes above it, so the skeleton's model space is the glTF scene's space, which is where glTF places a skinned mesh (the skinned mesh node's own transform is ignored by the specification).
- `buildNodeSkeleton(document)` treats every node as a joint, for animating rigid node hierarchies such as a spinning door or a moving platform.
- `buildClip(document, animation, binding)` turns an animation into an `animation::Clip` for a skeleton, with the morph weights of one node.
- `applyPose(scene, imported, binding, pose)` writes a sampled pose back to the entities.

## Mesh processing

- **Bounding volumes:** `computeBounds` gives the box; `computeBoundingSphere` takes the smaller of a Ritter sphere (grown in two passes) and the box's circumscribed sphere.
- **Welding and splitting:** `weldVertices` merges vertices whose attributes are identical bit for bit; `unweld` gives every corner its own vertex.
- **Vertex cache order:** `optimizeVertexCache` reorders triangles with Forsyth's linear-speed algorithm for a 32-entry cache, keeping every triangle and its winding. `averageCacheMissRatio` measures the result with a first-in first-out cache. A shuffled 32 by 32 grid goes from 2.97 to 0.69 misses per triangle with a 16-entry cache.
- **Vertex fetch order:** `optimizeVertexFetch` renumbers vertices in order of first use and drops unused ones. `optimize` runs welding, cache order and fetch order together.
- **Levels of detail:** `simplify` collapses edges by quadric error (Garland and Heckbert), moving one end of an edge onto the other so that every remaining vertex is an original vertex with its original attributes. Vertices on texture or normal seams (several vertices at one position) do not move; vertices on an open boundary move only along the boundary, held by constraint planes; a collapse that would flip or crush a triangle, or join the mesh in a non-manifold way, is skipped. It stops at the target index count or when the next collapse would pass the error limit, and reports the largest error, in the mesh's units. `generateLods` makes a chain of levels, each simplified from the one before.

Measured in the tests: a flat 32 by 32 grid goes from 2,048 triangles to 204, and on to 2, with no error and its area unchanged; a sphere of radius 1 goes from 2,208 triangles to 552 with an error of 0.06, keeping more than 93% of its surface area; a texture seam keeps its vertices on both sides.

## Test data

The files in `tests/asset/data` were written for these tests:

| File | Holds |
|---|---|
| `node_tree.gltf` | a node tree with TRS and matrix transforms, perspective and orthographic cameras, directional, point and spot lights, and two scenes |
| `animated_cube.gltf`, `animated_cube.bin` | a cube with interleaved positions and normals, texture coordinates, 16-bit indices, a full PBR material with samplers, and an animation with a linear rotation, a stepped translation and a cubic-spline scale following 1 + t²/4 |
| `skinned_arm.gltf`, `skinned_arm.glb` | the same two-bone arm as embedded JSON and as binary glTF: normalised 16-bit texture coordinates, normalised byte colours, byte joints and indices, float weights, skin joints listed child first, a sparse morph target with no base view, and a bend and a morph weight animation |
| `strip.gltf` | a triangle strip with no normals and no indices, under a rotating, scaling matrix |

`tests/asset/asset_tests.cpp` checks the exact values read from each, the skinned arm's vertices against hand-worked positions at the end and the middle of the bend, the cube's pose against the analytic curves, the JSON, base64 and number readers including their errors, twenty kinds of broken glTF, and the mesh processing results above.

## Not done yet

- Decoding PNG and JPEG images, and the asset cooker's packages.
- KHR_texture_transform, KHR_materials extensions beyond unlit and emissive strength, Draco and meshopt compression, and animation pointer channels.
- Generating tangents for the texture coordinate set of the normal texture when it is not the first set.
- Simplification that weighs attributes (normals, texture coordinates) in the error, and moves seam vertices together.
