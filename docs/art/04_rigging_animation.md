# 04 - Rigging, skinning and animation handbook (Jack, BioShock co-op mod)

Who this is for: the people who build our characters by driving Blender 5.3 from Python
(`D:\Steam\steamapps\common\Blender\blender.exe -b --factory-startup --python ...`, or the Blender MCP), and the
people who write `src/body.cpp` / `src/render.cpp`. It goes from basics to expert level. Where it says "our setup"
it means the code as of v0.13.0 (`tools/jack/jack_model.py`, `tools/jack/build_jack.py`, `src/body.cpp`).

Units: our files use Unreal units (uu). Jack's file says about 94 uu per metre, so **1 uu is about 1 cm** and you
can read every "cm" below as "uu" with ~6 % error. Authoring frame in `jack_model.py`: facing +X, character's left
= +Y, up = +Z, soles at z = 0.

Contents

- 0. Our situation in one page (read this first)
- 1. Skeleton design for a game human
- 2. Topology for good deformation
- 3. Skin weighting and skinning maths
- 4. Corrective shape keys (pose-space deformation) and how to run them in our renderer
- 5. Clothing: the knit sweater and the slacks
- 6. Face rigging (brief)
- 7. Animation principles, retargeting and procedural layers
- 8. Validation: test poses and automated checks
- 9. Doing it all from Blender Python (verified against the bundled Blender 5.x API docs)
- 10. Quality checklist and the top amateur mistakes
- Appendix A. Sources
- Appendix B. Glossary

---------------------------------------------------------------------------------------------------------------------

## 0. Our situation in one page

### 0.1 How Jack moves today

1. A hidden probe splicer measures the splicer skeleton's **rest pose** once (73 Biped-named bones; A-pose, arms
   ~23 degrees down, palms down).
2. Each frame, for every one of our 52 bones that has a splicer bone of the same name:
   `delta_i = G_now_i * (R_actor * Rest_i)^T` - the bone's **world rotation change from rest** (`BoneDelta`).
3. Positions are rebuilt from **our own** bind offsets, parent first: `pos_i = pos_p + delta_p * (bindW_i - bindW_p)`.
   The pelvis goes where the splicer's pelvis is.
4. Upper body (Spine1 and up) can be nlerp-blended towards a second stand-in that plays aim / fire / reload; then a
   view-pitch rotation is spread over the spine (30 % / 60 % / 100 % from the neck up with a weapon, head-only without).
5. Skin matrix per bone `M_i = [delta_i * R_actor | delta_i * (loc - bindW_i) + pos_i]`; vertices are linear-blend
   skinned with up to 4 weights (8-bit, sum forced to 255).

This is a good design. World-space deltas mean **bone axis conventions and rolls do not matter at runtime**: we never
have to convert 3ds Max Biped local axes (bone length along X) into Blender's (bone length along Y). The price is that
everything that is not a straight copy - twist bones, helper bones, correctives, foot IK, posture fixes - must be
computed by us (sections 3.6, 4.4 and 7.6 give exact formulas).

### 0.2 Why the body looks stiff and deforms poorly (findings from reading the code)

These are concrete, in order of how much they hurt:

