# Physics

The physics module, `numen_physics` in `src/numen/physics`, simulates rigid bodies with collision, contact, friction, joints and sleeping, answers ray, shape-cast and overlap queries, reports triggers, and moves a capsule character. It depends only on `numen_core` and the standard library (the ragdoll builder also reads the animation module's skeleton type, from its header), and is single-threaded. `physics/physics.hpp` includes everything. Units are metres, kilograms and seconds; gravity is -9.81 m/s² along Y by default.

## Shapes

`Shape` is a value with shared, immutable data:

| Shape | Made by | Notes |
| --- | --- | --- |
| sphere | `Shape::sphere(r)` | |
| box | `Shape::box(halfExtents)` | |
| capsule | `Shape::capsule(halfHeight, r)` | segment along local Y |
| convex hull | `Shape::hull(points)` | quickhull |
| triangle mesh | `Shape::mesh(vertices, triangles)` | static or kinematic only |
| heightfield | `Shape::heightfield(columns, rows, heights, scale)` | static or kinematic only |
| compound | `Shape::compound({{shape, pose}, ...})` | dynamic when every child is convex |

**Convex hulls** are built with quickhull: an initial tetrahedron from extreme points, conflict lists per face, a visible-face search over a directed-edge map, a horizon, and new faces fanned from the farthest point. Coplanar triangles (normals within 1e-4) are merged into polygon faces, which gives box-like hulls their four-point faces in the manifold code. Volume, centroid and inertia come from the tetrahedra of the faces with the covariance method.

**Triangle meshes** keep a median-split BVH over the triangles for overlap and ray queries. **Heightfields** are a grid of samples, row-major (`z * columns + x`), scaled by `scale`; each cell is two triangles, and rays walk the cells with a 2D DDA.

**Mass properties.** `massProperties(density)` returns mass, centre of mass and the inertia tensor about the centre: closed forms for the sphere, box and capsule (cylinder plus two hemispheres with their parallel-axis terms) and the covariance integral for hulls. A body can also be given a mass, which scales the tensor.

**Compounds** hold any number of other shapes, each at its own pose in the compound's frame; a compound cannot hold another compound. Mass, centre of mass and inertia are summed over the children with each child's tensor turned into the compound's frame and moved to the common centre by the parallel-axis theorem, so a compound of two half boxes has exactly the mass properties of the whole box. A compound whose children are all convex can be a dynamic body (`Shape::solid()`); one with a mesh or heightfield child can be static or kinematic. Collision runs each child whose bounds reach the other shape, as its own pair, and reduces all the points to one four-point manifold; casts take the earliest child. A ray reports the child it hit as its feature.

**Rays.** Each shape has an exact ray cast returning distance, point, normal and feature. A ray that starts inside a solid hits at distance zero with the normal facing back along the ray.

## Broad phase

`DynamicTree` is a dynamic bounding-volume hierarchy in the Box2D style: leaves hold bounds enlarged by `fatMargin` (0.1 m) and by twice the step's displacement in the direction of travel; a leaf is reinserted only when the tight bounds leave the fat ones, or when the fat bounds have become much too large. Insertion picks the sibling by the surface-area heuristic with a branch-and-bound descent; rotations keep the tree balanced. Queries and ray casts walk the tree with a fixed stack.

The world caches pairs: after the tree is updated, only moved leaves are queried, and a new pair is added to a flat array with a hash lookup by body pair. A pair is destroyed when the fat bounds stop overlapping. Each step, pairs whose tight bounds (plus the speculative distance) do not overlap skip the narrow phase.

## Narrow phase

**GJK** works on the shapes' cores (a point for a sphere, a segment for a capsule, the box, the hull, a triangle) with the radius as a margin, so rounded shapes converge in a few iterations and distances are exact. The simplex solver uses Voronoi regions; a step that does not reduce the distance is undone, and a flat tetrahedron is treated as a triangle, which keeps it robust for nearly coplanar support points. **EPA** expands the GJK simplex into a polytope on the full shapes to find penetration depth, normal and witness points.

Dedicated routines handle the common pairs: sphere-sphere, sphere-capsule, capsule-capsule (with clipping for parallel segments), sphere-box, box-box (separating axes over 15 axes with a bias toward face axes, then reference/incident face clipping) and sphere-triangle. Every other convex pair runs GJK, or EPA when overlapping, and builds a manifold by clipping the supporting features in the contact normal.

**Meshes and heightfields** gather the triangles under the convex shape's bounds, collide each triangle as a convex, drop duplicate points, and snap a triangle normal to the face normal when the contact normal is within about 37 degrees of it, which removes most bumps on internal edges.

**Manifolds** have at most four points. Reduction keeps the deepest point, the one farthest from it, the one that makes the largest triangle with those two, and the one that makes the largest area on the other side. Points carry local positions on both bodies; the next step's points take the impulses of old points within `matchTolerance` (2 cm) on both bodies, which is what makes warm starting work.

Contacts are created within `speculativeDistance` (2 cm) before touching, so the solver can stop bodies arriving at normal speeds before they penetrate.

## Dynamics

Bodies are static, kinematic (moved by velocity, or by `moveKinematic` toward a target pose) or dynamic. A step at the fixed `timeStep` (1/60 s) does:

1. broad phase update and new pairs;
2. narrow phase on the cached pairs, triggers' enter and exit, and waking across contacts and joints;
3. the solver;
4. continuous collision;
5. sleeping.

`update(elapsed)` runs as many fixed steps as the elapsed time allows (at most `maxSubSteps`) and keeps the remainder for interpolation.

### Solver

The solver is sequential impulses with soft contacts and substeps, after Box2D 3. The bodies taking part are copied into a packed array of solver states, and the contacts into packed constraints, so the inner loops touch only those. Each step is split into `substeps` (4) substeps; each substep:

1. integrates velocities with gravity, forces and damping (semi-implicit Euler);
2. warm starts: applies the accumulated contact impulses and prepares the joints, which also applies theirs;
3. runs `velocityIterations` (2) passes over joints and then contacts. Each contact recomputes its current separation from the bodies' motion so far, so speculative contacts and position correction use up-to-date geometry. Normal impulses come first, then the friction cone (Coulomb, combined friction is the geometric mean), and the point order alternates between passes so that no corner of a face is always solved last;
4. integrates positions, with a cap on the rotation per substep;
5. relaxes: one pass without position bias, so position correction does not leave bodies with velocity.

After the substeps, restitution is applied once to points that approached faster than `restitutionThreshold` (1 m/s), using the relative velocity from before the solve (combined restitution is the maximum).

**Position correction** is a setting:

- `PositionCorrection::Baumgarte` (default): a soft-constraint form of Baumgarte stabilisation. Penetration beyond `linearSlop` (5 mm) is pushed out as a spring of `contactHertz` (30 Hz, at most a quarter of the substep rate, twice as stiff against static bodies) with damping ratio `contactDampingRatio` (10), limited to `maxCorrectionSpeed` (3 m/s). The soft form scales the impulse so that the correction is stable at any mass ratio and adds no energy.
- `PositionCorrection::SplitImpulse`: the velocity pass has no bias; a separate pass of `positionIterations` solves pseudo velocities that push out `baumgarte` (0.2) of the penetration beyond the slop per substep and move only positions.

Both are deterministic and both are tested on the tower.

### Sleeping

A body may rest when its centre and every point of its bounding box move slower than `sleepSpeed` (5 cm/s). Bodies joined by touching contacts or joints form islands (union-find each step), and an island falls asleep when all its bodies have rested for `timeToSleep` (0.5 s). Sleeping bodies are not integrated or collided; a contact with a moving body, a joint, a force, an impulse or a change of pose wakes the island.

### Continuous collision

After integration, a dynamic body that moved more than half its inner radius in the step (or any distance, when `continuous` is set on the body) is swept from its start position along its motion by conservative advancement against everything in the swept bounds. If it hits something it is put back at the time of impact, less the slop, and the next step's speculative contact stops it. Rotation is not swept.

## Joints

| Joint | Constrains | Extras |
| --- | --- | --- |
| ball | anchor points coincide | |
| hinge | anchor points coincide, axes aligned | angle limits, motor (speed, max torque) |
| slider | the anchor stays on the axis, no relative rotation | position limits, motor (speed, max force) |
| fixed | anchor points coincide, no relative rotation | |
| distance | distance between two anchors | rigid, spring (frequency, damping ratio), or a min/max range (rope) |
| cone-twist | anchor points coincide, the twist axis stays in an elliptical cone, twist within a range | swing spans about the frame's Y and Z, twist limits about X, joint friction torque, a drive to a target orientation |
| six-axis | each of the three linear and three angular axes of a frame is locked, limited or free | per axis: limits, a spring drive to a target (frequency, damping ratio) or a velocity drive, each with a maximum force or torque |

**Cone-twist.** The joint frame is given in world space when the joint is made, and its X axis is the twist axis (along the bone, for a ragdoll). The relative rotation of the two frames is split into a swing followed by a twist about X. The swing is limited by an ellipse: the allowed angle in the direction of the swing axis is `1 / sqrt(ay² / span1² + az² / span2²)`, so `swingSpan1` limits rotation about the frame's Y and `swingSpan2` about Z. The swing limit and both twist limits are one-sided speculative rows like the hinge limits. `frictionTorque` resists any relative rotation up to that torque, which is what makes a ragdoll's limbs come to rest. `setConeTwistDrive` turns the joint toward a target relative rotation with a soft angular spring of the given frequency and damping ratio and a torque limit; with a ragdoll this is a powered ragdoll that follows an animation.

**Six-axis.** The frame's axes on the first body are the axes of the joint. Linear positions are the anchor offset along them; angles are the components of the relative rotation vector in that frame, which is exact when at most one angular axis turns far (a hinge, a wheel) and a small-angle approximation otherwise. When all three linear or all three angular axes are locked they are solved as one 3 by 3 block, like the ball and fixed joints; otherwise each axis is a row. A free or limited axis can have a drive: a spring toward `target` (frequency over zero, the same soft-constraint form as the distance spring) or, with frequency zero, a velocity drive toward `targetVelocity`; both push no harder than `maxEffort`. `setSixDofAxis` changes an axis; `sixDofPosition(joint, axis)` reads axes 0 to 2 (linear) and 3 to 5 (angular).

**Reaction and breaking.** `jointForce` and `jointTorque` give the force and pure torque the joint applied to its second body in the last substep (the accumulated impulse over the substep length), in world space; a ball joint holding a hanging box reports the box's weight. `setBreakLimits(joint, maxForce, maxTorque)` (zero for no limit) makes a joint breakable: after the solver, any joint whose force or torque went past its limit is destroyed, and the step's `jointBreakEvents()` list it with its bodies and the force and torque that broke it.

Joints are solved with the contacts in each substep, with warm starting, and corrected with a Baumgarte bias on the substep. Limits are speculative: a limit only pushes when the joint would pass it in this substep. Bodies joined by a joint do not collide with each other unless `collideConnected` is set (it is set by default for distance joints). `hingeAngle`, `sliderPosition` and `jointDistance` read a joint's state; `setMotor` and `setLimit` change it.

## Ragdolls

`Ragdoll(world, skeleton, pose, settings)` builds a ragdoll from an `animation::Skeleton` and a local pose (the rest pose when the pose is empty), read-only. Each named `RagdollBone` gets a capsule from its joint to its end joint (by default the child that best continues the bone's direction, or the model up axis for the root; or `length` along that direction), with its radius and a mass from `density` (985 kg/m³, a body's) unless the bone gives one. Each bone is joined to its nearest ancestor that has a bone with a cone-twist joint at the bone's joint, framed with X along the bone and Z from the joint's own Z, with the bone's swing spans and twist limits measured from the pose the ragdoll was built in, and `jointFriction`. With no bones named, every joint with a child gets a bone. The bodies share `layer`, and `mask` leaves that layer out, so a ragdoll's parts do not collide with each other but do collide with the world.

`read(pose)` writes the local pose of every skeleton joint from the bodies, so the skeleton and its skinned mesh follow the simulation; joints without a bone keep their local transforms from the build pose. `modelTransforms` gives the world transforms. `drive(target, frequency, dampingRatio, maxTorque)` sets every joint's drive to the relative rotation of the target pose (a powered ragdoll); `relax` turns them off. `setVelocity`, `applyImpulse`, `setBreakLimits`, `mass`, `centreOfMass`, `linearMomentum`, `kineticEnergy` and `destroy` act on the whole ragdoll. The root transform in the settings places the skeleton's model space in the world; its scale is not used.

## Vehicles

`Vehicle(world, settings)` drives a chassis body on ray-cast wheels (`physics/vehicle.hpp`). Call `setInput` (throttle, brake, steer, handbrake, reverse) and `update(timeStep)` before each `world.step()`; the vehicle only adds forces to the chassis (and equal and opposite ones to a dynamic body under a wheel), so it works with everything else in the world.

- **Suspension.** Each wheel casts a ray from its mount point along the chassis's down axis for `maxLength + radius`, ignoring the chassis. The suspension length is clamped to `minLength`; the spring force is `stiffness × (restLength − length)` plus `compressionDamping` or `reboundDamping` times the compression speed at the contact, never pulling. The tyre's load is that force along the contact normal.
- **Anti-roll bars** join two wheels and add `stiffness × (compression difference)` to the more compressed side and take it from the other, which stiffens the body in roll without stiffening it in bounce.
- **Tyres.** The slip ratio `(ωr − vx) / max(|vx|, lowSpeed)` and the slip angle `atan(vy / max(|vx|, lowSpeed))` go through a magic-formula curve `sin(C atan(B s − E (B s − atan(B s))))` for each direction, scaled by `friction × load`, and the two forces are held inside the friction circle. Rolling resistance is `rollingResistance × load` against the motion.
- **Wheel spin** is integrated implicitly against the tyre's slope (the longitudinal force is linearised in the wheel's spin), so stiff tyres and light wheels are stable at 60 Hz. Brakes take up to `brakeTorque × brake + handbrakeTorque × handbrake` from the spin and never reverse it; a locked wheel slides with the curve's value at full slip.
- **Standing still.** Below `lowSpeed` the slip model blends into static friction: the side force of each wheel and the braking force of the held wheels together are what would stop the car within the step against gravity on a slope, up to their grip. That keeps a parked car on a slope and a stopped car still, where a slip model alone would creep.
- **Engine and gearbox.** The engine speed follows the driven wheels through the gear and final drive, never below idle (the clutch slips at a standstill); its torque is the throttle times the interpolated torque curve, minus engine braking when the throttle is closed, cut at the rev limit. The torque is split equally over the driven wheels (an open differential) after `efficiency`, and the engine's inertia is reflected into them through the ratio. The automatic gearbox changes up above `shiftUpRpm`, down below `shiftDownRpm` when the lower gear will not over-rev, cuts the drive for `shiftTime` while it changes, and selects reverse when asked at low speed; `setGear` chooses a gear by hand (0 is neutral, −1 reverse).
- **Drag** is `drag × |v| v` on the chassis.

