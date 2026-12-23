# Scene

The scene module, `numen_scene` in `src/numen/scene`, holds the world's entities, their components, the transform hierarchy, cameras, lights, prefabs, level streaming and the scene text format. It depends only on `numen_core`.

## Entities

An `Entity` is a 32-bit index and a 32-bit generation. Destroying an entity frees its index for reuse and raises the slot's generation, so an old handle never reaches the new entity: `alive(e)` checks both. `kNoEntity` is the empty handle.

## Component storage: sparse sets

Each component type has its own pool, a sparse set:

- a dense array of entities and a parallel dense array of component values, packed with no holes;
- a sparse index from entity index to dense slot, stored in pages of 4096 slots that are allocated only when an entity in that range first gets the component.

Adding is an append; removing swaps the last element into the hole; looking up is two array reads. A query `each<A, B>(f)` walks the smallest of the named pools and checks the others by sparse lookup; `Without<C>` skips entities that have `C`. A query may change component values freely and may remove the component it is visiting.

**Why sparse sets and not archetypes.** An archetype store keeps entities with the same set of components together, which is the fastest layout for long queries over many components, but every component added or removed moves the entity's whole row to another table. This engine's world changes shape all the time: levels stream in and out, prefabs are stamped, gameplay adds and removes tags and state components every frame, and tools edit single entities. Sparse sets make each of those a constant-time change that touches only one pool, keep a component's address stable until that pool changes, and still give packed, linear iteration over any single component, which is what the hottest loops (transforms, skinning, culling) read. Queries over several components pay one sparse lookup per extra component; the stress test below shows that this costs a few milliseconds for 100,000 entities even in an unoptimised build. If a later profile shows a hot multi-component query, a pool can be sorted to follow another (a "group") without changing the interface.

Component values move when their pool changes, so pointers from `get<T>` are valid until the next add or remove of that type.

## Transform hierarchy

`Scene` wraps a `Registry` and gives every entity it creates four components: `Name`, `Node` (parent, first and last child, siblings, dirty flag), `Transform` (the local position, rotation and scale from `math.hpp`) and `WorldMatrix`. Children keep the order in which they were added; the roots form the same kind of list.

Changing a local transform with `setLocal`, `setPosition`, `setRotation`, `setScale`, or moving a node with `setParent`, marks the node dirty and records it once in a dirty list. `updateTransforms()` walks that list; a dirty node whose ancestor is also dirty is skipped, because the ancestor's pass will reach it. Each remaining node's subtree is recomputed depth first, parent before child, with an explicit stack, so chains of any depth are safe. `lastUpdateCount()` tells how many world matrices were recomputed, which tests use to check that only the changed subtrees are touched. Local matrices are built directly from position, rotation and scale, and world matrices are multiplied as affine matrices.

`setParent(child, parent, keepWorld)` refuses to make a node its own ancestor. With `keepWorld` the node's local transform is recomputed so that its world matrix stays the same. `computeWorld(e)` walks up the tree and is correct even before an update.

`destroy(e)` destroys the whole subtree.

## Cameras and lights

`Camera` holds a perspective or orthographic projection: vertical field of view, orthographic height, near and far planes and aspect. `projectionMatrix(depth)` follows the clip depth of the back end (zero-to-one for Metal, minus-one-to-one for OpenGL) and accepts an infinite far plane. `frustum(world, depth)` gives six normalised planes for culling boxes and spheres, `viewMatrix` inverts the camera's world matrix, and `viewRay` gives a ray through a point of the view.

`Light` is data: directional, point, spot or area (rectangle or disc), with colour, intensity, range, inner and outer cone angles, size, two-sidedness and shadows. Intensity is in lux for directional lights, candela for point and spot lights, and nits for area lights. Distance and cone falloff follow KHR_lights_punctual: inverse square times `clamp(1 - (d / range)^4)^2`, and the cone factor is the square of the smooth step between the cosines of the outer and inner angles. A light shines down its own -Z axis.

## Prefabs and the scene text format