| # | Finding (file) | What you will see | Fix (section) |
|---|---|---|---|
| 1 | The body is **separate, interpenetrating tubes** (torso, arms with open ends pushed into the torso, legs, neck, head shell, hair shell, hands, fingers, shoes) - `tube(...)` calls in `jack_model.py`. No vertices are shared at shoulder, hip, neck, wrist. | Gaps and visible tube ends when the arm lifts or swings back, hard "doll" seams, no flowing shoulder or buttock. Bone-heat auto weights would also fail on it. | One continuous mesh (2, 9.3), or a voxel-remeshed proxy for weights (3.4). |
| 2 | **Too few edge loops at the knees and elbows**. Leg rings: `th, th+14, th+30, ca-1, ca+12, ...` - only **one** ring near the knee and the next ones are 13-15 uu away. Arm: `fa-2, fa+3` - two rings in 5 uu, then 7 uu gaps. | Knee bends at a single crease line, collapses to a thin hinge at crouch; elbows look like a bent pipe. | 3-5 loops per hinge joint (2.2). |
| 3 | **Weights are a linear ramp over a tiny window** (`chain_weights(blend=3-4 uu)`), the same on the inside and outside of every joint. | Sharp creases, loss of volume, inside of elbow/knee intersecting itself. | Per-joint weight recipes (3.5). |
| 4 | **No twist distribution.** The forearm has no twist bone; the wrist ring and cuff are 100 % `Hand`. All of the splicer's forearm roll (pronation/supination, up to ~170 degrees total) happens at the wrist. Likewise all upper-arm twist hits the shoulder. | Candy-wrapper pinch at the wrist and cuff, the shoulder/deltoid twisting with the arm. | Runtime twist bones (3.6) - no game data needed. |
| 5 | **No correctives / helper bones.** | Shoulder flattens at arms-up, armpit collapses, buttocks flatten in a crouch, knee and elbow lose their points. | Helper bones (1.6) + pose-driven correctives (4). |
| 6 | **Anatomy of pivots**: spine pivots sit in the middle of the torso depth (`x 1.0-1.85` while the back surface is at about `x -9`); the head pivot is at chin height (`bip01_head z 147.75` vs ear level ~158). | Torso bends like a rubber hose instead of curling around the backbone; nods swing the whole head forward from the chin instead of rocking on the top of the neck. | Pivot table (1.2). Check each against the splicer's motion before changing (7.3). |
| 7 | **The splicer's character comes along.** Splicer animations are deliberately hunched, twitchy and crazy. A world-delta copy reproduces that posture on Jack. | Jack moves like a splicer. | A posture layer in local space (7.6.3). |
| 8 | **Proportion differences are not compensated** (pelvis placed at the splicer's pelvis, our own leg lengths). | Feet float/sink and slide whenever leg length or hip width differ. | Pelvis height scaling + two-bone foot IK (7.5). |

Fix order we recommend: (a) one continuous mesh with proper loops, (b) proper weights, (c) runtime twist bones,
(d) foot IK + pelvis scaling, (e) posture layer, (f) helper bones, (g) 6-12 corrective shapes, (h) optional dual
quaternion skinning on shoulders/hips. Each step is visible on its own and testable with section 8.

---------------------------------------------------------------------------------------------------------------------

## 1. Skeleton design for a game human

### 1.1 Basics: what a bone is

- A **bone** is a coordinate frame (position + orientation) in a hierarchy. In Blender it has a head (pivot), tail
  (only gives direction and length), and **roll** (rotation about the head->tail axis). Its local Y axis points
  head->tail; roll decides where X and Z point. Manual:
  https://docs.blender.org/manual/en/latest/animation/armatures/bones/structure.html and
  https://docs.blender.org/manual/en/latest/animation/armatures/bones/properties/transform.html
- **Bind pose / rest pose**: the pose the mesh was modelled and weighted in. The skin matrix of a bone is
  `current_world * inverse(bind_world)`; at rest it is the identity, so the mesh does not move.
- **Deform bones** carry weights. **Helper bones** (twist, corrective) are also deform bones but are driven by
  code instead of animation. **Control bones** (IK targets, poles) exist only in Blender and are never exported.
- **The only thing the mesh cares about is where each pivot is and which vertices follow it.** The tail, the
  length and (for us) the roll matter only for authoring, IK and twist decomposition.

### 1.2 Where the pivots go (anatomy)

Joints rotate around bony landmarks that sit **inside** the flesh, almost never at the surface or at the middle of
the silhouette. Place pivots from the front view AND the side view. Measurements are for an adult man ~180 cm;
scale proportionally.

| Joint | Real pivot | Front view | Side view | Common mistake |
|---|---|---|---|---|
| Pelvis / root of hips | Between the hip joints | Midline, level with the hip joints (about the top of the greater trochanter, ~8-10 cm below the top of the iliac crest) | Mid-depth of the pelvis | Put at the belly button: hips swing like a pendulum. |
| Hip (Thigh) | Centre of the femoral head | ~8-9 cm from midline (hip centres ~17-18 cm apart). Level with the groin crease's highest point / top of the greater trochanter | Slightly in front of mid-depth | Too wide (out at the trochanter bump) - legs swing from the outside of the hip. Jack: `y = 10.5`, a bit wide - verify against the splicer. |
| Knee (Calf) | Between the femoral condyles, ~1-2 cm above the joint line (just above the bottom of the kneecap) | Centre of the leg | **Behind** the centre: about 55-60 % of the way from front to back | In the middle of the kneecap: the kneecap slides into the thigh at a bend. |
| Ankle (Foot) | Talocrural axis, just below the ankle bones (malleoli) | Centre between the malleoli | Middle of the ankle, about 5-7 cm in front of the back of the heel, ~7-9 cm above the floor | At the top of the foot: the heel slides. |
| Ball (Toe0) | Metatarsophalangeal joints (ball of the foot) | Centre of the forefoot | About 70-75 % of foot length from the heel, ~2-3 cm above the floor | At the toe tips. |
| Spine bones (lumbar, thoracic) | Vertebral bodies | Midline | **Back third** of the torso depth: lumbar ~5-7 cm in front of the back skin, thoracic ~4-6 cm | Centre of the torso (ours): bends crush the belly and stretch the back equally, looks rubbery. |
| Spine split | Typical game spine: pelvis (sacrum), Spine (L3-L4), Spine1 (T12-L1, bottom of ribs), Spine2 (T6-T7, middle of chest) | Midline | Follow the S-curve: lumbar curves forward, thoracic back | Even spacing on a straight vertical line. |
| Neck base | C7/T1 - the bump at the back of the neck | Midline | Near the back: ~3-4 cm in front of the back skin at shoulder-top height | At the front of the throat. |
| Head | Atlanto-occipital joint (top of the neck) | Midline | Just in front of and below the ear canal, roughly earlobe height, behind the jaw hinge | At the chin (ours, `z 147.75`) or at the centre of the skull. |
| Jaw | Temporomandibular joint | ~1 cm in front of the ear canal, both sides; one bone on the midline is fine | Level with the ear canal's bottom | At the mouth corners: the chin swings up into the nose. |
| Eyes | Centre of the eyeball (eyeball ~24 mm diameter) | Pupil line | ~12 mm behind the cornea | On the eyelid surface: iris slides off the ball. |
| Clavicle | Sternoclavicular joint | ~2 cm from midline at the top of the sternum (jugular notch) | **Front** of the body | At the side of the neck. (Biped puts the clavicle start near the neck - fine for matching, but our weights must still treat the collarbone as front-of-chest.) |
| Shoulder (UpperArm) | Centre of the humeral head | ~4-5 cm below the top of the shoulder (acromion), inside the deltoid, ~17-20 cm from midline | Slightly in front of mid-depth | At the top of the shoulder mesh: the deltoid tears at arms-up. |
| Elbow (Forearm) | Trochlea of the humerus | Centre of the arm | **Back** of the centre, ~2/3 towards the olecranon; ~1-2 cm above the inside crease line | In the middle of the elbow crease: forearm intersects biceps early. |
| Wrist (Hand) | Between radius and carpals | Centre of the wrist | Mid-thickness, at the palm-side crease nearest the hand | In the middle of the palm. |
| Thumb (Finger0) | Carpometacarpal joint (base of the thumb, near the wrist) | - | Palm side | At the visible thumb knuckle: the thumb cannot oppose. Jack's Finger0 is near the wrist - good. |
| Finger MCP (Finger1/2/3/4) | Knuckle heads | Knuckle line (a curve, not straight; little finger lowest) | ~1 cm behind the palm crease, closer to the back of the hand | At the web of the fingers (one segment too far). |
| Finger PIP/DIP | Centres of the joints, at the side crease lines | Centre | Slightly towards the back (knuckle side) | At the palm-side creases. |

Rules of thumb:

- **Hinge joints (elbow, knee, finger joints) need a tiny bend in the rest pose** (2-5 degrees) in the direction they
  bend, so IK solvers and humans see the bend plane. Jack's elbows and knees already have it.
- **The bend plane** of a limb is the plane through shoulder-elbow-wrist (hip-knee-ankle). The hinge axis is the
  normal of that plane. Keep it consistent left/right (mirror).
- Make left and right exact mirror images (we already do in `build_skeleton`).

### 1.3 Orientation (roll) conventions

- **Blender**: bone length along +Y; set roll so +X is the main bend axis for hinges ("X axis = flexion") is a
  common convention; Rigify puts Z towards the back/front consistently. The tools: `EditBone.align_roll(vector)`
  (points the bone's Z axis at `vector`), `bpy.ops.armature.calculate_roll(type='POS_X' | 'GLOBAL_POS_Z' | ...)`,
  `EditBone.roll`, and `EditBone.matrix` for a whole frame at once.
- **3ds Max Biped**: bone length along +X; Y/Z vary by part. Unreal-style skeletons also run X along the bone.
- **For us**: our runtime uses world-space deltas, so **rolls never reach the game**. We still need consistent rolls
  in Blender for: weight-painting tools, IK previews, the swing-twist decomposition (twist axis = bone direction),
  and drivers on corrective shapes. Use: Y along the bone, X = hinge axis (positive rotation = flexion), mirrored
  rolls on the right side (Blender's `Symmetrize` does this for you, but see the naming note in 9.1).
- **Test**: rotate each hinge bone +60 degrees about local X in pose mode - every elbow, knee and finger must bend
  the natural way, both sides. If one bends backwards, its roll is 180 degrees off.

### 1.4 Matching a target skeleton (3ds Max Biped) for clean retargeting

Our skeleton must be **topologically identical** to the source where it matters (same names, same parents) and
**rest-pose compatible** (same pose, same bone directions). It does not need the same lengths.

Biped facts that matter:

- Biped hierarchy: `Bip01` (centre of mass, often a separate root) -> `Pelvis` -> `Spine` -> `Spine1` -> `Spine2`
  (-> `Spine3`) -> `Neck` -> `Head`. **Clavicles are children of the Neck** (not of the top spine bone), thighs are
  children of the Pelvis (in some exports of `Spine`). Our file already copies this (`Bip01_S_Clavicle` parent
  `bip01_neck`).
- Biped can have optional **twist links**: `ForeTwist`, `UpperArm twist`, `Thigh twist`, `Calf twist` (Biped
  "Structure" rollout), plus `Ponytail`, `Prop1-3`, `Toe` segments and a `Footsteps` object.
  The standard Biped body we copy has exactly 52 bones; the splicer has **73**, so 21 extra bones exist. **Action:
  log the full list (MeasureRest already walks them) and look for `ForeTwist`/`Twist`, `Jaw`, `Eye`, prop bones.**
  If the splicer has forearm twist links we can map our twist bones directly; if not, we synthesise them (3.6).
- Biped's rest pose for game export is whatever the artist left; for the splicer it is a relaxed A-pose with arms
  ~23 degrees down, palms down (measured, `docs/analysis_and_plan.md`).

Rest-pose compatibility check (do this every time the skeleton changes; write it as a dev log in `body.cpp` or a
Blender script fed with the logged splicer rest pose):

```
for every mapped bone i with a child c:
    our_dir  = normalize(bind[c]  - bind[i])              # our rest direction, actor frame
    src_dir  = normalize(rest.pos[c'] - rest.pos[i'])     # splicer rest direction
    angle_i  = acos(dot(our_dir, src_dir))                # want < 3-5 degrees
```

Why it matters with world deltas: the delta rotates our bone exactly as it rotated the splicer's, so a constant
direction offset of `angle_i` is carried through every pose (it does not grow, because rotations keep angles). But
(a) contacts drift: hands that meet on a two-handed weapon in the splicer's skeleton miss each other on ours, and
(b) **twist about the splicer's bone axis becomes partly swing about ours** - error is about
`twist_angle * sin(angle_i)`. At 10 degrees of misalignment a 90-degree forearm roll produces ~16 degrees of
unwanted swing. Keep the directions matched; change proportions by changing **lengths along the same directions**.

### 1.5 Twist (roll) bones

The forearm has two bones (radius and ulna); pronation rolls the radius around the ulna, so the skin twists
**gradually** from elbow (no twist) to wrist (full twist). The upper arm twists at the shoulder and the twist fades
down the arm. A single bone per segment puts all twist at one joint, and linear blend skinning collapses it (the
candy wrapper, 3.2).

Standard game setup (Unreal mannequin, Rigify DEF bones, Biped twist links):

- Forearm: 1-2 twist bones (`lowerarm_twist_01` at ~50 %, optionally `_02` at ~75 %). Twist bone k takes
  `t_k` of the hand's twist about the forearm axis: e.g. 0.33 / 0.66, or one bone at 0.5.
- Upper arm: 1 twist bone near the shoulder that **counter-rotates** (takes 0-30 % of the upper-arm twist, i.e. stays
  mostly still) so the deltoid does not twist with the arm; a second at mid upper arm with ~50 %.
- Thigh: 1 twist bone near the hip (counter-twist, like the upper arm) - helps the buttock and crotch when the leg
  turns in or out.
- Calf: usually unnecessary for trousers; optional.

For us these are **virtual bones**: they have no splicer counterpart, they are computed from the mapped bones every
frame (3.6), they get weights like any bone, and they cost one extra skin matrix each.

### 1.6 Helper (corrective) bones

Cheap, robust volume fixes, all driven from joint angles in code. Each is a bone parented to the joint's parent
side, placed at the surface (or slightly inside), weighted to the region it fixes:

| Helper | Where | Driven by | Motion |
|---|---|---|---|
| Elbow (olecranon) | Back of the elbow, child of upper arm | Elbow bend angle | Moves out/back as the elbow bends: keeps the bony point. |
| Elbow inner / "half-angle" | At the elbow pivot | Elbow angle | Rotates 50 % of the elbow bend: the crease skin follows half way and does not collapse. |
| Knee (patella) | Front of the knee | Knee angle | Slides forward/down to keep the kneecap; inner half-angle bone like the elbow. |
| Glute | Lower buttock, child of pelvis | Hip flexion | Moves back/down as the thigh lifts (crouch, sit) so the buttock rounds instead of flattening. |
| Deltoid (front/back) | On the shoulder, child of clavicle | Arm swing direction | Rotates a fraction of the upper-arm swing; pushes out at arms-forward/up. |
| Pectoral / lat | Front/back of armpit | Arm elevation | Keeps the armpit edges from collapsing. |
| Wrist half-angle | At the wrist | Wrist flex | 50 % of wrist bend. |
| Neck/trapezius | Shoulder top | Clavicle elevation | Bulges the trapezius when shoulders shrug. |

The "half-angle" bone is the cheapest big win: `helper_rot = slerp(parent_rot, child_rot, 0.5)`, placed at the
pivot, weighted to a 2-4 cm band on both sides of the crease.

### 1.7 Bone count budget

Body: ~22 core + 10 per hand (fingers can be 15) + 4-8 twist + 4-10 helpers = 50-70. We have 52 now; adding 4
forearm twist (2 per arm), 2 upper-arm twist, 2 thigh twist, 4 half-angle (elbows, knees), 2 glutes = 66.
That is nothing for a GPU (66 x 3x4 floats per body).

---------------------------------------------------------------------------------------------------------------------

## 2. Topology for good deformation

Deformation quality is decided by the mesh before any weight is painted. Reference: Polycount wiki "Limb
Topology" (http://wiki.polycount.com/wiki/Limb_Topology) and its Shoulder Topology section; Blender Artists /
Polycount threads linked in Appendix A.

### 2.1 Principles

1. **One continuous, manifold surface** where skin stretches across a joint. Separate pieces are only OK where
   something is rigid or naturally separate (eyes, teeth, hair cards, a watch, the shoe if the trouser hem
   overlaps it). Shoulder, hip, neck and wrist must be continuous.
2. **Edge loops run around joints** (perpendicular to the bone) so the mesh can fold. Loops along the length
   (rings of ~16-24 vertices round a limb at our scale) give the silhouette.
3. **Density where it bends, not where it doesn't**: forearm and shin need few loops; elbows/knees need many.
4. **Quads, even spacing, no long thin triangles** at joints. Poles (vertices with 3 or 5 edges) away from
   the crease lines (put them on the side of the elbow, the front of the shoulder or under the armpit, not on the
   crease).
5. **Model in the bind pose** (A-pose, arms ~23 degrees down to match the splicer). Model the elbow and knee with a
   slight bend. Fingers slightly curled and spread.

### 2.2 Per joint

**Elbow / knee (hinges)**: 3 loops minimum: one on the pivot, one each ~3-4 cm above and below. 5 is better. Make
the loops **wedge-shaped**: closer together on the inside of the bend (they compress) and wider on the outside (they
stretch). A diamond or "elbow patch" (a loop that goes round the olecranon/kneecap) keeps the point. Jack's legs
have one ring near the knee - change to e.g. rings at `ca-6, ca-3, ca, ca+3, ca+6` (along the bone), and the arms to
`fa-5, fa-2.5, fa, fa+2.5, fa+5`.

**Shoulder (hardest)**: the arm does not attach like a tube into a box. The loops must:
- run **around the deltoid** from the front of the armpit over the shoulder to the back of the armpit;
- run **through the armpit** connecting the front (pectoral) and back (latissimus) edges - the armpit is a
  "saddle" with one or two loops that stretch when the arm lifts;
- connect the clavicle and trapezius loops to the neck.
At least 3 loops around the shoulder ring, plus 2 in the armpit. 20-24 vertices around the upper arm.

**Hip and buttock**: loops around the top of the thigh following the groin crease in front and the buttock crease
(gluteal fold) behind. The gluteal fold must be its own loop so it can open in a crouch.

**Wrist**: 2-3 loops; the forearm needs 3-5 evenly spaced loops so twist can spread along it (twist bones need
geometry to twist).

**Neck**: 3-4 loops between the collar line and the jaw; the sweater collar sits over the lowest.

**Fingers**: 3 loops per knuckle (one on the pivot), 8 vertices round a finger at our scale; palm loops that
continue into each finger.

**Spine/torso**: loops roughly every 3-5 cm horizontally; ribcage region can be sparser, the waist needs more
(it bends).

### 2.3 Volume preservation in the mesh

- Give flesh somewhere to go: the inside of a bend needs enough loops so the compressed skin folds instead of
  passing through itself; the outside needs enough to stretch without triangles getting long.
- Avoid deep concavities at the crease in the rest pose (they self-intersect first).
- Budget: Jack is seen at third-person distances. 12-20k triangles for the body is plenty; the head can take
  another 4-8k.

### 2.4 Building it in our pipeline

`jack_model.py` builds lofted tubes. That is fine for limbs alone but cannot make a shoulder or hip. Options:

1. **Keep the loft code for shapes, then join in Blender**: build the tubes, `Voxel Remesh` or `Boolean Union` them
   into one shell, then retopologise with a **Shrinkwrap**-ed quad template (scripted). Good for a one-off.
2. **Skin modifier base mesh** (a vertex skeleton with radii -> quad mesh with joints) then subdivide once and sculpt
   (scripted with `bpy.ops.object.skin_root_mark`, `modifiers.new(type='SKIN')`). Gives continuous topology at the
   shoulder/hip automatically, but loops at joints need tuning.
3. **Write a proper quad template once** (by hand in Blender or a script that emits a fixed grid layout per body
   region with welded seams) and fit it to new proportions by moving vertices. Best for a product: all versions
   share topology, so weights, UVs and correctives carry across (retopo once, reuse forever).

Whatever you choose, keep the vertex order stable after weights and shape keys exist (shape keys are per-vertex
index).

---------------------------------------------------------------------------------------------------------------------

## 3. Skin weighting and skinning maths

### 3.1 Linear blend skinning (LBS) - what our shader does

```
v' = sum_i w_i * (M_i * v)        with sum_i w_i = 1,  M_i = current_i * inverse(bind_i)
n' = normalize( sum_i w_i * R_i * n )   (R_i = rotation part; fine for rigid bones)
```

It averages **positions** produced by rigid transforms. Averaging rotations linearly is not a rotation: the
averaged matrix shrinks. Two classic artifacts:

- **Elbow collapse / volume loss**: at a 90-150 degree bend, a vertex weighted 50/50 lands on the chord between its
  two rigidly moved positions, inside the arm. The joint gets thin and pinched.
- **Candy wrapper**: twist one bone 180 degrees about its axis; a 50/50 vertex averages two points on opposite sides
  of the axis and lands **on** the axis. The limb shrinks to a point like a twisted sweet wrapper.

### 3.2 Dual quaternion skinning (DQS)

Kavan et al. 2008, https://users.cs.utah.edu/~ladislav/kavan08geometric/kavan08geometric.html (project page
with code and limitations: https://users.cs.utah.edu/~ladislav/dq/). Blend the bones' rigid transforms as **unit dual
quaternions**, normalise, then apply: the result is always a rigid transform, so no shrinking and no candy wrapper.

Trade-offs:
- **Bulges** on bends (the elbow/knee outside balloons a bit, the inside bulges out).
- Does not support non-uniform scale (we have none - all our skin matrices are rigid, so DQS is valid for us).
- Needs an antipodality check: flip each quaternion to the same hemisphere as the first influence.
- Blender: Armature modifier "Preserve Volume" (`ArmatureModifier.use_deform_preserve_volume`) is DQS. The manual
  notes the gap/discontinuity near 180 degrees:
  https://docs.blender.org/manual/en/latest/modeling/modifiers/deform/armature.html

Our renderer can do both: compute LBS and DQS positions in the vertex shader and blend with a per-vertex factor
`k` (stored in a spare vertex byte): shoulders/hips/upper-arm twist zone `k = 1`, elbows/knees `k = 0-0.3`,
everything else 0. This is the "weight-blended" approach Maya offers. Shader sketch (HLSL-like):

```hlsl
// bone data: per bone a unit quaternion q (rotation) and a dual part d = 0.5 * t * q  (t = translation as pure quat)
float4 q0 = Q[i0], qa, qd = 0, qr = 0;
[unroll] for (int k = 0; k < 4; ++k) {
    float4 q = Q[idx[k]], d = D[idx[k]];
    float s = (dot(q, q0) < 0) ? -w[k] : w[k];      // antipodality
    qr += s * q; qd += s * d;
}
float len = length(qr); qr /= len; qd /= len;
float3 pos_dq = v + 2 * cross(qr.xyz, cross(qr.xyz, v) + qr.w * v)          // rotate
              + 2 * (qr.w * qd.xyz - qd.w * qr.xyz + cross(qr.xyz, qd.xyz)); // translate
float3 pos = lerp(pos_lbs, pos_dq, dqFactor);
```

(Quaternions as `xyz = vector, w = scalar`; the CPU builds `Q, D` from our 3x4 skin matrices.)

Further reading: Le & Hodgins 2016, "Real-time Skeletal Skinning with Optimized Centers of Rotation"
(https://la.disneyresearch.com/publication/skinning-with-optimized-cors/) - precomputes a rotation centre per
vertex, removes both LBS shrinking and DQS bulging, same runtime inputs as LBS: a good upgrade later. Direct Delta
Mush (Le & Lewis 2019, EA SEED, https://www.ea.com/seed/news/siggraph2019-direct-delta-mush) - real-time version
of Delta Mush; heavier.

### 3.3 Automatic weights: bone heat vs envelopes

- **Bone heat** (`parent_set(type='ARMATURE_AUTO')`, "With Automatic Weights"): treats each bone as a heat source
  and solves heat diffusion over the surface (Baran & Popovic 2007, "Pinocchio",
  https://people.csail.mit.edu/ibaran/papers/2007-SIGGRAPH-Pinocchio.pdf). It needs a clean, closed, manifold,
  single-shell mesh. Manual: https://docs.blender.org/manual/en/latest/animation/armatures/skinning/parenting.html
- **Envelopes** (`ARMATURE_ENVELOPE`): capsule distance around each bone. Predictable, blind to the surface (an arm
  envelope will grab nearby ribs).

Bone heat pitfalls (and fixes):
1. **"Bone Heat Weighting: failed to find solution for one or more bones"**: duplicate vertices, non-manifold
   edges, interior faces, intersecting separate shells (our current Jack!), or a mesh too small (heat solver
   tolerances). Fixes: merge by distance, delete interior faces, apply scale, temporarily scale the mesh+rig 10x,
   or use a proxy (3.4).
2. **Bleeding across gaps**: fingers grab neighbouring fingers, thighs grab each other, arms in A-pose grab the
   ribcage. Fix: separate the parts for weighting (fingers spread in the bind pose), or paint after.
3. **Helper/control bones grab weight**: only deform bones should be weighted - untick `use_deform` on everything
   else before auto weights.
4. **Too many influences and tiny weights**: always clean (< 0.01), limit to 4, normalise afterwards.
5. **Treat it as a first pass.** Every production rig repaints shoulders, hips, hands and neck.

### 3.4 Weight transfer from a proxy mesh

The best automatic method for messy or multi-piece meshes:

1. Make a **proxy**: join all body parts, `Voxel Remesh` (e.g. 0.8-1.5 uu voxels) -> a clean single closed shell.
   Optionally smooth it.
2. Run bone heat on the proxy (it now succeeds), clean, fix the shoulders/hips there once.
3. Transfer to the real meshes with the **Data Transfer** modifier: vertex data `VGROUP_WEIGHTS`, mapping
   `POLYINTERP_NEAREST` (interpolated from the nearest face - smooth) or `NEAREST` (fast), source layers `ALL`,
   destination `NAME`. Run "Generate Data Layers" (`datalayout_transfer`) first so the groups exist, then apply.
   Manual: https://docs.blender.org/manual/en/latest/modeling/modifiers/edit/data_transfer.html
4. Clean, limit, normalise, then hand-fix.

Also use this for clothes: transfer body weights onto the sweater/trousers (5.2), and for new versions of Jack that
share a template.

### 3.5 Manual weighting principles, joint by joint

General rules:
- **Paint in the pose**, not the rest pose: pose the joint at its worst angle (90-120 degrees) and paint while
  watching the shape. Then check rest and an intermediate angle.
- **Gradients, not steps.** Each joint has a transition band; its width sets how soft the crease is. Typical
  bands (half-width each side of the pivot): fingers 0.5-1 cm, wrist 2-3, elbow/knee 3-5, shoulder 6-10,
  hip 6-10, spine 6-8 between segments, neck 4-6.
- **Asymmetric bands at hinges**: on the inside of the bend keep the band **narrow** so the crease folds in one
  place; on the outside keep it **wider** so the skin stretches evenly over the point. (Our current code uses one
  symmetric 3-4 uu ramp everywhere.)
- **Smoothstep, not linear** ramps (`w = t*t*(3-2t)`) - no kinks at the band edges.
- **One "owner" per region**: everything far from a joint is 1.0 on its bone. Noise of 0.02 from distant bones
  makes surfaces swim.
- **Normalise** after every edit (the sum must be 1); **lock** finished groups while painting neighbours.
- **Mirror** weights from the finished side (script it - see the naming warning in 9.1).

Shoulder (the hardest joint):
- Deltoid cap: UpperArm ~0.6-0.8 at the top of the shoulder fading to Clavicle; the front and back of the
  deltoid follow the arm more than the top.
- Armpit: front edge (pectoral) blends Spine2 -> Clavicle -> UpperArm across ~8 cm; back edge (lat) blends Spine2
  -> UpperArm with a wide band so it stretches when the arm lifts. The side of the ribcage below the armpit belongs
  to the spine - **never give it UpperArm weight below about 4-5 cm under the armpit**, or the ribs fly with the arm.
- Clavicle bone owns the collarbone, the top of the shoulder near the neck and part of the trapezius.
- Arms-up poses cannot be fixed by weights alone: the scapula rotates (humerus : scapula elevation about 2 : 1
  above ~30 degrees, the "scapulohumeral rhythm"). If the splicer animation does not rotate the clavicle enough,
  add it procedurally (7.6.5), then use a corrective shape (4) for the deltoid/armpit.
- Upper arm twist: the shoulder region must be weighted to the **counter-twist** bone (3.6), not the main upper arm.

Elbow: 50/50 line at the pivot; inside band ~2-3 cm, outside ~4-5 cm; olecranon on the upper arm or an elbow helper;
half-angle helper over the crease. Forearm along its length: Forearm -> ForeTwist1 -> ForeTwist2 -> Hand so the
twist spreads (3.6 gives weights).

Wrist: hand = 1.0 from the wrist crease on; 2-3 cm band. The rib cuff of the sweater: weight it like the skin just
under it (twist bones), not 100 % hand.

Fingers: 50/50 at each joint crease; 0.5-1 cm band; the palm at the knuckle base blends Hand/finger1 over ~1 cm;
thumb base (thenar pad) blends Hand and Finger0 over a large area (it is a big muscle that moves with the thumb).

Hip: front (groin crease) narrow band; buttock wide band (pelvis -> thigh over ~10 cm, with a glute helper);
outside of the hip around the trochanter mostly thigh; the crotch blends both thighs and the pelvis - check with
legs spread and in a lunge. Thigh twist bone near the hip.

Knee: like the elbow; kneecap with a helper or on the thigh side; back of the knee narrow band.

Ankle: 2-3 cm band; shoe mostly rigid on Foot and Toe0 with a band at the ball crease (we already do this).

Spine: each vertebra band overlaps the next (Pelvis/Spine/Spine1/Spine2 smoothly, ~6-8 cm), weights follow the
bones' **height** (not distance), ribcage stiffer (Spine2 dominant from below the chest up). The belly blends
over a wider band than the back.

Neck/head: neck shared between Spine2 (base), Neck, Head (jawline down to mid-neck); trapezius between Neck,
Clavicle and Spine2. The head itself is rigid on Head (except the jaw, 6).

### 3.6 Runtime twist bones (formulas for body.cpp)

All rotations are our world deltas `D_i` (rotation from rest in the world frame, `D_i = G_i * (R_actor * Rest_i)^T`).
Rest-world vectors are `R_actor * bind`. Define:

```
local_i      = conj(D_p) * D_i             // child's rotation relative to its parent, in the rest-world frame
axis_i       = normalize(R_actor * (bind[child of i] - bind[i]))   // bone direction at rest, world
```

(`D_i = D_p * local_i`, so `local_i` acts on rest-world vectors before the parent's delta.)

**Swing-twist decomposition** of a unit quaternion `q = (w, v)` about a unit axis `a`:

```
p      = dot(v, a) * a
twist  = normalize((w, p))     // if |(w,p)| < 1e-6: twist = identity (pure 180-degree swing)
swing  = q * conj(twist)       // q = swing * twist
```

**Forearm twist bones** (twist comes from the wrist, measured about the forearm axis):

```
q_hand_local = conj(D_forearm) * D_hand
twist        = TwistAbout(q_hand_local, axis_forearm)
D_foretwist1 = D_forearm * slerp(I, twist, 0.33)     // bone placed at 33 % (or one bone at 50 %, factor 0.5)
D_foretwist2 = D_forearm * slerp(I, twist, 0.66)
// optional: remove the twist from the hand vertices' main bone? No - the hand keeps the full rotation.
```

Weights: vertices along the forearm ramp Forearm -> Twist1 -> Twist2 -> Hand by their parameter `t` along the
forearm (0 at elbow, 1 at wrist): e.g. Forearm `1-smoothstep(0,0.45,t)`, Twist1 peak at 0.33, Twist2 peak at
0.66, Hand from 0.85. The twist reaches the skin gradually; the candy wrapper disappears.

**Upper-arm counter-twist** (shoulder region should not twist with the arm):

```
q_ua_local  = conj(D_clavicle) * D_upperarm
twist       = TwistAbout(q_ua_local, axis_upperarm)
swing       = q_ua_local * conj(twist)
D_uatwist0  = D_clavicle * swing * slerp(I, twist, 0.0-0.2)   // at the shoulder: swing only
D_uatwist1  = D_clavicle * swing * slerp(I, twist, 0.5)       // mid upper arm
```

Note the axis: `axis_upperarm` must be in the **clavicle-relative rest frame**, which is exactly `R_actor*bind`
direction because `local` is expressed in the rest-world frame.

**Thigh counter-twist**: same as the upper arm with Pelvis -> Thigh.

**Half-angle helper** at a hinge: `D_half = D_parent * slerp(I, local_child, 0.5)`, position = the joint pivot.

Positions of virtual bones: the twist bones sit on the parent bone: `pos = pos_parent + D_parent * (bindW_bone -
bindW_parent)` (same formula the code already uses). Skin matrix: identical formula as for mapped bones.

Implementation note: the `.jbm` should carry a small **rule table** per virtual bone (type: `twist`, `counter`,
`half`, `helper`; source bones; factor; axis bone pair), so new rigs need no code change. Unmapped bones currently
copy the parent's delta (`delta[i] = delta[p]`); virtual bones replace that default.

Order: compute all mapped `D_i` first (including the upper-body blend and aim pitch), then the procedural layers
(7.6), then virtual bones, then positions and skin matrices.

### 3.7 Influences, quantisation, normalisation

- **4 influences** is enough for a body (even 2-3 almost everywhere). Our format already caps at 4.
- **Prune < 0.01-0.02**, then **renormalise**, then quantise to 8 bits, then fix the sum to 255 by adjusting the
  **largest** weight (we add the remainder to the first slot, which `W()` already sorts largest-first - correct).
- Sort influences by weight (largest first) so the shader can early-out and DQS uses the dominant bone for
  antipodality.
- After quantisation, check that no vertex lost its only influence (weights all zero -> vertex collapses to the
  origin). `keep_single=True` in Blender's Clean.

### 3.8 Smoothing

Blender: `vertex_group_smooth(group_select_mode='BONE_DEFORM', factor=0.5, repeat=n)` then normalise.
In numpy (our own tool): Laplacian smoothing on the weight matrix `W (V x B)`:
`W <- (1-a)*W + a * A_norm @ W` (A_norm = row-normalised vertex adjacency), 2-5 iterations, then prune/limit/
normalise. Smooth **only inside joint bands** (mask), never the "owner" regions.

---------------------------------------------------------------------------------------------------------------------

## 4. Corrective shape keys (pose-space deformation)

### 4.1 Idea

Lewis, Cordner & Fong 2000, "Pose Space Deformation" (https://www.scribblethink.org/Work/PSD/PSD.pdf; notes:
https://www.scribblethink.org/Work/PSD/PSD_WEBNOTES/PSDwebnotes.pdf). For a few key poses, sculpt how the skin
**should** look, store the difference from what skinning produces, and add it back (scaled by how close the
current pose is to the key pose) **before** skinning, in bind space:

```
v_bind'  = v_bind + sum_k s_k(pose) * Delta_k[v]
v_world  = Skin(v_bind')          // LBS / DQS as usual
```

Production uses: Unreal Pose Driver (RBF, drives curves/morphs from bone orientation,
https://dev.epicgames.com/documentation/unreal-engine/pose-driver-in-unreal-engine), MetaHuman RBF poses
(https://dev.epicgames.com/documentation/en-us/metahuman/authoring-rbf-in-maya), Blender drivers on shape keys
(https://docs.blender.org/manual/en/latest/animation/drivers/index.html; shape keys:
https://docs.blender.org/manual/en/latest/animation/shape_keys/index.html).

### 4.2 Which correctives Jack needs (priority order)

| Key | Joint, pose | Fixes |
|---|---|---|
| `corr_S_elbow_bend` | elbow 120 degrees | biceps/forearm contact bulge, crease fold, olecranon point |
| `corr_S_knee_bend` | knee 120 degrees | back-of-knee fold, kneecap shape (crouch!) |
| `corr_S_shoulder_up` | arm raised 150-170 degrees | deltoid flattening, armpit hole, sweater lifting |
| `corr_S_shoulder_fwd` | arm forward 90 degrees (aiming!) | back stretch, chest pinch, deltoid |
| `corr_S_shoulder_back` | arm back 45 degrees | chest stretch, shoulder blade bump |
| `corr_S_hip_flex` | thigh forward 90-110 degrees | groin crease, buttock rounding, trouser pull |
| `corr_S_wrist_flex` | wrist +/-60 | crease |
| `corr_spine_bend` | spine forward 30 | belly fold, sweater bunch |

(S = L and R; mirror the deltas with a topology-mirror map.) Aim poses are the most visible ones in our game (other
players see Jack aiming all the time): do `shoulder_fwd` early.

### 4.3 Pose readers (weight functions `s_k`)

All readers work on our world deltas via `local = conj(D_parent) * D_child` (3.6).

**Hinge angle reader** (elbow, knee, finger):

```
d_parent = D_parent * axis_parent_rest      // current parent bone direction
d_child  = D_child  * axis_child_rest
bend     = acos(clamp(dot(d_parent, d_child), -1, 1)) - rest_bend   // radians
s        = smoothstep(a0, a1, bend)          // e.g. a0 = 30 deg, a1 = 120 deg (the sculpted angle)
```

Shapes are **sculpted at a1**, so `s = 1` there. Values above a1 can be extrapolated (clamp at 1.2) or a second
shape added at 150 degrees ("in-between").

**Cone (swing direction) reader** for ball joints (shoulder, hip): read only the swing (twist does not matter for
most shoulder shapes):

```
dir  = conj(D_spine2) * D_upperarm * axis_upperarm_rest    // arm direction relative to the chest, rest-world frame
s    = smoothstep(cos(r_outer), cos(r_inner), dot(dir, target_dir))
```

`target_dir` is the arm direction in the sculpted pose (e.g. "up" = rest +Z, "forward" = rest facing axis);
`r_inner` ~10-15 degrees (full weight), `r_outer` ~60-90 degrees (zero weight).

**RBF reader** (several targets on one joint, smoothly sharing): with key directions `d_k` and a Gaussian
`phi(x) = exp(-(x/sigma)^2)`, solve once offline `Phi * c = I` (Phi_jk = phi(|d_j - d_k|)), then at runtime
`s_k = sum_j c_jk * phi(|dir - d_j|)`, clamp to [0,1] and optionally normalise to sum <= 1. Include the rest
direction as a target with no shape, so weights fall to zero at rest. With 3-5 targets per shoulder this is a
40-line function.

Smooth the reader output over time only if it buzzes (it should not; the inputs are already animation).

### 4.4 Evaluating correctives in our renderer

Data per shape `k`: sparse list of `(vertex index, delta position xyz, delta normal xyz)` in **bind space** (our
`.jbm` model space), plus the reader definition (type, bones, axis/target, a0/a1).

Runtime, per body per frame:

1. CPU: compute `s_k` (a few dozen flops each).
2. CPU: if any `s_k > 0.001`: `offset[v] = sum_k s_k * Delta_k[v]` over the sparse lists (each shape touches
   ~200-2000 vertices) -> write a dynamic `float3` offset buffer (position, and one for normals) with
   `D3D11_MAP_WRITE_DISCARD`. Bodies with all `s_k = 0` bind a zero buffer.
3. Vertex shader: `p = pos + offsetPos[vid]; n = normalize(nrm + offsetNrm[vid]);` then skin as usual.

GPU alternative (no CPU loop): store all shape deltas in one `StructuredBuffer` with a per-vertex `(first, count)`
range and the `s_k` in a constant buffer; loop in the vertex shader. Fine for < 16 shapes.

Normals: either store normal deltas (cheap, good enough) or recompute normals from the corrected mesh offline per
shape. Do not skip them - a corrective with stale normals shows as a lighting seam.

Correctives must be authored against **exactly the skinning the runtime uses** (same weights, same twist bones,
same LBS/DQS factor). If you change weights later, re-extract the deltas (the sculpted targets are kept as
separate meshes, so this is a script re-run, 9.8).

### 4.5 Helper bone vs corrective shape - which one?

- Helper bones: cheap, continuous for every angle, work in any direction; good for volume (glutes, elbows, knees,
  deltoids). Authoring = choosing 2-3 numbers.
- Corrective shapes: any shape at all (folds, muscle contact, clothing bunching); data per shape; only exact at the
  sculpted pose.
- Typical game recipe: twist bones + half-angle/helper bones first, then a handful of correctives for what bones
  cannot do.

---------------------------------------------------------------------------------------------------------------------

## 5. Clothing: the knit sweater and the slacks

### 5.1 What the cloth does in reality

**Knit sweater** (Jack's dark crew-neck, ribbed cuffs/hem/collar): thick (5-8 mm), heavy, stretchy across the
body, soft drape.
- Ribbing **grips**: cuffs hold the wrist, the hem holds the hips, the collar holds the neck. Everything between
  them is loose and bunches.
- Arms raised: the hem **rises** (several cm), the body pulls up, folds radiate from the armpit to the waist.
- Elbow bent: sleeves **bunch** inside the elbow, smooth stretch over the outside; the sleeve slides up the forearm
  slightly.
- Bending forward: horizontal folds at the belly, stretch across the back; the hem hangs away from the back.
- Twist: diagonal folds from shoulder to opposite hip.
- At rest: soft vertical folds below the armpits and a slight blouse over the hem.

**Slacks** (wool trousers): medium weight, little stretch, crease line.
- Knee bend: fabric compresses into a stack of folds behind the knee, **pulls tight** over the knee and thigh
  front; the hem rides up over the shoe.
- Hip flexion / crouch: pulls tight across the buttock and the front of the thigh, "smile" folds radiating from
  the crotch, the waistband gaps at the back.
- Walking: the trouser leg lags the shin (secondary motion) and the hem breaks over the shoe.

### 5.2 Skinning cloth on a rigged body

1. **Prefer "the clothes ARE the body"** where skin is never visible: Jack's torso, arms and legs can be a single
   clothed surface (our current approach). No body under it = **no poke-through possible**. Only visible skin
   (neck, head, hands) is "body" mesh. Keep this.
2. If you layer garments: **delete the body faces under the garment** (minus a small overlap at the edges), keep the
   garment 2-4 mm off the body, transfer weights from the body to the garment (Data Transfer `POLYINTERP_NEAREST`),
   then smooth the garment's weights **more** than the body's (cloth bridges over creases - e.g. trousers over the
   buttock crease must not follow the crease sharply).
3. Garment edges (cuffs, collar, hem) get the **same** weights as the skin they cover, so they never separate.
4. For loose parts (sweater hem at the back, trouser leg) you may add 1-2 jiggle/spring bones driven procedurally
   (7.6.4).
5. Separate cuffs/hems are fine as rigid rings if weighted by the twist bones and the cuff overlaps the next piece by
   1-2 cm.

### 5.3 Making cloth look like cloth without simulation

- **Sculpted base folds** in the rest pose (permanent, in the mesh / normal map): a few soft verticals under the arms,
  a slight blouse at the hem, sleeve stacking at the cuffs, trouser break over the shoe.
- **Pose correctives with cloth in them** (section 4): `shoulder_up` also raises the hem; `elbow_bend` adds sleeve
  bunching; `knee_bend` adds the fold stack behind the knee; `hip_flex` pulls the trousers tight.
- **Wrinkle maps** (Oat 2007, "Animated Wrinkle Maps", SIGGRAPH course notes,
  https://www.advances.realtimerendering.com/s2007/Oat%20-%20Wrinkles%20-%20Course%20notes%20(SIGGRAPH%202007).pdf):
  a "compressed" normal map (folds) blended in per region by a mask and a weight. Our version: each region
  (L/R inner elbow, L/R back of knee, belly, armpits) has a mask channel; the weight is the **same reader value** as
  the corrective for that joint. In the pixel shader: `n = normalize(lerp(n_base, n_wrinkle, saturate(sum_r mask_r * s_r)))`.
- **Tension instead of readers** (later): compute per-vertex compression from skinned edge lengths vs rest (in a
  compute pass, or approximate with triangle area ratio in the vertex shader using neighbours stored per vertex) and
  feed it to the wrinkle blend - folds appear wherever the cloth is compressed, for any pose.
- **Our knit shader**: stretch the knit pattern where the cloth stretches (scale the pattern UV by the local stretch
  factor, or fade the rib contrast where it stretches) and darken the deep side of folds with the wrinkle weight
  (cheap AO).

### 5.4 Avoiding poke-through in practice

- Check the test poses (8.1) for body-through-cloth and cloth-through-cloth (sleeve into torso at arms-down,
  trouser waist into sweater hem). Fix order: geometry offset -> garment weights copied from the body ->
  smoothed garment weights -> corrective shape -> (last resort) shrink the inner body locally.
- The hand inside the cuff: let the cuff overlap the wrist by 1-2 cm and weight the hidden wrist ring the same as the
  cuff, so the gap never opens.

---------------------------------------------------------------------------------------------------------------------

## 6. Face rigging (brief)

Jack's face is seen small, so keep it simple.

- **Bones**: `Head`, `Jaw` (pivot at the TMJ, 1.2), `Eye_L`, `Eye_R` (eyeball centres). Jaw open ~25-30 degrees max,
  plus a few mm forward slide for realism. Eyes rotate +/-30 degrees horizontally, +/-20 vertically.
- **Blendshapes**: ARKit's 52 (https://developer.apple.com/documentation/arkit/arfaceanchor/blendshapelocation) are
  the de-facto standard and are what our OBS avatar project already uses. For Jack, a minimum set is enough:
  `eyeBlinkLeft/Right`, `jawOpen` (or the Jaw bone), `mouthClose`, `mouthSmileLeft/Right`, `browDownLeft/Right`,
  `browInnerUp`. Even blinks alone make a figure look alive at distance.
- **Procedural face**: blink every 2-6 s (random), 100-150 ms close, slightly slower open; eyes look at the camera
  target or the nearest other player with small saccades; jaw opens slightly on voice chat volume (optional) or on
  "hurt" events.
- Weighting the head mesh: rigid on Head; the jaw region blends Jaw/Head along the jawline and cheeks; lips need
  care (lower lip on Jaw, upper on Head, corners 50/50).
- Note: if the splicer skeleton has a jaw bone (check the 21 extra bones), map it - their pain/attack animations may
  open it.

---------------------------------------------------------------------------------------------------------------------

## 7. Animation principles, retargeting and procedural layers

### 7.1 The 12 principles (and what they mean for us)

From Thomas & Johnston, "The Illusion of Life" (summary:
https://en.wikipedia.org/wiki/Twelve_basic_principles_of_animation). For a body that copies game animation, most
principles are already in the splicer clips; what we can add are the ones in bold:

1. Squash and stretch - (not for a realistic human, except flesh volume: correctives).
2. Anticipation - in the clips.
3. Staging - n/a.
4. Straight-ahead / pose-to-pose - n/a.
5. **Follow-through and overlapping action** - parts lag and settle: head lags a sudden turn by 50-100 ms, hands
   settle after a stop, the sweater hem settles. Springs (7.6.4).
6. **Slow in / slow out** - every procedural change must ease (smoothstep or a critically damped spring), never a
   linear ramp or a pop. Our upper-body blend weight should ease, not move linearly.
7. Arcs - joints travel in arcs; IK corrections must not straighten them.
8. **Secondary action** - breathing, weight shifts, looking around.
9. Timing - recoil ~80-150 ms in, ~200-400 ms settle.
10. Exaggeration - small for realism.
11. **Solid drawing / weight** - feet planted, pelvis carrying the weight, no sliding, no floating.
12. Appeal - posture and silhouette (7.6.3).

Weight and contact are what make bodies look real; stiffness comes from (a) no secondary motion, (b) rigid
limbs with no flesh deformation, (c) floating/sliding feet, (d) the whole upper body snapping between states.

### 7.2 Retargeting theory

Retargeting = applying motion from skeleton A to skeleton B with different proportions or rest poses. Three
families (Unreal's IK Retargeter covers all three:
https://dev.epicgames.com/documentation/en-us/unreal-engine/ik-rig-animation-retargeting-in-unreal-engine):

1. **Local-rotation copy** with rest-pose offsets: `local_B = offset_rest * local_A * offset_rest^-1` per bone.
   Needs axis conventions matched; sensitive to rest-pose differences.
2. **World-rotation delta copy** (ours): `D_B = D_A` in world, positions from B's lengths. Independent of axis
   conventions; needs matching rest **directions** (1.4).
3. **Goal-based (IK) retargeting**: copy rotations, then fix end effectors (feet, hands) to goals derived from A's
   effector positions scaled by the proportion ratio; plus pelvis height scaling. Ubisoft's IK Rig (Bereznyak, GDC
   2016, https://gdcvault.com/play/1022984/IK-Rig-Procedural-Pose) pushes this to "pose from goals".

We do (2) and should add the parts of (3) for feet and the support hand.

### 7.3 Rest-pose matching: A-pose vs T-pose

- The splicer rest is an **A-pose** (arms ~23 degrees down, palms down). Our bind pose must be that A-pose, which it
  is. **Never model Jack in a T-pose** while the source is an A-pose: every arm delta would then be applied to an arm
  that starts 67 degrees higher.
- If a future model must be in another pose: either re-pose its bind (apply a rest pose in Blender: pose the
  armature into the target A-pose, apply the armature modifier as a shape/mesh, "Apply Pose as Rest Pose"), or
  apply a per-bone constant **rest offset** in world space: `D_B = D_A * O_i` with `O_i` the rotation taking B's rest
  direction to A's rest direction (`O_i` from shortest-arc between the two directions plus roll alignment).
- Before moving pivots for anatomy (1.2) keep the **directions** between bones roughly the same, or update the rest
  offsets accordingly.

### 7.4 Per-bone rotation offsets, scale differences

- **Per-bone offsets**: as above, a constant `O_i` per bone, measured once from both rest poses. Useful also to
  **pose-fix** a bone permanently (e.g. Jack's hands turned 5 degrees more palm-in than the splicer's).
- **Scale**: world deltas carry no scale, positions come from our lengths -> no scale artefacts. Translation tracks
  (the pelvis, sometimes the root) must be scaled by the proportion ratio (7.5). The splicer stand-in is drawn at
  0.05 scale and we scale its bone positions back (`StandInCoords`) - correct; keep all motion in full-size units.
- **Lengths**: different arm lengths shift hand positions; for one-handed weapons that is fine (the weapon follows
  our hand frame); for two-handed weapons the support hand needs IK (7.5.4).

### 7.5 Ground contact, foot sliding, IK foot planting

#### 7.5.1 Why feet slide/float

Our pelvis goes exactly where the splicer pelvis goes; our legs then have our lengths and directions. If our leg
(hip-to-sole along the rest direction) is longer than the splicer's, feet sink; shorter -> float; and horizontally
a different hip width or leg length changes where the foot lands, so a planted splicer foot moves on ours (sliding).

#### 7.5.2 Pelvis height scaling

```
ratio      = our_leg_length / splicer_leg_length        // hip-to-ankle along the rest pose, measured once
pelvis_our = floor_point + ratio * (pelvis_splicer - floor_point)   // vertical; horizontal stays (root motion)
```

`floor_point` = the actor's floor under the pelvis (actor location minus collision half-height, as the feet fix in
`docs/analysis_and_plan.md` already computes). If the ratio is ~1 (same leg length, which is easiest), skip this.

#### 7.5.3 Two-bone foot IK

Goal per foot: the splicer's ankle position mapped into our proportions:

```
goal_ankle = pelvis_our + ratio * (ankle_splicer - pelvis_splicer)   // scaled about the pelvis
// optional: snap to the floor if the splicer foot is planted (see contact below)
```

Solve thigh/calf with an analytic two-joint IK (law of cosines; Daniel Holden's clear version:
https://theorangeduck.com/page/simple-two-joint):

```
a = |knee - hip|, b = |ankle - knee|, c = clamp(|goal - hip|, |a-b|+eps, a+b-eps)
// current angles
ac_ab_0 = acos(dot(normalize(ankle-hip), normalize(knee-hip)))
ba_bc_0 = acos(dot(normalize(hip-knee), normalize(ankle-knee)))
// desired angles
ac_ab_1 = acos((b*b - a*a - c*c) / (-2*a*c))
ba_bc_1 = acos((c*c - a*a - b*b) / (-2*a*b))
axis0   = normalize(cross(ankle-hip, pole_dir))          // bend plane normal from the current knee direction
r0 = AxisAngle(axis0, ac_ab_1 - ac_ab_0)                 // rotate the thigh (world)
r1 = AxisAngle(axis0, ba_bc_1 - ba_bc_0)                 // rotate the calf about the knee (world)
r2 = shortest arc from (r0*(ankle-hip)) to (goal-hip)    // swing the whole leg onto the goal
D_thigh = r2 * r0 * D_thigh
D_calf  = r2 * r0 * r1 * D_calf
// keep the foot's world orientation from the animation: D_foot unchanged (it's world-space already!)
```

(Angle signs depend on the direction of `axis0`; verify once with a test where the goal is moved closer - the knee
must bend more, towards the pole. Recompute positions down the leg after changing the deltas.)

Because our deltas are world-space, after IK the **foot keeps its animated world orientation automatically** - just
do not touch `D_foot`. Use the current knee direction as the pole so the knee keeps pointing where the animation
had it. Clamp the extension (`eps`) so the knee never snaps fully straight (a classic pop).

#### 7.5.4 Contact detection and planting

- A foot is "planted" when the splicer's toe or ankle height above the floor < ~2-3 uu **and** its horizontal speed
  < ~10-20 uu/s. Keep a lock point while planted; release when it lifts (with a 100-150 ms blend out).
- While locked, set the IK goal to the lock point (sliding = 0). Blend the IK weight in/out with a smoothstep.
- On slopes and stairs: if the engine gives a floor trace, offset the goal to the floor height and tilt the foot
  by the floor normal (clamped to ~25 degrees). Lower the pelvis by the larger of the two feet's downward offsets
  so the lower foot can reach. (GDC 2016: "Fitting the World: A Biomechanical Approach to Foot IK",
  https://gdcvault.com/play/1023009/Fitting-the-World-A-Biomechanical.)
- **Support hand on two-handed weapons**: goal = the splicer's left hand position expressed in the splicer's right
  hand frame, re-applied in our right hand frame (same trick we use for the weapon): `goal = pos_R + F_R * (H_R^T *
  (hL_splicer - hR_splicer))`. Then two-bone IK on our left arm (pole: the current elbow).

### 7.6 Procedural layers we compute ourselves

#### 7.6.1 The core: editing local rotations with world deltas

Every additive layer works on local rotations and re-composes down the hierarchy:

```
for i in hierarchy order:
    L[i]  = conj(D[p]) * D[i]                 // from the animation (after blends)
for i in hierarchy order:
    L[i]  = L[i] * A[i]                       // additive in the bone's rest-world frame (A = identity by default)
    D'[i] = D'[p] * L[i]                      // re-compose (root: D'[root] = D[root] * A[root])
```

`A[i] = AxisAngle(axis_rest_world, angle)` where the axis is taken in the **rest** world frame (e.g. the actor's
rest side axis `R_actor * (0,1,0)` for a pitch). Because `L` acts before the parent delta, an additive specified in
the rest frame rotates "about the bone's own (rest-relative) axis" - the standard additive-animation behaviour.

The current aim code applies `PitchRot(world) * D[i]` per bone with shares 0.3 / 0.6 / 1.0 in world space. That is
**not additive through the hierarchy** (each bone's world rotation gets its own share, and children of Spine2 get
1.0, not 0.6+...), which is fine as a world-space distribution and gives the same final arm direction. Keep it for
aim (the arms must reach exactly the full view pitch), but use the local formula above for all new layers
(breathing, recoil, posture), so they stack.

#### 7.6.2 Look/aim offsets

- **Pitch spread** (have it): spine1 30 %, spine2 60 %, neck/arms/head 100 % in world terms. Make the share curve
  depend on the pitch range: looking down > 40 degrees should bend the spine more (a person curls), looking up
  mostly the neck and arms. Clamp neck pitch to +/-50 degrees.
- **Yaw spread**: when the camera yaw leads the body yaw (turning in place), twist spine 20 / 30 / 50 % up to a limit
  (~60 degrees total), feet stay planted; turn the body only when the limit is exceeded (turn-in-place).
- **Smooth** the incoming pitch/yaw with a critically damped spring (half-life ~50-80 ms) to remove network jitter;
  never let it pop.

#### 7.6.3 Posture layer ("un-splicer" Jack)

Splicers are hunched and twitchy. Add a constant per-bone local correction, or blend local rotations partly
towards rest:

```
L'[spine..spine2] = slerp(L, L * A_straighten, w)    // e.g. 4-8 deg back-tilt per spine bone
L'[neck]          = L[neck] * AxisAngle(side, -5 deg)   // head up
L'[clavicle]      = L[clavicle] * AxisAngle(..., -3 deg) // shoulders down/back
```

Or the "damp" version for twitchy motion: per bone, smooth the **local** rotation with a spring (half-life
30-60 ms) to calm jitter while keeping big motion. Apply to spine/neck/head/clavicles only (never to the feet -
they slide - and never to the hands with weapons).

#### 7.6.4 Springs for follow-through and secondary motion

Use critically damped springs - frame-rate independent, never overshoot unless you want them to (Holden,
"Spring-It-On", https://theorangeduck.com/page/spring-roll-call):

```
// critically damped spring towards goal x_g, half-life h (seconds)
y  = 4*ln(2)/h / 2  // = 1.386/h  (damping)
j0 = x - x_g; j1 = v + j0*y; e = exp(-y*dt)
x  = e*(j0 + j1*dt) + x_g
v  = e*(v - j1*y*dt)
```

Uses:
- **Head lag**: spring the head's local rotation (as a quaternion: spring the rotation vector of `L`) with half-life
  40-60 ms.
- **Hands settle**: spring the hand local rotation lightly when not holding a weapon.
- **Sweater hem / trouser cuff jiggle bones**: a bone whose goal is its animated position; the spring lags it; limit
  the offset (a few degrees).

#### 7.6.5 Breathing, idle sway, shrugs

- **Breathing**: 12-16 breaths/min at rest (0.2-0.27 Hz), faster after running (30-40/min, decays over ~20 s).
  Spine2 local pitch +/-0.6-1.0 degrees, clavicles up/back 0.5-1 degrees, neck counter-rotates so the head stays
  still. Phase: inhale 40 %, exhale 60 %. Use `sin` with a tiny random phase/rate drift per player.
- **Idle sway**: only if the splicer idle is too still (it usually is not); 1/f-ish noise on the pelvis +/-0.5 uu
  and spine +/-0.3 degrees.
- **Scapulohumeral rhythm**: if the arm elevation relative to the chest exceeds ~90 degrees and the clavicle did not
  rise, add clavicle elevation `= 0.33 * (elev - 90 deg)`, clamped to ~25 degrees.

#### 7.6.6 Recoil

On each shot event (we already network a shot counter): an impulse into springs (slightly underdamped is fine:
damping ratio 0.6-0.8, frequency ~8-12 Hz):

- Spine2 local pitch back 1-3 degrees (pistol) / 3-6 (shotgun),
- clavicle (gun side) back 2-4 degrees,
- hand local pitch up 3-10 degrees,
- forearm/elbow bend a few degrees (the arm absorbs it).

Add on top of the upper-body stand-in's PI_Fire (keep both small so they do not double up).

#### 7.6.7 Blending between states

- Blend weights (upper body in/out, IK in/out, posture) must ease: drive them with smoothstep of a linear timer or a
  spring; 150-250 ms for upper body in/out.
- **Inertialization** (Holden: https://theorangeduck.com/page/spring-roll-call has the "inertialization" section):
  on an abrupt switch (new stand-in animation, teleport), store the per-bone offset between the old and new pose and
  decay it with a spring - transitions without a second pose evaluation.

### 7.7 Network/frame-rate concerns

All procedural motion must use real `dt` (frame-rate independent formulas above); seed per-player randomness from
the player id so it is stable.

---------------------------------------------------------------------------------------------------------------------

## 8. Validation

### 8.1 Test poses (ROM - range of motion)

Make a **ROM action** in Blender (scripted, 9.6) with one joint motion per 10-20 frames, then also check in game.

| Group | Poses |
|---|---|
| Arms | arms down at sides (from A-pose), T-pose, arms straight up (170 deg), arms forward (aim, 90 deg), arms across chest (hug), hands behind head, arm back 45 deg, shrug |
| Elbows | 0, 90, 145 deg; with forearm pronated and supinated |
| Forearm twist | +/-85 deg pronation/supination (the candy-wrapper test) |
| Wrists | flex/extend +/-70, side +/-30 |
| Fingers | fist, spread, point, gun grip (the most common pose in our game!) |
| Spine | bend forward 40, back 25, side 25, twist +/-45 |
| Neck/head | look up/down 50, left/right 70, tilt 30 |
| Hips | thigh forward 90-120 (crouch, sit), back 30, out 45, in 20, turned in/out 40 |
| Knees | 90, 140 (deep crouch) |
| Ankles | +/-30 |
| Combined | crouch with aim, run extremes, sitting, kneeling on one knee, pistol aim, two-handed rifle aim, melee swing extremes, plasmid cast |

In game, use the existing dev commands (`!walkerdo fire|cast|reload|pitch N`, `!upperanim pause ...`) to freeze
poses and screenshot from 4 sides. Keep a gallery per version in `tools/jack/preview/` and compare.

### 8.2 Automated checks from code (numpy, run in Blender background)

Evaluate the deformed mesh for every ROM frame (`obj.evaluated_get(depsgraph).to_mesh()`) or, better, run **our
own skinning** (identical maths to the shader) in numpy so you test what the game draws. Metrics:

1. **Edge stretch**: `r = |e_posed| / |e_rest|` per edge. Flag `r < 0.6` (compression collapse) or `r > 1.5`
   (over-stretch). Report the worst 20 edges with their dominant bone.
2. **Triangle area ratio**: same idea per triangle; < 0.4 means a collapse.
3. **Flipped triangles**: `dot(posed_face_normal, skinned_rest_normal) < 0` -> fold-over (almost always a weight
   bug).
4. **Local volume**: for a joint, select vertices within radius R of the pivot; compute the signed volume of the
   closed surface (or of the region capped with a fan to its centroid): `V = sum over triangles dot(a, cross(b, c))/6`.
   Compare posed vs rest. Targets: elbow/knee at 120 degrees lose < 10-15 %, shoulder at arms-up < 10 %.
5. **Candy-wrapper ring test**: for the wrist and forearm rings (vertices with param t along the forearm),
   compute ring circumference or mean distance from the bone axis vs rest at +/-85 degrees twist. Want > 0.85.
6. **Self-intersection proxy**: KD-tree (`mathutils.kdtree.KDTree`) query: vertices from different body regions
   (e.g. forearm vs upper arm, thigh vs calf, arm vs torso) closer than 0.3 uu, or vertices that end up inside a
   capsule around another bone's segment with radius = that limb's local radius.
7. **Weight sanity**: every vertex sum = 1 (after quantisation, 255), <= 4 influences, no influence < 1/255, no
   vertex weighted to a bone more than X uu away (catches stray bleed), left/right symmetry error < 0.02.
8. **Rest identity**: skinning at the bind pose reproduces the mesh within 1e-4 (catches bind matrix/export bugs).
9. **Smoothness**: max weight gradient per edge (`|w_a - w_b| / |a-b|`) per joint - finds steps.

Print a one-screen report per build and fail the build (`sys.exit(1)`) when a threshold is broken. Render a contact
sheet (all ROM poses, 4 views) with the worst areas colored (vertex colors from the stretch metric).

### 8.3 Runtime debug views (worth adding to render.cpp)

- Color by dominant bone; color by stretch (needs the rest edge lengths - or approximate with the corrective reader
  values); wireframe; show bones as lines (the stick-figure test already exists); show `s_k` reader values as text.

---------------------------------------------------------------------------------------------------------------------

## 9. Doing it all from Blender Python

API names below were checked against the Blender 5.x RST docs bundled with our Blender MCP
(`D:\chrome downloads\twitch project\tools\blender_mcp\mcp\blmcp\data\api\`) - `bpy.types.EditBone`,
`ArmatureModifier`, `DataTransferModifier`, `VertexGroup`, `ShapeKey`, `Object.shape_key_add`,
`DriverVariable`, `DriverTarget`, `bpy.ops.object.*`. Online: https://docs.blender.org/api/current/

Run everything with `blender.exe -b --factory-startup --python script.py -- args` (we already do).

### 9.1 Create an armature with exact bones

```python
import bpy, mathutils as mu

def make_armature(names, parents, heads, tails, z_up_hints, name="JackRig"):
    """heads/tails: Vectors in armature space; z_up_hints: Vector the bone's Z axis should point to (roll)."""
    arm_data = bpy.data.armatures.new(name)
    arm = bpy.data.objects.new(name, arm_data)
    bpy.context.scene.collection.objects.link(arm)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.mode_set(mode='EDIT')
    eb = arm_data.edit_bones
    for n, h, t in zip(names, heads, tails):
        b = eb.new(n)
        b.head, b.tail = h, t
    for n, p, z in zip(names, parents, z_up_hints):
        b = eb[n]
        if p is not None:
            b.parent = eb[p]
            b.use_connect = False          # keep pivots exactly where we put them
        b.align_roll(z)                    # Z axis towards z (sets roll)
    bpy.ops.object.mode_set(mode='OBJECT')
    return arm
```

- Tails: a bone with one child -> the child's head. Several children (Hand, Pelvis, Neck) -> the main child (middle
  finger, Spine, Head) or a fixed length along the parent direction. Leaf bones (finger tips, Head, Toe0): extend by
  a sensible length (finger tip, top of the head, toe tip).
- From an exact 4x4 frame instead: `b.length = L; b.matrix = M` (`EditBone.matrix` = head + orientation incl. roll,
  armature space, length not included). Rest frames afterwards: `arm.data.bones[n].matrix_local` (4x4, armature
  space) and `head_local`. Converting axis+roll: `bpy.types.Bone.MatrixFromAxisRoll(axis, roll)` /
  `Bone.AxisRollFromMatrix(matrix)`.
- Rolls for hinges: give the elbow/knee `z_up_hints` = the direction **opposite** to the bend (behind the elbow,
  in front of the knee) so local X is the hinge axis on both sides; then check with the +60-degree test (1.3).
- Naming warning: Blender's automatic L/R flipping (Symmetrize, X-mirror weight paint, Paste Flipped) recognises the
  side marker at the **start or end** of the name (`L_`, `_L`, `.L`, `Left`...). Mid-name markers like
  `Bip01_L_Hand` are probably **not** flipped - test it once; if not, mirror in our own script with an explicit
  `name.replace("_L_", "_R_")` map. Also our authoring mirror axis is **Y** (left = +Y), while Blender's mirror tools
  assume X - another reason to mirror in our own code (or build in Blender's convention and convert on export).

### 9.2 Bind the mesh (our own weights)

```python
def bind_with_weights(obj, arm, names, weights):
    """weights[v] = [(bone_index, w), ...] (already limited/normalised)."""
    obj.parent = arm
    groups = {n: obj.vertex_groups.new(name=n) for n in names}
    for vi, ws in enumerate(weights):
        for bi, w in ws:
            groups[names[bi]].add([vi], w, 'REPLACE')      # VertexGroup.add(index, weight, type)
    mod = obj.modifiers.new("Armature", 'ARMATURE')
    mod.object = arm
    mod.use_deform_preserve_volume = False   # True = dual quaternions (match the runtime!)
    return mod
```

(For tens of thousands of vertices, group-by-bone first and call `add(list_of_indices, w, 'REPLACE')` per distinct
weight value, or build weights with the Data Transfer path; per-vertex `add` is OK for < ~50k.)

### 9.3 Automatic weights (bone heat), on a proxy

```python
def auto_weights(mesh_obj, arm):
    for o in bpy.context.view_layer.objects: o.select_set(False)
    mesh_obj.select_set(True); arm.select_set(True)
    bpy.context.view_layer.objects.active = arm            # armature must be ACTIVE
    bpy.ops.object.parent_set(type='ARMATURE_AUTO')        # 'ARMATURE_ENVELOPE' for envelopes
```

Before it: untick `use_deform` on non-deform bones (`arm.data.bones[n].use_deform = False`), apply object scale,
merge by distance. Proxy: duplicate + join the parts, add a `REMESH` modifier (`mode='VOXEL'`, `voxel_size`), apply.
Check the console/report for "failed to find solution" and fail the script if it appears (heat failure leaves some
bones with empty groups - also test that every deform bone's group is non-empty).

### 9.4 Transfer weights proxy -> real mesh (Data Transfer)

```python
def transfer_weights(dst, src, mapping='POLYINTERP_NEAREST'):
    bpy.context.view_layer.objects.active = dst
    dt = dst.modifiers.new("WeightsFromProxy", 'DATA_TRANSFER')
    dt.object = src
    dt.use_vert_data = True
    dt.data_types_verts = {'VGROUP_WEIGHTS'}
    dt.vert_mapping = mapping                    # NEAREST, POLYINTERP_NEAREST, POLYINTERP_VNORPROJ, TOPOLOGY ...
    dt.layers_vgroup_select_src = 'ALL'          # or 'BONE_DEFORM'
    dt.layers_vgroup_select_dst = 'NAME'
    bpy.ops.object.datalayout_transfer(modifier=dt.name)    # creates the destination groups
    bpy.ops.object.modifier_move_to_index(modifier=dt.name, index=0)   # before the Armature modifier
    bpy.ops.object.modifier_apply(modifier=dt.name)
```

Same with `bpy.ops.object.data_transfer(data_type='VGROUP_WEIGHTS', vert_mapping='POLYINTERP_NEAREST',
layers_select_src='ALL', layers_select_dst='NAME')` (selected = source, active = destination).

### 9.5 Clean, limit to 4, normalise, smooth

```python
bpy.context.view_layer.objects.active = obj
bpy.ops.object.vertex_group_clean(group_select_mode='BONE_DEFORM', limit=0.01, keep_single=True)
bpy.ops.object.vertex_group_limit_total(group_select_mode='BONE_DEFORM', limit=4)
bpy.ops.object.vertex_group_smooth(group_select_mode='BONE_DEFORM', factor=0.5, repeat=2)   # optional, masks!
bpy.ops.object.vertex_group_normalize_all(group_select_mode='BONE_DEFORM', lock_active=False)
```

(`group_select_mode` values: `ACTIVE`, `BONE_SELECT`, `BONE_DEFORM`, `ALL`.) For determinism we prefer doing these
four steps in numpy in our exporter (3.7, 3.8) - then Blender is only a viewer and the same code runs in CI.

### 9.6 Posing and ROM actions

```python
import math
def set_rot(arm, bone, axis, deg, frame=None):
    pb = arm.pose.bones[bone]
    pb.rotation_mode = 'QUATERNION'
    pb.rotation_quaternion = mu.Quaternion(axis, math.radians(deg))   # local (bone) axes
    if frame is not None:
        pb.keyframe_insert("rotation_quaternion", frame=frame)

# example: elbow 0 -> 145 over frames 10..30 (local X = hinge, see 1.3)
set_rot(arm, "Bip01_L_Forearm", (1, 0, 0), 0, 10)
set_rot(arm, "Bip01_L_Forearm", (1, 0, 0), 145, 30)
```

- `PoseBone.matrix_basis` = local transform relative to parent and rest; `PoseBone.matrix` = final, armature space.
  Skin matrix of bone i in armature space: `pb.matrix @ bone.matrix_local.inverted()`.
- To replay **our runtime maths** in Blender (best for matching the game), set world rotations from deltas:
  `pb.matrix = mu.Matrix.Translation(pos) @ (D.to_matrix().to_4x4() @ bone.matrix_local.to_3x3().to_4x4())`
  for each bone in hierarchy order, calling `bpy.context.view_layer.update()` between parents and children.
- Logged splicer frames (dump `D_i` per frame from the game with a dev command - numbers only, no game files) let us
  view real animations on our rig offline.

### 9.7 Read the deformed mesh

```python
import numpy as np
def deformed_coords(obj):
    dg = bpy.context.evaluated_depsgraph_get()
    ev = obj.evaluated_get(dg)
    me = ev.to_mesh()
    co = np.empty(len(me.vertices) * 3, dtype=np.float64)
    me.vertices.foreach_get("co", co)
    ev.to_mesh_clear()
    return co.reshape(-1, 3)
# for each ROM frame: bpy.context.scene.frame_set(f); P = deformed_coords(obj); metrics(P)
```

### 9.8 Corrective shape keys from posed sculpts

Workflow:
1. Pose the rig at the target pose (e.g. elbow 120). Save the **posed skinned mesh** as a new object
   (`bpy.ops.object.modifier_apply_as_shapekey(keep_modifier=True, modifier="Armature")` makes a shape of the posed
   result; or duplicate + apply the armature modifier). This is `P_skin`.
2. Sculpt the fix on that posed copy -> `P_target` (same vertex order).
3. Convert the posed-space difference back to **bind space** through the inverse of each vertex's blended skin
   transform (LBS):

```python
def corrective_delta_bind(obj, arm, P_target, P_skin, weights, names):
    """returns Delta[v] in bind space so that Skin(v + Delta) == P_target (exact for LBS)."""
    mats = {}
    for n in names:
        pb, b = arm.pose.bones[n], arm.data.bones[n]
        mats[n] = np.array(pb.matrix @ b.matrix_local.inverted())[:3, :3]   # rotation/linear part
    D = np.zeros_like(P_target)
    for v, ws in enumerate(weights):
        R = sum(w * mats[names[bi]] for bi, w in ws)                 # blended linear part
        D[v] = np.linalg.solve(R, P_target[v] - P_skin[v])           # skinning is linear in v
    return D
```

(Assumes object and armature transforms are identity; otherwise bring both into armature space first.)

4. Store as a shape key relative to the Basis:

```python
if obj.data.shape_keys is None:
    obj.shape_key_add(name="Basis", from_mix=False)
sk = obj.shape_key_add(name="corr_L_elbow_bend", from_mix=False)
base = np.empty(len(obj.data.vertices) * 3); obj.data.vertices.foreach_get("co", base)
sk.data.foreach_set("co", (base.reshape(-1, 3) + D).ravel())
sk.slider_min, sk.slider_max = 0.0, 1.0
```

5. Drive it (preview in Blender; the runtime has its own reader with the same numbers):

```python
fc = sk.driver_add("value")
d = fc.driver
d.type = 'SCRIPTED'
v = d.variables.new(); v.name = "bend"; v.type = 'ROTATION_DIFF'      # angle between two bones (radians)
v.targets[0].id = arm; v.targets[0].bone_target = "Bip01_L_UpperArm"
v.targets[1].id = arm; v.targets[1].bone_target = "Bip01_L_Forearm"
d.expression = "smoothstep(0.52, 2.09, bend - 0.05)"                  # 30..120 deg; 0.05 = rest bend
```

Driver "simple expressions" support `min, max, abs, sin, cos, acos, ...` plus Blender's `lerp, clamp, smoothstep`
and run without enabling Python scripts (manual: Drivers Panel). For a swing/twist read, use a `TRANSFORMS`
variable with `transform_type='ROT_W'`/`'ROT_Y'` and `rotation_mode='SWING_TWIST_Y'` (twist about the bone's Y),
`transform_space='LOCAL_SPACE'`.

6. **Store the reader parameters as custom properties** on the shape key's object (e.g.
   `obj["corr_L_elbow_bend"] = {"type": "hinge", "a": "Bip01_L_UpperArm", "b": "Bip01_L_Forearm", "a0": 30,
   "a1": 120}`) - the exporter writes them to the `.jbm`; never parse driver expressions.

7. Keep `P_target` meshes in the .blend (hidden collection "correctives_src") so deltas can be re-extracted when the
   weights change.

### 9.9 Twist bones and helpers in Blender (preview only)

To preview what the runtime computes: add the twist bones as children of the forearm, then a `COPY_ROTATION`
constraint is not enough (it copies swing too). Use a driver on the twist bone's Y rotation reading the hand's
`TRANSFORMS` `ROT_Y` with `rotation_mode='SWING_TWIST_Y'`, `transform_space='LOCAL_SPACE'`, times the factor. Or
skip constraints and pose twist bones from our numpy runtime replica (9.6) - one implementation of the maths, used
by both Blender previews and tests.

### 9.10 Export for our runtime format

What the runtime needs per bone: name, parent, bind position (and for the future: bind orientation, rule table for
virtual bones). Per vertex: position, normal, uv, color, 4 bone indices + 4 weights (+ DQS factor byte). Per
corrective: reader params + sparse deltas.

```python
def export_rig(obj, arm):
    bones = [b for b in arm.data.bones if b.use_deform]
    index = {b.name: i for i, b in enumerate(bones)}           # parents must come before children
    out_bones = [(b.name, index[b.parent.name] if b.parent else -1, tuple(b.head_local),
                  [list(r) for r in b.matrix_local]) for b in bones]
    gname = {g.index: g.name for g in obj.vertex_groups}
    infl = []
    for v in obj.data.vertices:
        ws = sorted(((index[gname[g.group]], g.weight) for g in v.groups
                     if gname[g.group] in index and g.weight > 0), key=lambda x: -x[1])[:4]
        s = sum(w for _, w in ws) or 1.0
        q = [int(round(255 * w / s)) for _, w in ws]
        if q: q[0] += 255 - sum(q)
        infl.append(([i for i, _ in ws] + [0] * (4 - len(ws)), q + [0] * (4 - len(q))))
    shapes = []
    kb = obj.data.shape_keys.key_blocks if obj.data.shape_keys else []
    if kb:
        basis = np.empty(len(obj.data.vertices) * 3); kb[0].data.foreach_get("co", basis)
        for k in kb[1:]:
            co = np.empty_like(basis); k.data.foreach_get("co", co)
            d = (co - basis).reshape(-1, 3)
            nz = np.nonzero(np.linalg.norm(d, axis=1) > 1e-5)[0]
            shapes.append((k.name, nz, d[nz]))
    return out_bones, infl, shapes
```

Remember the frame conversion our current exporter does (authoring left = +Y -> game right = +Y: negate Y on
positions, normals and deltas, reverse triangle winding, subtract `FLOOR_TO_ACTOR`). Apply it to bone positions,
vertex positions, normals **and shape deltas** identically. Bump the file version (`JBM1` v3) and keep the loader
backwards compatible.

### 9.11 Rigify (optional, authoring aid)

Rigify (https://docs.blender.org/manual/en/latest/addons/rigging/rigify/index.html) generates a full control rig
from a metarig; its `DEF-` bones include upper-arm/forearm/thigh/shin twist segments. For us it is a **reference**
for bone placement and twist weighting and a way to hand-animate test clips; we do not export its control bones.
The runtime skeleton stays Biped-named.

---------------------------------------------------------------------------------------------------------------------

## 10. Quality checklist and top amateur mistakes

### 10.1 Checklist (tick every one per release)

Skeleton
- [ ] Names and parents match the splicer for every mapped bone; virtual bones have a rule.
- [ ] Rest directions within 3-5 degrees of the splicer's (logged report).
- [ ] Pivots at anatomical joints in front AND side view (table 1.2), mirrored exactly.
- [ ] Hinges have a slight bend in the bind pose; +60-degree local X test passes both sides.
- [ ] Twist bones: forearm (1-2), upper arm counter-twist, thigh counter-twist.

Mesh
- [ ] One continuous manifold surface across shoulder, hip, neck and wrist.
- [ ] 3-5 loops at elbows/knees, wedge-spaced; shoulder loops around deltoid and through armpit; gluteal fold loop.
- [ ] Even quads at joints; poles off the creases.
- [ ] Vertex order frozen once weights/shapes exist.

Weights
- [ ] Every vertex: sum 255, <= 4 influences, none < 1/255, sorted largest first.
- [ ] No distant-bone noise; owners are 1.0 away from joints.
- [ ] Asymmetric smoothstep bands at hinges; wide bands at shoulders/hips; ribcage not on the arm.
- [ ] Left/right symmetric (< 0.02).
- [ ] Rest pose reproduces the mesh exactly.

Correctives / helpers
- [ ] Half-angle helpers at elbows/knees, glute helpers.
- [ ] Shoulder forward / up, elbow, knee, hip flex correctives, extracted in bind space with the runtime skinning.
- [ ] Normal deltas included; reader params exported.

Animation / retarget
- [ ] Feet: no sinking/floating on flat ground (< 1 uu), no sliding while planted (< 1 uu per step).
- [ ] Support hand on two-handed weapons.
- [ ] Posture layer makes Jack read as a person, not a splicer.
- [ ] Every blend eases; no pops on state changes (inertialize).
- [ ] Breathing and recoil present but subtle; frame-rate independent.

Validation
- [ ] ROM metrics report passes thresholds; contact sheet reviewed.
- [ ] In-game screenshots of: walk, run, crouch, aim pistol, aim rifle, reload, melee, plasmid, from 4 sides.

### 10.2 Top amateur mistakes

1. **Pivots at the surface or in the middle of the silhouette** (shoulder at the top of the mesh, knee in the
   kneecap, spine in the middle of the belly, head pivot at the chin).
2. **Too few loops at joints** - no amount of weight painting fixes missing geometry.
3. **Separate body parts pushed into each other** instead of one surface (works only for robots).
4. **Linear, symmetric, narrow weight ramps** -> creases and collapse; or the opposite, everything smoothed into
   rubber.
5. **Trusting automatic weights**: armpits weighted to the ribs, fingers to each other, thighs to each other.
6. **No twist distribution** -> candy-wrapper wrists.
7. **Bind pose different from the animation's rest pose** (T-pose model on A-pose animations).
8. **Unnormalised weights / > 4 influences / tiny stray weights** that the engine truncates differently from Blender.
9. **Fixing a pose problem with weights only** (arms-up shoulder): it needs clavicle motion + helper + corrective.
10. **Correctives authored with different skinning** than the runtime (DQS in Blender, LBS in game, or before the
    weights changed).
11. **Mirroring by hand** -> left and right deform differently.
12. **Feet left to chance** after retargeting: sliding and floating ruin "weight" more than anything else.
13. **Procedural motion with linear ramps or frame-rate dependent damping** -> pops and different feel at 30/144 fps.
14. **Testing only the rest pose** and a walk; never the extremes (crouch + aim, arms up, twist).
15. **Changing vertex order** after shape keys/weights exist (scrambles everything silently).

---------------------------------------------------------------------------------------------------------------------

## Appendix A. Sources

Blender (manual and API)
- Armatures, bones, structure: https://docs.blender.org/manual/en/latest/animation/armatures/bones/structure.html
- Bone transform/roll: https://docs.blender.org/manual/en/latest/animation/armatures/bones/properties/transform.html
- Skinning / parenting (automatic weights, envelopes): https://docs.blender.org/manual/en/latest/animation/armatures/skinning/parenting.html
- Armature modifier (Preserve Volume = DQS): https://docs.blender.org/manual/en/latest/modeling/modifiers/deform/armature.html
- Data Transfer modifier: https://docs.blender.org/manual/en/latest/modeling/modifiers/edit/data_transfer.html
- Weight painting: https://docs.blender.org/manual/en/latest/sculpt_paint/weight_paint/index.html
- Shape keys: https://docs.blender.org/manual/en/latest/animation/shape_keys/index.html
- Drivers (simple expressions, Rotational Difference, swing/twist modes): https://docs.blender.org/manual/en/latest/animation/drivers/index.html
- Bone constraints: https://docs.blender.org/manual/en/latest/animation/constraints/index.html
- Corrective Smooth modifier (delta-mush-like, bake-able): https://docs.blender.org/manual/en/latest/modeling/modifiers/deform/corrective_smooth.html
- Rigify: https://docs.blender.org/manual/en/latest/addons/rigging/rigify/index.html
- Python API: https://docs.blender.org/api/current/ (bundled RST copy:
  `D:\chrome downloads\twitch project\tools\blender_mcp\mcp\blmcp\data\api\`)

Skinning research
- Kavan et al. 2008, Geometric Skinning with Approximate Dual Quaternion Blending: https://users.cs.utah.edu/~ladislav/kavan08geometric/kavan08geometric.html ; DQ page: https://users.cs.utah.edu/~ladislav/dq/
- Baran & Popovic 2007, Automatic Rigging and Animation of 3D Characters (bone heat): https://people.csail.mit.edu/ibaran/papers/2007-SIGGRAPH-Pinocchio.pdf
- Lewis, Cordner & Fong 2000, Pose Space Deformation: https://www.scribblethink.org/Work/PSD/PSD.pdf (notes: https://www.scribblethink.org/Work/PSD/PSD_WEBNOTES/PSDwebnotes.pdf)
- Le & Hodgins 2016, Skinning with Optimized Centers of Rotation: https://la.disneyresearch.com/publication/skinning-with-optimized-cors/
- Le & Lewis 2019, Direct Delta Mush: https://www.ea.com/seed/news/siggraph2019-direct-delta-mush
- Oat 2007, Animated Wrinkle Maps: https://www.advances.realtimerendering.com/s2007/Oat%20-%20Wrinkles%20-%20Course%20notes%20(SIGGRAPH%202007).pdf ; Jimenez et al., Practical and Realistic Facial Wrinkles Animation: https://graphics.unizar.es/papers/JimenezWrinkles_low.pdf

Game industry
- Unreal Pose Driver (RBF correctives): https://dev.epicgames.com/documentation/unreal-engine/pose-driver-in-unreal-engine ; MetaHuman RBF authoring: https://dev.epicgames.com/documentation/en-us/metahuman/authoring-rbf-in-maya
- Unreal IK Rig retargeting: https://dev.epicgames.com/documentation/en-us/unreal-engine/ik-rig-animation-retargeting-in-unreal-engine
- Naughty Dog, Uncharted 2 Character Pipeline (GDC 2010): https://gdcvault.com/play/1012798/Uncharted-2-Character-Pipeline-An ; slides: https://www.slideshare.net/naughty_dog/uncharted-2-character-pipeline
- Ubisoft, IK Rig: Procedural Pose Animation (Bereznyak, GDC 2016): https://gdcvault.com/play/1022984/IK-Rig-Procedural-Pose ; interview: https://www.gameanim.com/2016/04/12/interview-alexander-bereznyak/
- Fitting the World: A Biomechanical Approach to Foot IK (GDC 2016): https://gdcvault.com/play/1023009/Fitting-the-World-A-Biomechanical
- Rigging a Resident Evil (GDC): https://gdcvault.com/play/1015533/Rigging-a-Resident-Evil-Inside
- Character Rigging Best Practices (Theodore & Wilcox, GDC 2006 summary - twist outside the main chain): https://archive.gamedev.net/archive/columns/events/gdc2006/articlee9d2.html?id=655
- Cascadeur docs, Twists and Untwists: https://cascadeur.com/help/rig/advanced_rigging/advanced_rigging_techniques/twist_bones
- Daniel Holden: Simple Two Joint IK https://theorangeduck.com/page/simple-two-joint ; Spring-It-On https://theorangeduck.com/page/spring-roll-call

Topology / community
- Polycount wiki, Limb Topology (incl. shoulder): http://wiki.polycount.com/wiki/Limb_Topology
- Polycount threads on elbow loops and twist joints: https://polycount.com/discussion/comment/827815 , https://polycount.com/discussion/comment/1836844 , https://polycount.com/discussion/comment/1836685
- Blender Artists, knee topology: https://blenderartists.org/t/how-do-i-fix-this-knee-topology/1653202

Teachers worth watching (rigging/weights in Blender): CG Cookie (https://cgcookie.com/), Grant Abbitt
(https://www.youtube.com/@grabbitt), Pierrick Picaut (https://www.youtube.com/@PierrickPicaut). Search their
channels for "weight painting", "rigging for games", "corrective shape keys".

Animation
- Twelve principles: https://en.wikipedia.org/wiki/Twelve_basic_principles_of_animation
- ARKit blendshape names: https://developer.apple.com/documentation/arkit/arfaceanchor/blendshapelocation

## Appendix B. Glossary

- **Bind pose**: pose the mesh is weighted in; skin matrices are identity there.
- **Delta (ours)**: a bone's world rotation change from the source's rest pose.
- **LBS / DQS**: linear blend / dual quaternion skinning.
- **Candy wrapper**: LBS collapse under twist.
- **Swing-twist**: splitting a rotation into "aim the bone" (swing) and "roll about the bone" (twist).
- **Pose reader**: a function of joint angles giving a 0..1 weight for a corrective.
- **PSD / RBF**: pose-space deformation / radial basis function interpolation between key poses.
- **ROM**: range-of-motion test animation.
- **Inertialization**: blending by decaying the difference between old and new poses instead of cross-fading.