`wheel(i)` reports contact, load, compression, slip, forces, spin and a pose for drawing the wheel; `speed`, `rpm`, `gear` and `engineTorque` report the drive line.

## Queries and triggers

- `rayCast`, `rayCastAll`: the nearest or every hit along a ray.
- `shapeCast(shape, pose, translation)`: the first time of impact of a moving shape, by conservative advancement; shapes that start overlapping are ignored.
- `overlap(shape, pose)`, `overlapBounds(bounds)`: bodies touching a shape or bounds.

Every query takes a `QueryFilter`: a layer mask, one body to ignore, and whether triggers count. Bodies collide when each one's layer is in the other's mask.

A body with `trigger` set takes part in no contact. Each step the world reports `TriggerEvent`s for bodies that started or stopped overlapping a trigger, including when either is destroyed.

## Character controller

`CharacterController` moves a capsule through the world kinematically, by shape casts against the static and kinematic bodies its filter accepts:

- **slide:** up to `iterations` (4) sweeps per move; on each hit the remaining motion is projected onto the hit plane, and when two planes meet it slides along their crease. A surface steeper than `maxSlope` (45 degrees) is treated as a wall for horizontal motion, so the character cannot walk up it.
- **steps:** when horizontal motion is blocked, the controller tries to rise by `stepHeight` (0.35 m), move, and come back down. It keeps the stepped move only if it lands on walkable ground no higher than the step height and gets further.
- **ground:** after each move, a downward sweep of `snapDistance` (0.2 m) finds the ground, snaps the character to it if it was grounded, and decides `grounded()`. The edge of a walkable surface counts as ground.
- **gravity and jumps:** `update(dt, walkVelocity)` adds gravity while airborne; `jump(speed)` leaves the ground.

