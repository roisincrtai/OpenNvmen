# Animation

The animation module, `numen_animation` in `src/numen/animation`, turns clips of keyframes into poses of a skeleton, blends and layers them, runs them through state machines, corrects them with inverse kinematics, and produces the matrices a GPU needs to skin a mesh. It depends only on `numen_core`.

## Skeletons and poses

A `Skeleton` is a list of joints, each with a name, a parent index, a rest transform and an inverse bind matrix. Parents come before their children (`ordered()`), so every pass over a skeleton is one loop from the root down. `bindToRestPose()` sets the inverse bind matrices from the rest pose.

A `Pose` is one local `Transform` per joint. `modelMatrices` gives each joint's matrix in the skeleton's model space; `modelTransforms` gives the same as position, rotation and scale, which is what the solvers use (they assume uniform scale along a chain).

## Clips and sampling

A `Clip` has a duration, joint tracks, morph weight keys and named events. Each joint track has separate translation, rotation and scale keys, and an empty channel leaves the pose's value alone, so a clip can animate any subset of a skeleton.

Keys are interpolated in one of three ways, matching glTF:

- **step:** the value of the last key at or before the time;
- **linear:** straight lines for vectors and weights, spherical interpolation along the shorter arc for rotations;
- **cubic spline:** Hermite curves where each key stores an in-tangent, a value and an out-tangent, and tangents are scaled by the length of the segment. Rotations are normalised after interpolation.

Times before the first key take the first value, times after the last key the last. `clipTime` wraps time for looping clips and clamps it for clips played once.

`clipEvents(clip, from, to, loop)` lists the events whose times fall in `[from, to)`, across any number of loops; for a clip played once, an event at the very end fires when the end is reached.

## Root motion

`rootMotion(clip, joint, from, to, loop)` gives the change of the root joint's translation and rotation between two times, counting whole loops, so a character walking over a loop's end keeps going instead of jumping back. `stripRootMotion` pins the root to its starting point on the ground plane, keeping its height, so that the movement can be applied to the character's entity instead of the pose. A state machine with `setRootMotion(joint)` does both, weighting the motion of every clip it plays, and `takeRootMotion()` hands over what has accumulated.

## Blending and layers

- `blendPoses(a, b, t, out, mask)` mixes two poses, per joint scaled by an optional `BoneMask`.
- `blendPoses(poses, weights, out)` mixes any number of poses with normalised weights; rotations are summed in one hemisphere and normalised.
- `makeAdditive(pose, reference)` stores the difference of a pose from a reference (translation difference, rotation relative to the reference, scale ratio); `applyAdditive(base, delta, weight, mask)` adds it to another pose, for leaning, breathing or aiming on top of locomotion.
- `BoneMask::branch(skeleton, joint)` covers a joint and all its descendants, such as an upper body.

## Blend spaces

`BlendSpace1D` places motions along one parameter and gives linear weights between the two neighbours of a value, holding the end motions outside the range.

`BlendSpace2D` places motions on a plane and uses gradient band interpolation: for each sample, the weight is the smallest, over all other samples, of how far the point is from the other sample along the line between them, clamped to [0, 1]; then the weights are normalised. At a sample point its own motion has weight one and all others zero, the weights change continuously, they are never negative and they sum to one everywhere, inside and outside the samples, with no triangulation to build or rebuild.

Motions in a blend space play in step: they share one normalised time, and the blend's length is the weighted mean of the clips' lengths.

## State machines

A `StateMachine` owns clips, states and transitions, and float, bool and trigger parameters.

- A state plays a single clip, a 1D blend space or a 2D blend space, with a speed and a loop flag.
- A transition goes from one state, or from any state, to another, when all its conditions hold (greater, less, true, false, or a trigger) and, if it has an exit time, once the state's normalised time has reached it. It cross-fades over its duration; a duration of zero switches at once. Triggers are used up by the transition that takes them.
- Transitions are tried in the order they were added, once per update, and not during a cross-fade.
- `update(dt)` advances time; `evaluate(skeleton, pose, weights)` gives the pose and morph weights, blending the two states during a fade.
- Events: entering and leaving states, and the events of each state's dominant clip, are kept until `takeEvents()`.

## Inverse kinematics

- **Two-bone** (`solveTwoBone`): for an upper joint, a lower joint and an end, finds the elbow position from the law of cosines and bends it towards a pole, or keeps its current bend when no pole is given, then turns the two joints so the end reaches the target. The target is clamped to the reachable distance, so an unreachable target gives a straight limb pointing at it, and the function reports whether the target was reached. A weight blends the result with the input pose.
- **FABRIK** (`fabrik` on points, `solveFabrik` on a skeleton chain): alternate backward and forward passes along the chain, keeping each segment's length and the root fixed, until the end is within a tolerance of the target or an iteration limit is reached. A target beyond the chain's length gives a straight chain towards it. The joint rotations are then found bone by bone with the shortest rotation from the old direction to the new one.

## Skinning and morph targets

`skinningPalette` multiplies each joint's model matrix by its inverse bind matrix. `packPalette` writes it for the GPU as three rows of four floats per joint (48 bytes), a layout that fits a uniform or storage buffer on both Metal and OpenGL; `normalPalette` gives the inverse transposes for normals. `skinPosition`, `skinNormal` and `skinPositions` do the same work on the processor, for tests, picking and physics. `applyMorphTargets` adds weighted position or normal offsets to a base mesh, and `blendMorphWeights` mixes weight sets.

## Tests

`tests/animation/animation_tests.cpp` checks, against values worked out by hand:

- model matrices and transforms, the identity palette in the bind pose, inverse transforms and shortest rotations;
- step, linear and cubic sampling, including a cubic spline that reproduces a known cubic polynomial exactly, rotation interpolation at constant angular speed and along the shorter arc, and morph weights;
- looping, clamping, events across loop ends, root motion over several loops and across a loop's end;
- two-pose, masked, weighted and additive blending;
- 1D and 2D blend space weights at samples, between samples and everywhere on a grid;
- a state machine with idle, a locomotion blend space and a jump, through conditions, a cross-fade checked half way, triggers, exit times, clip events and root motion;
- two-bone IK reaching targets with and without a pole, under a rotated parent, unreachable targets and zero weight; FABRIK on points and on a five-joint chain;
- skinning a two-bone arm, the packed GPU palette, normals under non-uniform scale, weight normalisation and morph targets.

## Not done yet

- Compressed clips (quantised rotations, key reduction) and a clip cache that remembers the last key per track.
- Vertex animation textures, timelines for cut scenes, and IK constraints (joint limits, twist distribution).
- Running many characters on the job pool once core has one.