`capture(root)` saves a subtree as a `Prefab`, a list of nodes with parents before children, each with its name, local transform and components; `instantiate(prefab, parent)` makes a new copy under any parent. A component type takes part when it is registered with a name and two functions that write and read it as text tokens; cameras and lights are registered by default. Loading a component type that is not registered fails and leaves nothing behind.

`save()` writes the whole scene and `load(text)` replaces it. The format is line based:

```
numen-scene 1
node "street" -1
transform 100 0 0 0 0 0 1 1 1 1
component camera perspective 0.7 10 0.1 inf 1.7777778
end
node "lamp" 0
transform 0 10 0 0 0 0 1 1 1 1
component light spot 1 0.9 0.7 800 25 0 0.7853982 rectangle 1 1 false true
end
```

A transform is position, rotation as a quaternion x y z w, and scale. Numbers are written in the shortest form that reads back to the same float, and are read by the module's own correctly rounded decimal reader, so a save, load and save gives identical text and identical bits. Lines starting with `#` are comments. Errors name the line.

## Level streaming

A `LevelStreamer` holds levels, each with a name, bounds, a load distance, a larger unload distance, a priority and a source that returns a prefab. `update(viewer)` measures the distance from the viewer to each level's bounds:

- a level beyond its unload distance is unloaded: its subtree is destroyed and an `Unloaded` event is sent;
- a level within its load distance is queued; queued levels load highest priority first, then nearest first, up to `setLoadsPerUpdate(n)` per update (0 means no limit), each under a root entity named for the level, and send a `Loaded` event;
- between the two distances nothing changes, so a viewer on a boundary does not make a level flicker in and out.

A level whose prefab cannot be instantiated sends one `Failed` event with the reason and is not tried again until the viewer has left and come back. Events go to listeners added with `onEvent` and are also kept until `takeEvents()`.

## Tests

`tests/scene/scene_tests.cpp` covers handles and generations, components, queries with exclusion and removal during iteration, the hierarchy, dirty propagation counts, reparenting with and without keeping the world matrix, matrix decomposition, projections in both clip depths, frustum culling, light falloff, the text tokens with exact floats, prefabs, the bit-exact save and load round trip, format errors, and streaming with hysteresis, budgets, priorities and failures.

`tests/scene/stress_tests.cpp` builds 100,000 entities (1,000 roots, each with 9 children of 10 leaves) and checks each step against a budget. The budgets are wall-clock times with room for a machine shared with other builds; the measured column is an Apple M4 in the default unoptimised build, the lower figure when the machine was quiet and the higher when it was heavily loaded:

| Step | Measured | Budget |
|---|---|---|
| create 100,000 entities | 220 to 950 ms | 2500 ms |
| first transform update of 100,000 | 78 to 230 ms | 600 ms |
| query 100,000 over two components | 13 to 30 ms | 250 ms |
| move 50,000 by velocity and mark them dirty | 22 to 39 ms | 400 ms |
| update after those moved | 69 to 180 ms | 600 ms |
| move 10 roots and update their 1,000 nodes | 0.6 to 2 ms | 20 ms |
| rotate every root and update all | 69 to 200 ms | 600 ms |
| destroy 500 subtrees, 50,000 entities | 109 ms | 1200 ms |
| save 50,000 entities to text | 190 to 310 ms | 3000 ms |
| load 50,000 entities from text | 400 to 620 ms | 5000 ms |
| build and update a chain 20,000 deep | 63 to 310 ms | 1000 ms |

In a release build (`-DCMAKE_BUILD_TYPE=Release`) on the same machine, under heavy load from other builds, the same steps take 17 ms to create, 3.7 ms for the first full update, 0.26 ms for the two-component query, 0.7 ms to move 50,000, 1.9 ms to update them, 0.03 ms for the 10 moved roots, 3.2 ms to rotate and update all, 7.8 ms to destroy half, 28 ms to save and 22 ms to load 50,000, and 2.1 ms for the deep chain.

## Not done yet

- Multi-threaded transform updates on the engine's job pool, once it exists in core.
- Component groups for faster multi-component queries.
- Asynchronous level loading; today a level's source runs inside `update`, limited by the per-update budget.
- Reflection-based component codecs, once core has reflection.