The capsule keeps `skin` (1 cm) from surfaces. The controller does not push dynamic bodies.

## Determinism

Given the same calls in the same order, a world produces bit-identical results on one machine and build: there are no threads, all containers are arrays or ordered by index, the hash map is used only for lookups, and iteration orders depend only on creation order and the data. The determinism test runs a 120-body scene with every shape, a heightfield, a joint and a trigger three times for 10 seconds and compares every position, rotation and velocity bit for bit and every trigger event, for both position correction modes.

## Tests

| Suite | Checks | What |
| --- | --- | --- |
| `numen.physics.shapes` | 39 | mass properties against closed forms, hulls of known solids, exact ray distances against every shape, rays from inside |
| `numen.physics.tree` | 16 | tree consistency and depth through inserts, moves and removals, fat bounds holding tight ones, node reuse, ray traversal visiting exactly the crossed boxes, pair caching |
| `numen.physics.collision` | 45 | GJK distances and EPA depths on known cases, nearly flat simplices, manifolds for face, edge and corner contacts, reduction to four points, casts |
| `numen.physics.queries` | 30 | exact ray hits on turned and rounded shapes, nearest and all hits, masks, ignored bodies and triggers in queries, shape casts, overlaps, trigger enter and exit events, collision masks |
| `numen.physics.dynamics` | 40 | free fall against the semi-implicit formula, projectile range, momentum and energy in elastic collisions, inelastic collisions, a ball bouncing back to its height, a 10-box tower standing for 10 simulated seconds with both correction modes, a pyramid, sleeping, waking and islands, static and sliding friction on a slope, a bullet against a thin wall with and without CCD, resting on heightfields and meshes, kinematic bodies, free spin |
| `numen.physics.joints` | 23 | hinged pendulum period within 1 % of the physical-pendulum formula, ball chain, hinge limits and motor, slider limits and motor, fixed joint through a fall, rigid, rope and spring distance joints |
| `numen.physics.character` | 18 | landing, standing and jumping height, climbing a 0.3 m step and refusing a 0.5 m one, stopping at a 60 degree slope and walking a 25 degree one up and down, sliding along walls, walking a heightfield and a triangle mesh |
| `numen.physics.determinism` | 6 | bit-identical runs as above |
| `numen.physics.stress` | 6 | 2000 mixed bodies into a walled box |
| `numen.physics.compound` | 38 | mass properties of split, turned and offset children against the whole shapes and an L of two bars by hand, rays and overlaps naming the child, a dumbbell and a four-legged table coming to rest level and asleep, a table on a table, two half boxes resting like one box, a table on a triangle mesh, casts, momentum and energy when a compound hits a ball, spin about a principal axis |
| `numen.physics.constraints` | 34 | cone-twist swing stopping at both elliptical spans and the twist limit, the anchor held while hitting them, energy kept inside the limits and only lost to joint friction, a drive to a target swing; six-axis cantilever holding with its weight and moment as the reported force and torque, a one-axis-free pendulum period within 1.5 %, a sloping limited rail, a 1 Hz spring drive's period, velocity and torque-limited drives; breaking under weight and under a load at a beam's tip, the break event, and the freed body falling |
| `numen.physics.vehicle` | 21 | a parked car's springs each compressed by a quarter of its weight over the rate, the loads summing to the weight, no creep; full throttle within the grip, through the gears to motorway speed without passing the rev limit, driving straight; braking from 20 m/s with the deceleration the tyres allow and staying stopped; a steady turn within the grip, leaning, and leaning less with anti-roll bars; the handbrake holding on a ten-degree slope and rolling in neutral as gravity and rolling resistance allow; a drop damped without bottoming; bit-identical drives |
| `numen.physics.ragdoll` | 23 | bones, joints and a person's mass from a test skeleton, capsules from joint to child, reading back the build pose, automatic bones; a fall onto the floor that never gains energy, never sinks, keeps its joints together and its limits, and comes to rest lying down; the skeleton following the bodies; a powered ragdoll bending its elbow and knee to an animation with its momentum unchanged; bit-identical falls |

### Stress test

2000 bodies (spheres, boxes, capsules and hulls, a quarter each) are dropped in 20 layers into a 12 m by 12 m box with walls and simulated for 600 steps (10 s). The test checks that no body leaves the box or falls through the floor, that the pile settles (its top under 6 m) and falls asleep, and that the processor time per step stays within a mean of 50 ms and a worst step of 250 ms. It measures processor time (`std::clock`) as well as wall time, because the build machine is often shared.

Measured on an Apple M4 (10 cores) with Apple clang 21 at `-O2`, while the machine was heavily loaded by other builds (load average 60 to 140), so these figures are pessimistic:

| | mean | median | 95th percentile | worst |
| --- | --- | --- | --- | --- |
| processor time | 26 ms | 32 ms | 42 ms | 51 ms |
| wall time | 37 ms | 35 ms | 90 ms | 239 ms |

At the peak there are about 41,000 cached pairs, 6,600 touching pairs and 10,300 contact points, all 2000 bodies awake in one island; the pile falls asleep after about 8 seconds, after which a step costs about 1 ms. Roughly half of an awake step is the narrow phase and half the solver.

## Not done

- Internal edges of meshes and heightfields are handled only by normal snapping, not by adjacency information.
- No scaled shapes, no soft bodies or cloth.
- No gyroscopic term in the angular integration.
- Continuous collision is linear only; fast-spinning thin bodies can still tunnel.
- Single-threaded: islands and constraint colouring are not yet used for parallelism.
- The character controller does not push dynamic bodies or ride moving platforms.
