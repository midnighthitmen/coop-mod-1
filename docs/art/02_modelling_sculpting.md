# 02 - Character modelling and sculpting handbook (Blender 5.3, script-driven)

Target: an original 1960-era man in the spirit of Jack (BioShock, 2007): dark knit
sweater, trousers, leather shoes, short dark side-parted hair, chain tattoos on both
wrists. Real-time skinned mesh for our own D3D11 renderer, 15-35k triangles,
colour + tangent normal (+ optional roughness/AO) textures.

Rules that never bend:
- Everything is original. No third-party base meshes, no purchased assets, no ripped or
  traced game assets (no extracting meshes/textures from BioShock to "match"). Looking
  at screenshots and photos for reference is fine; copying their pixels or geometry is
  not.
- We cannot hold a tablet. Every technique below has a "how we do it in code" route
  (Part 9). Hand-only techniques are explained so we understand *what* the code must
  imitate.

Version notes: written against Blender 5.3.1 (the copy at
`D:\Steam\steamapps\common\Blender\blender.exe`). API names were checked against the
bundled 5.3 RST API docs (`D:\chrome downloads\twitch project\tools\blender_mcp\mcp\blmcp\data\api`)
and several were **run and verified on this machine** (marked VERIFIED).

Who is "Greg Abbot"? Almost certainly **Grant Abbitt** (YouTube "Grant Abbitt",
"Gabbitt Media", site https://gabbitt.co.uk). His site's brand and social links all
point to Grant Abbitt; there is no Blender educator called Greg Abbot that we found.

---

## Contents

1. The professional pipeline, end to end
2. Blockout and base mesh
3. Topology for deformation and faces
4. Sculpting
5. Clothing (knit sweater, trousers, shoes, cloth sim)
6. Hair for a game (cards vs mesh vs curves)
7. Hands and eyes in detail
8. Retopology and LODs
9. How to do all of this from Blender Python (the critical part)
10. Quality checklists and the top amateur mistakes
11. Source list

---

## 1. The professional character pipeline

The same pipeline is taught by Grant Abbitt's *Blender Character Creator* (gabbitt.co.uk,
GameDev.tv: https://gamedev.tv/courses/blender4-character-creator), CG Cookie's
*Modeling Realistic Characters* (https://cgcookie.com/courses/modeling-realistic-characters-with-blender),
Blender Studio's *Stylized Character Workflow* (https://studio.blender.org/training/stylized-character-workflow/)
and in nearly every 80.lv game-character breakdown (e.g.
https://80.lv/articles/game-character-production-from-a-2d-concept,
https://80.lv/articles/the-punisher-clothes-production-retopology-texturing).

| # | Stage | Output | Typical time share | Where amateurs fail |
|---|-------|--------|-------------------|---------------------|
| 0 | Reference + design sheet | PureRef-style board, front/side orthos, height, palette, material swatches | 5-10 % | Skip it; model "from memory" -> generic face, wrong era |
| 1 | Blockout | Low-res primitives / voxel blob showing whole-body proportion & silhouette | 5 % | Jump to the face first; head ends up the wrong size for the body |
| 2 | Base mesh | Clean low quad mesh (1-5k quads) of the body, separate garment shells | 5-10 % | Too dense too early; uneven quads; no symmetry |
| 3 | Sculpt (primary -> secondary -> tertiary) | High-res sculpt, 2-20 M faces per part | 25-35 % | Pores and wrinkles on bad big forms; "blobby" planes; no anatomy |
| 4 | Retopology | Game mesh, 15-35k tris, deformation loops | 10-15 % | Uniform density; no loops at joints; spiral loops on face |
| 5 | UV unwrap | Non-overlapping UVs, consistent texel density, seams hidden | 5 % | Stretched UVs, random scale per island, seams across the face |
| 6 | Bake | Tangent normal, AO, curvature, thickness, ID from high to low | 5 % | Ray distance wrong (artefacts), smoothing splits not matching UV seams |
| 7 | Texture | Albedo, roughness, normal detail, (metal = 0 for cloth/skin) | 15-20 % | Painting shading into albedo, flat single-colour cloth, no wear or variation |
| 8 | Rig + skin | Skeleton, weights, corrective shapes | 10 % | Candy-wrapper wrists, collapsing elbows/shoulders |
| 9 | Export + test in engine | FBX/glTF/our format, LODs, lit test scene | 5 % | Never looked at it under game lighting until the end |

Why most self-taught characters look "basic and bland" (pattern in critique threads on
Polycount and 80.lv interviews):
1. **Weak primary forms**: the big shapes (rib cage, pelvis tilt, skull shape, jaw mass)
   are wrong or soft. No detail fixes this. Pros spend most sculpt time at low resolution.
2. **Everything is symmetrical and evenly smooth**: real people and clothes are
   asymmetric and have hard/soft contrast (sharp crease next to broad soft plane).
3. **No secondary forms**: no cloth folds that tell where gravity and tension go, no
   fat pads, no tendons, no eyelid thickness.
4. **Texture is one colour per material**: real skin has red (ears, nose, cheeks,
   knuckles), yellow (forehead, bony areas) and blue-ish zones (jaw stubble, under eyes).
   Cloth has fibre, pilling, dirt, colour variation, darker seams.
5. **Bad light in the review renders**: always check under 3-point light + an HDRI and
   under our game's actual lighting.
6. **Proportions of an average person look "off" when slightly wrong**: the eye is
   very sensitive to faces. Measure from reference, don't guess.

---

## 2. Blockout and base mesh

### 2.1 Proportion-first: the numbers

Average adult male (1960s American, not a superhero), target height **1.78 m**.
(Andrew Loomis / classic academic canon, used in Grant Abbitt's and Yansculpts'
proportion videos, e.g. "Head Proportions for Sculpting" https://classcentral.com/course/youtube-head-proportions-4-sculpting-detailed-follow-along-tutorial-154329)

- Height = **7.5 heads** (realistic), head height (chin to top of skull) ~ 23-24 cm.
- Chin at 1 head down, nipples at 2, navel ~3, crotch (pubic bone) at 3.75-4 (half
  height), mid-thigh 5, knee ~5.5 (top of patella at ~5.25), ankle ~7.25.
- Shoulder width (deltoid to deltoid) ~ **2 heads** (~45-47 cm); hips ~1.5 heads.
- Arm hanging: elbow at navel/waist level, wrist at crotch level, fingertips at
  mid-thigh.
- Hand length = chin-to-hairline (~19 cm). Foot length ~ 1.1-1.2 head heights (~26-27 cm).
- Head, front view: width ~ 5 eye-widths (eye width ~ 3 cm); eyes sit at **half the
  head height**; brow line at 1/3 of the face (hairline -> brow -> nose base -> chin are
  three equal thirds, each ~6-6.5 cm); mouth corner lines down from pupils; nose wing
  width ~ inner eye-corner spacing; ears from brow line to nose-base line.
- Head, side view: head length (front to back) ~ head height; ear sits just behind the
  midline of the head, tilted back ~15 degrees; neck slopes forward ~15-20 degrees, the
  front of the neck starts well behind the chin.

Scene units: metres, 1 Blender unit = 1 m, character standing at origin, facing **-Y**
(Blender front view), feet on Z=0. Symmetry on X.

### 2.2 Blockout methods (and when to use each)

1. **Primitive blockout** (fastest to script): ellipsoids/capsules for skull, rib cage,
   pelvis, upper/lower limbs, hands as boxes. Only silhouette and mass. Grant Abbitt's
   Character Creator and most FlippedNormals sculpt courses start this way.
2. **Skin modifier** (manual: https://docs.blender.org/manual/en/latest/modeling/modifiers/generate/skin.html):
   draw a stick skeleton of vertices/edges, give each vertex a radius
   (`MeshSkinVertex.radius`), add a Subdivision modifier on top. Gives a *single
   connected quad mesh* with decent loops along limbs. Good for bodies and hands
   (fingers = chains of 3-4 vertices). Weak spot: messy topology at branch points
   (shoulders, crotch), fine for sculpt base, not for final game mesh.
   Settings that work: Skin -> Branch Smoothing 0.5-1.0, Smooth Shading on, then
   Subdivision level 2, then apply both and voxel remesh for sculpting.
3. **Metaballs**: blob shapes that fuse smoothly; quick organic blockout, then
   `object.convert(target='MESH')` and voxel remesh. Good for creatures, less control
   for a realistic man.
4. **Box / edge modelling a base mesh**: the classic route (Grant Abbitt's low-poly
   character videos, Blender Guru-style box modelling): cube -> loop cuts -> extrude
   limbs -> mirror. You end up with a real quad base mesh with loops already near
   where they should be. Best long-term route: **we author one good base mesh once (in
   code as data) and reuse it for every male character** (see Part 9.2).
5. **Voxel blob ("clay") workflow**: join all blockout pieces, voxel remesh at 10-20 mm,
   sculpt big forms, remesh again at 5 mm, 2 mm... (Yansculpts and Danny Mac
   heads start like this.)

### 2.3 Mirror, subdivision levels, density

- Model one half, Mirror modifier on X with **Clipping** and **Merge** (threshold ~0.1 mm)
  on so centre vertices stay on X=0. Apply mirror before asymmetry passes.
- Base mesh density: body 1.5-3k quads (head 500-800 of these). Each Subdivision /
  Multires level multiplies faces x4:
  - 2k base -> L1 8k -> L2 32k -> L3 128k -> L4 512k -> L5 2 M -> L6 8 M.
  - Primary forms: L0-L2. Secondary (folds, muscles, eyelids): L3-L4.
    Tertiary (pores, knit, fine wrinkles): L5-L6 or texture/baked.
- Rule from every sculpt teacher: **don't go up a level until the current level reads
  correctly from 3 m away and in silhouette**.

---

## 3. Topology for deformation and faces

References: Polycount face-topology threads (https://polycount.com/discussion/91387/head-topology),
Polycount wiki FaceTopology (http://wiki.polycount.com/wiki/FaceTopology),
CG Cookie retopology courses, Grant Abbitt "Character Creator" retopology chapter.

### 3.1 General rules

- **Quads everywhere** while modelling; the game mesh is triangulated at export anyway,
  so a few deliberate triangles in flat, non-deforming spots (back of skull, top of
  shoe, under the chin) are fine. Never triangles on the eyelids, lips, mouth corners,
  joints.
- **Poles** (vertex with 3 or 5+ edges): unavoidable; put them in places that do not
  bend or are flat and hidden: cheek plane, temple, back of the head, top of shoulder
  (not in the armpit), on the side of the torso. Never at mouth corners or eye corners
  if you can avoid it, never on the crease of an elbow/knee.
- **Loops follow muscles and the direction of folding.** A loop should run *across* a
  bend axis (rings around the elbow) and *along* skin that stretches (rings around
  the mouth/eyes).
- **Even density, then add where it bends**: smoothly varying face size; no sudden
  dense/sparse jumps (they shade badly and the texel/bake becomes uneven).
- **Density is spent on silhouette and deformation**: silhouette of head, ears, nose,
  fingers, shoes' toe; deformation at mouth, eyes, shoulder, elbow, wrist, knuckles,
  hips, knees.

### 3.2 Face topology described in words and coordinates

Use the head in front view, unit = head height H (~0.235 m), origin at the centre
of the eyes on the midline, +X = character's left.

1. **Eye loops (orbicularis oculi)**: 3-4 concentric rings around each eye opening.
   - Ring 1 = lid edge (the opening), 12-16 verts for game (16 if close-ups).
     Inner corner at x=0.065 H, outer corner x=0.19 H, outer corner ~0.01 H higher
     than inner (slight upward tilt).
   - Ring 2 = lid thickness / lash line (rolled inward 1-2 mm to form lid thickness).
   - Ring 3 = upper lid crease above / lower lid-cheek border below.
   - Ring 4 = orbital rim (brow bone above, cheek top below), joins the forehead
     and the nasal-bridge grid. Same vertex count top and bottom.
2. **Mouth loops (orbicularis oris)**: 4-5 concentric rings.
   - Ring 1 = lip seal line (where lips meet), 16-20 verts for game. Corners at
     x = +/-0.11 H, at height y = -0.36 H.
   - Ring 2 = lip red-line (vermilion border); ring 3 = just outside the lips;
     ring 4 = the **nasolabial loop** (see below); outer ring joins chin & cheeks.
   - Inside: rings continue *into* the mouth for a 2-3 loop mouth bag if the mouth
     opens (our Jack talks rarely; 2 inner loops are enough).
3. **Nasolabial loop**: one continuous loop that starts on the bridge of the nose,
   goes down beside the nose wings (x ~0.07 H), curves around outside the mouth
   corners (x ~0.15 H) and closes under the lower lip above the chin (y ~ -0.48 H).
   This is the loop that lets the smile fold (nasolabial fold) happen. Polycount
   posters also recommend a loop from across the nose around the cheek and through the
   chin for smiling/frowning.
4. **Nose**: the nose wings (alae) are separate small rings (6-8 verts) that sit on
   top of the nasolabial loop's start; nostrils are 1-2 rings pushed in. Bridge is a
   2-3-quad wide strip that runs up between the eyes into the forehead grid.
5. **Poles**: typical 5-poles at (a) where the eye ring 4 meets the nasolabial loop on
   the upper cheek (~x 0.12 H, y -0.12 H); (b) the outer brow/temple (~x 0.25 H,
   y 0.08 H); (c) the jaw corner below the ear; (d) under the chin where the neck grid
   meets the jaw.
6. **Jaw line**: a loop running from the chin along the jaw to below the ear, then up
   in front of the ear to the temple. It separates face from neck and lets the jaw
   open.
7. **Ear**: model separately at first (or as a stump on the game mesh, 150-300 tris)
   and bridge with 8-10 verts to the head; ear helix rim is a loop, concha is pushed in.
8. **Forehead / cranium**: plain quad grid; it can be lower density; poles allowed on
   the back of the head.

Vertex counts that work for a game head (excluding eyes/teeth/hair):
- Close-up hero: 3-5k tris. **Our target: 2.5-4k tris** for the head + neck, plus
  eyeballs 2 x 250-400, teeth + tongue 400-800 (or none if mouth stays closed),
  eyelashes as 2-4 cards per lid.

### 3.3 Body topology

- **Limbs**: ring counts (verts around): upper arm 12, forearm 10-12, wrist 10, thigh
  14-16, calf 12, ankle 10-12, neck 12-16, torso 24-32. Under a sweater/trousers only
  the *garment* is in the game mesh; the body under it is deleted (see 5.6).
- **Shoulder**: loops wrap around the deltoid like a cap. The arm's rings should meet the
  torso through a loop that runs from the collarbone over the shoulder to the
  shoulder blade, and around the armpit. Put the poles on the chest front and the
  back (not in the armpit). Add 1 extra loop at the armpit for the raise-arm pose.
- **Elbow and knee**: **3 rings** across the joint (centre one on the bend axis) and on
  the *inside* of the bend add a wedge (two extra triangles worth of quads made with a
  diamond/"kneecap" pattern) so the inside compresses instead of collapsing. On the
  outside (point of elbow, kneecap), a slightly denser patch keeps volume.
- **Wrist**: 2-3 rings; forearm twist bones or a twist loop to avoid "candy wrapper".
  Our sweater cuff covers the wrist: the cuff is a separate shell, but the tattoo lives
  on the skin just under/above the cuff, so keep 3 rings at the wrist.
- **Fingers**: 6-8 verts around (8 for first-person close-ups; Jack's hands are the
  first-person hands too). Per knuckle **3 rings** (or 2 + 1 wedge on the palm side).
  Fingertip capped with a 2x2 or 3x2 patch; nail is either modelled (1 inset loop) or
  only in the normal/colour map.
- **Hips/buttocks**: loop around the leg at the hip crease (front) that becomes the
  gluteal fold at the back. Pole at the side of the hip.
- **Density target** for a 15-35k tri character split (suggested for our Jack):

| Part | Tris |
|------|------|
| Head + neck (skin) | 3,000-4,000 |
| Eyes (2), teeth/tongue | 800-1,500 |
| Hair cards / shell | 2,000-5,000 |
| Hands (2) incl. wrist | 3,000-4,000 (first person) |
| Sweater (incl. ribbed cuffs/collar/waist, thickness) | 5,000-8,000 |
| Trousers + belt | 3,000-5,000 |
| Shoes (2) | 1,500-2,500 |
| Hidden body parts | 0 (deleted) |
| **Total** | **~18,000-30,000** |

---

## 4. Sculpting

### 4.1 Three ways to have enough geometry

| Method | What it is | Use it for | Notes / numbers |
|--------|-----------|-----------|-----------------|
| **Voxel Remesh** (`Mesh.remesh_voxel_size`, `object.voxel_remesh()`) | Rebuilds the whole mesh as uniform quads of a given size | Blockout and primary stage, merging pieces, fixing stretched areas | Head: 10-20 mm -> 4-6 mm -> 2 mm. Body: 15 mm then 6 mm. Destroys UVs/topology, so before final. VERIFIED works in background. |
| **Dyntopo** (Dynamic Topology) | Adds/removes triangles under the brush | Adding new forms (ears, nose tip, horns), concept sculpts | Detail size "Relative" 8-12 px or "Constant" 1-3 mm. Triangles only, no layers, no UV. Slow on big meshes. Not scriptable in a nice way (brush-dependent). |
| **Multires modifier** | Keeps a low base + subdivision levels with stored displacement | Final sculpt on a good base/retopo mesh, folds, pores, baking source | Base must be clean quads. Go up to L4-L6. Sculpt each level; lower levels stay editable ("reshape" through levels). VERIFIED `object.multires_subdivide(modifier=, mode='CATMULL_CLARK')`. |

Manual: https://docs.blender.org/manual/en/latest/sculpt_paint/sculpting/introduction/adaptive.html
(voxel/dyntopo), https://docs.blender.org/manual/en/latest/modeling/modifiers/generate/multiresolution.html.

The professional standard (Yansculpts, Danny Mac 3D, FlippedNormals) in Blender:
**voxel blockout -> quick retopo/base mesh -> Multires for everything after the primary
forms**. Clothes: simulated or modelled garment -> Multires for folds.

### 4.2 Brushes - what each one is for (Blender 5.3 names)

Since Blender **4.3**, brushes are **assets**. The built-ins live in the *Essentials*
library file `datafiles/assets/brushes/essentials_brushes-mesh_sculpt.blend`
(see https://code.blender.org/2024/07/brush-assets-is-out/ and
https://developer.blender.org/docs/features/asset_system/brush_assets/). The brush
"type" property was renamed `sculpt_tool` -> **`sculpt_brush_type`**. In 5.3 the
Essentials sculpt file contains (VERIFIED by listing the file): Airbrush, Bend Boundary
Cloth, Bend/Twist Cloth, Blob, Blur, Boundary, Clay, Clay Strips, Clay Thumb,
Crease Polish, Crease Sharp, Density, Drag Cloth, Draw, Draw Sharp, Elastic Grab,
Elastic Snake Hook, Erase Multires Displacement, Expand/Contract Cloth, Face Set
Paint, Fill/Deepen, Flatten/Contrast, Grab, Grab 2D, Grab Cloth, Grab Planar Cloth,
Grab Random Cloth, Grab Silhouette, Inflate Cloth, Inflate/Deflate, Layer, Mask,
Nudge, Paint (Blend/Hard/Soft/...), Pinch Folds Cloth, Pinch Point Cloth,
Pinch/Magnify, Plateau, Pose, Pull, Push Cloth, Relax Pinch, Relax Slide, Scene
Project, Scrape Multiplane, Scrape/Fill, Sharpen, Smear, Smear Multires
Displacement, Smooth, Snake Hook, Stretch/Move Cloth, Thumb, Trim, Twist, Twist
Boundary Cloth.

| Brush | Job | Typical radius / strength |
|------|-----|---------------------------|
| **Grab** / Elastic Grab | Move masses (jaw width, skull shape, nose position). Primary stage king. | Large radius (a third of the head), strength 1 |
| **Snake Hook** | Pull out new forms (ears, nose tip on voxel mesh, fabric tails) | Medium, use dyntopo/voxel after |
| **Clay Strips** | Build up planes/muscle masses with square strokes; the main "form" brush | Radius 1-3 cm on a head, strength 0.4-0.6 |
| **Clay** / Clay Thumb | Softer build-up; Clay Thumb smears like a thumb in clay | |
| **Draw / Draw Sharp** | Draw = soft add; Draw Sharp = thin sharp lines (eyelid creases, seams, wrinkles) | Draw Sharp radius 2-5 mm |
| **Crease (Polish/Sharp)** | Cuts creases and pinches their sides: lid folds, nasolabial fold, cloth fold valleys, lip line | strength 0.3-0.5, radius small |
| **Inflate/Deflate** | Swell along normals: lips, fat pads, eyelid roll, knit rib ridges | Low strength 0.1-0.3 |
| **Layer** | Raise/lower by a fixed height without stacking: plateaus, cloth hems, tattoo-free raised scars | Height set in brush (e.g., 1-2 mm) |
| **Smooth** | Relax bumps (Shift key by hand). Laplacian or Surface mode (`smooth_deform_type`) | Keep low; over-smoothing = blandness |
| **Pinch/Magnify** | Tighten edges: crease ridge tops, cloth fold ridges, lip borders | |
| **Flatten/Contrast, Scrape/Fill, Scrape Multiplane** | Create flat planes and sharp intersections: shoe sole edges, leather planes, cheek planes | |
| **Mask** | Protect areas; mask + mesh filter = controllable global changes | |
| **Draw Face Sets** | Paint face-set regions; use to isolate lips/lids, hide parts, drive cloth filter | |
| **Cloth brushes** (Grab Cloth, Pinch Folds Cloth, Push Cloth, Expand/Contract...) | Simulated fabric folds under the brush (Pablo Dobarro's sculpt-cloth solver, Blender 2.83+, collisions 2.91 - https://developer.blender.org/docs/release_notes/2.91/sculpt/) | Needs a decent even density, e.g. 2-4 mm quads |
| **Boundary / Pose** | Bend open edges (sleeve ends, hems) / pose a limb with a falloff | |
| **Relax Slide** (`TOPOLOGY` type) | Even out topology without changing shape | |
| **Scene Project** (new, 5.2) | Projects the surface onto other scene objects (shrinkwrap-like) | See https://developer.blender.org/docs/release_notes/5.2/sculpt/ |

Mesh filters (whole-mesh brushes, `sculpt.mesh_filter` - VERIFIED in a GUI session):
SMOOTH, SCALE, INFLATE, SPHERE, RANDOM, RELAX, RELAX_FACE_SETS, SURFACE_SMOOTH,
SHARPEN, ENHANCE_DETAILS, ERASE_DISPLACEMENT. With a mask they become precise local
tools ("mask the lips, inflate 0.1"; "sharpen cavities to crisp the knit").

### 4.3 How pros build forms: primary -> secondary -> tertiary

- **Primary** = big masses and silhouette: skull ovoid, jaw block, cheekbone mass,
  neck cylinder, rib cage egg, pelvis box, limbs' taper. Check silhouette in a
  matte-black flat-shaded view. 60-70 % of the "realism" lives here.
- **Secondary** = forms on the masses: brow ridge, eye socket, nose shape,
  zygomatic arch, temporal hollow, masseter, philtrum, lip shapes, chin pad,
  sternocleidomastoid, collarbones, trapezius slope, garment folds, shoe welt.
- **Tertiary** = surface: pores, fine wrinkles (crow's feet, forehead lines -
  Jack is young, keep it subtle), lip vertical lines, knit stitches, fabric weave,
  leather grain, nail ridges, stubble shading. For a game, tertiary goes
  mostly into **textures** (baked normal + tiling detail normal), not geometry.

Rule: finish a level across the *whole* character before going down a level
(FlippedNormals' "work the whole thing at the same level of finish" advice;
Grant Abbitt does the same per stage in Character Creator).

### 4.4 Sculpting a realistic male head - step order

(Approach common to Yansculpts *Master Sculpting Heads* https://yansculpts.gumroad.com/l/mastersculptingheads,
https://blendermarket.com/products/master-sculpting-heads-3d-blender-course, Danny Mac's head
course https://80.lv/articles/check-out-this-course-learn-how-to-sculpt-a-stylized-head-in-blender,
FlippedNormals *Head Anatomy and Sculpting Exercises*
https://flippednormals.com/product/head-anatomy-and-sculpting-exercises-tutorial-24067,
CG Cookie *Intro to Sculpting the Human Head* https://cgcookie.com/lessons/intro-to-sculpting-the-human-head.)

1. Sphere for the cranium + a box for the jaw/face; voxel 10 mm. Set front + side
   reference cameras (9.8).
2. Place landmarks first: brow line, eye line (half), nose base, mouth line, chin,
   ear position. Mark them with Draw Sharp lines or (in code) empty objects.
3. Eye sockets: push in a socket the size of an eyeball (24 mm diameter eyeball,
   socket a bit larger); the brow ridge overhangs the eye; the eye sits ~8-10 mm
   behind the brow ridge in side view.
4. Nose: a wedge from the brow down; bridge narrowest between the eyes; ball tip,
   two alae wings, columella; nostrils visible from below.
5. Mouth barrel: the teeth form a cylinder - lips wrap around it (don't sculpt
   lips on a flat face; that's a top amateur tell). Upper lip has a "cupid's bow" and a
   tubercle (small bump in the middle); lower lip is fuller and has two
   lobes; corners sink inward into a small pit (modiolus).
6. Cheekbones (zygomatic) and the hollow under them; masseter at the jaw angle;
   temple hollow behind the eye.
7. Ears: C shape, helix rim, antihelix Y, tragus, lobe; ear is ~6 cm high, angled
   back; from the back the ear stands ~15-20 degrees off the skull.
8. Eyelids: on top of the eyeball - real thickness 2-3 mm; upper lid covers the top
   1-2 mm of the iris; lower lid touches the bottom of the iris; upper lid has a
   crease ~8-10 mm above the lash line; inner corner has a pink caruncle.
9. Neck: sternocleidomastoid from behind the ear to the sternum notch; Adam's apple
   for men; trapezius slope.
10. Break symmetry: slightly different eye heights (1 mm), nose a hair off centre,
    one mouth corner a bit higher; do it *at the end*, after Mirror is applied.
11. Tertiary: pores via alphas (4.6) at Multires L5-L6 or in texture.

Jack's look (from memory of the 2007 game, verify against your own screenshots):
young man, 20s, short dark brown hair with a side part, clean shaven, neutral
"everyman" face; dark knit sweater (check from your screenshots whether a shirt
collar shows at the neck). Keep the specifics original: we design our own face and
never trace the game's.

### 4.5 Hands, lips, eyelids, ears, cloth folds - sculpting notes

- **Hands** (see Part 7 for proportions): block as a mitten, cut fingers, define
  palm pads (thenar at thumb, hypothenar on little-finger side, three pads under the
  finger bases), knuckles as small bony bumps on the back, folds of skin over the
  knuckles when fingers are straight, creases on the palm side at each joint. Nails
  flat and set slightly into the skin with a cuticle fold.
- **Lips**: sharp vermilion border (Crease Sharp lightly, then Pinch), soft inner
  part (Inflate low), vertical micro-lines at tertiary level.
- **Eyelids**: always model on top of an eyeball object so they wrap; Layer brush to
  add lid thickness; Crease for the lid crease.
- **Clothing folds** - the 7 classic fold types (from costume drawing,
  used in Marvelous/ZBrush breakdowns e.g.
  https://80.lv/articles/how-to-create-wwii-inspired-trousers-with-marvelous-designer-zbrush):
  pipe (hanging fabric), zigzag (compressed at knee back/elbow inside), spiral
  (around a twisting limb, sleeves), half-lock (where a tube bends sharply: back of the
  knee, inside elbow), diaper (between two support points: under the arm, crotch),
  drop (falling from one point), inert (lying on the floor). Rule: **folds start
  at tension points** (shoulders, armpits, belt, knees) and **radiate toward the
  open side**. Sculpt: Cloth brush or Clay Strips for the mass, Crease for the
  valley, Pinch the ridge, Smooth lightly the slopes. Keep big quiet areas between fold
  groups - a uniform field of wrinkles is the amateur look.

### 4.6 Skin pores and wrinkles with alphas

- Pores: brush texture = a tiling pore alpha, stroke method "Drag Dot" or "Space"
  with spacing 50-100 %, texture mapping **Area Plane** (default since 4.3 per the
  brush-assets PR https://projects.blender.org/blender/blender-assets/pulls/11),
  strength 0.05-0.15 on Multires L5/L6. Different pore sizes per zone: nose & cheeks
  large, forehead medium, lips none, eyelids fine wrinkles.
- Make our own alphas (originality): render a height field in Blender (Voronoi
  "distance to edge" + noise in a shader, baked to 2048x2048 16-bit PNG, tileable
  with Mapping in 0..1). See 9.7.
- For the game: pores live in a **tiling detail normal map** (e.g., 512 px tile
  repeated 8-16 times across the face UV), masked by a "pore intensity" channel.
  Baking pores from geometry into a 2k head map also works.

---

## 5. Clothing

### 5.1 Approach options

1. **Pattern + cloth simulation** (Marvelous Designer way, done in Blender): flat 2D
   panels with real sewing-pattern shapes, sewn around the body and simulated.
   Most realistic folds and fit. Breakdown examples:
   https://80.lv/articles/designing-clothes-for-a-3d-character-in-marvelous-designer/,
   https://80.lv/articles/making-a-dress-and-a-leather-jacket-in-marvelous-designer/.
2. **Shell from the body** (fast): duplicate body faces under the garment, Solidify /
   push out 3-10 mm, inflate, then sculpt folds. Good for tight knit and the starting
   point of a sweater (knit hugs the body but has soft folds at elbows/waist).
3. **Box-model the garment** with the folds sculpted after (shoes, belts).

### 5.2 Blender cloth simulation recipe (Cloth modifier)

Manual: https://docs.blender.org/manual/en/latest/physics/cloth/index.html
(settings pages: physical_properties, shape, collisions).

Setup:
1. Body = **collision object** (`Collision` physics): Thickness Outer **2-5 mm**
   (`collision.thickness_outer = 0.003`), Friction 5-10. Use a *simplified, closed*
   body proxy (voxel remeshed 1-2 cm) for speed; the arms in A-pose (arms ~45 degrees
   down) to match the rig bind pose.
2. Garment panels: flat grids or panels with even triangle/quad size **8-15 mm**
   (finer = finer folds, slower). Seam edges between panels = loose **edges with no
   faces** (manual: "Sewing springs are created by adding extra edges to a cloth mesh
   that are not included in any faces").
3. Cloth settings (bpy names in brackets, VERIFIED present in 5.3 `ClothSettings`):
   - Quality steps `quality` 8-15.
   - Mass `mass` 0.15-0.3 kg (knit is heavy-ish: 0.3; cotton shirt 0.15).
   - Stiffness: tension/compression `tension_stiffness` / `compression_stiffness`
     **5-15** (knit is stretchy: 5-8; trousers wool: 15-20); shear 5-10;
     bending `bending_stiffness` knit 0.5-2, wool trousers 5-10, leather 50+.
   - Damping: tension 5, bending 0.5, air 1.
   - **Sewing**: `use_sewing_springs = True`, `sewing_force_max` 5-20 (manual warns
     0 = unbounded and unstable at start).
   - **Shrink**: `shrink_min` 0.0-0.1 to shrink the garment so it hugs (positive
     shrinks; negative grows). Use a vertex group (`vertex_group_shrink`) to shrink only
     the cuffs/waistband (ribbing is tight).
   - **Pressure** (`use_pressure`, `uniform_pressure_force` 1-5): only for closed
     volumes (pillows, puffy jackets); not normally for a sweater.
   - **Pinning**: `vertex_group_mass` = pin group (waistband of trousers pinned
     to the belt line, collar pinned during settle), `pin_stiffness` 1-5.
   - **Internal springs** (`use_internal_springs`) to keep thickness of thick parts
     (shoe uppers if simulated - normally don't).
   - Self collision on (`collision_settings.use_self_collision`, distance 1.5-3 mm)
     for overlapping folds.
   - Gravity on; run 50-150 frames; pick the frame that looks settled; apply the
     modifier at that frame (`object.modifier_apply` after `frame_set`).
4. Two-pass trick: first sim with gravity off + sewing to close the garment around the
   body, then a second sim with gravity on to settle it.
5. Then: **Solidify** for thickness (knit sweater 3-5 mm, trousers 1.5-2 mm,
   `use_rim` on, `use_even_offset` on), then Multires and sculpt cleanup: kill sim
   noise (Smooth / Surface smooth filter), sharpen important folds (Crease + Pinch),
   remove fold *clutter* (keep 3-6 big folds per sleeve).

Sculpt-mode cloth alternative: the **Cloth Filter** (manual
https://docs.blender.org/manual/en/latest/sculpt_paint/sculpting/tools/cloth_filter.html)
- Gravity / Inflate / Expand / Pinch / Scale on masked or face-set regions; masked
vertices act as pins. In code it is modal (see 9.4 - not usable headless).

### 5.3 The knit sweater (Jack)

Construction of a real 1950-60s men's pullover: front, back, two sleeves (set-in or
raglan), **ribbed** hem band (waist, 6-8 cm), ribbed cuffs (6-8 cm), ribbed crew neck
(2.5-3.5 cm). Body knit = stockinette (V stitches) or a fine-gauge jersey. Ribbing
= alternating raised/sunken columns (1x1 or 2x2), tighter than the body so it
gathers.

Steps:
1. Shell from body (5.1 #2) or simulate 4 panels (front, back, 2 sleeves).
   Ease (looseness): body 2-4 cm larger in circumference than the chest; sleeves loose,
   gathered at the cuffs.
2. Bands as separate loops of geometry: cuff = tube 7 cm long, 2-3 mm thicker than
   sleeve; in the game mesh, make the **rib ridges real geometry only on the
   silhouette edge** (a ring of 24-48 verts with alternating radius +-0.7 mm) and
   the rest in the normal map.
3. Folds: knit is thick and stretchy -> **few, soft, rounded folds**: bunching at the
   inside elbow (zigzag), soft horizontal folds above the waistband (fabric blouses
   over the band), diagonal tension folds from the armpit to the chest when arms are
   down, sleeve gathers above the cuffs. No sharp crisp cotton creases.
4. Knit detail: a **tiling knit normal + height map** (stockinette V stitches,
   ~4-6 stitches per cm for fine-gauge machine knit of the era; ~5 rows per cm). One
   tile = e.g. 8 x 8 stitches -> 512 px. UV the sweater so **stitch columns run
   vertically** on the body and **along the sleeve** (UV islands straightened along
   the sleeve axis). Ribbing has its own tile (vertical ribs).
5. Texture: dark navy/charcoal wool with slight hue variation per stitch row (wool
   is never flat), pilling and fuzz (lighter speckle on high points), worn elbows,
   darker in the folds (AO).
6. Fuzz silhouette (optional): a thin shell of alpha "fuzz" cards along the
   silhouette is overkill for 15-35k; skip unless close-ups.

### 5.4 Trousers (1960s wool slacks)

- High waist (at the navel), belt with loops, front pleats optional, straight
  leg, cuffed hem ("turn-ups") or plain, slight break over the shoe.
- Sim panels: front-left/right, back-left/right, waistband pinned. Or shell from the
  legs + sculpt.
- Folds: crotch diaper folds, knee back half-lock/zigzag, hem gathering on the
  shoe ("break"), a crisp front crease line (pressed trousers - Draw Sharp/Crease
  down the front of each leg, it's a 1960s tell).
- 80.lv WWII trousers breakdown for fold reading:
  https://80.lv/articles/how-to-create-wwii-inspired-trousers-with-marvelous-designer-zbrush

### 5.5 Shoes (1960s leather oxford/derby)

Hard-surface-ish. Josh Gambrell-style principles for clean hard surface in Blender:
support loops or bevels on edges + **Weighted Normal** modifier after the bevel (Keep
Sharp on) so flat panels shade cleanly with few polygons (general bevel+weighted
normal practice: https://polycount.com/discussion/238054/weighted-normals-mid-poly-workflow-clarification).
Parts: sole (flat slab with a welt, 1-1.5 cm thick, heel 2.5 cm), upper (from a
last shape), toe cap seam, laces (in normal map or 1-2 cards), stitching in the
normal map. Leather creases across the toe flex line. 1,000-1,200 tris per shoe.

### 5.6 Separate garments vs combined

- **Sculpt and bake** garments as separate objects (clean, easy to fix).
- **Game mesh**: combine into one skinned mesh (or 2-3 material sections: skin,
  clothes, hair), **delete the body under clothes** (no z-fighting, saves tris), keep
  a small overlap (1-2 cm) where garments meet (sweater hem over trousers waistband)
  so no gap opens when bending.
- Weight the garment from the body (Data Transfer modifier, vertex groups, nearest
  face interpolated) then fix by hand/code.

---

## 6. Hair (short 1960 side-parted men's cut)

Style: short back and sides (tapered, 1-2 cm), longer on top (4-6 cm), side part on
the character's left, combed back/over with pomade sheen (slightly wet look), clean
hairline. Pomade + short hair is good news: it is **close to the scalp** and reads
well with a "helmet + cards" approach.

### 6.1 Options

| Method | Pros | Cons | For us |
|-------|------|------|--------|
| **Mesh hair (sculpted helmet)** | Cheap (500-1500 tris), no alpha sorting, very stable | Looks plasticky unless textured very well; hard hairline | Base layer only |
| **Hair cards** (alpha strips) | Industry standard for games; realistic edges/hairline | Alpha sorting / overdraw; needs good textures and placement | **Main layer** |
| **Hair Curves** (Blender 3.3+ `Curves` object, sculpt_curves, node assets) | Realistic grooming, procedural (node assets in 5.3 `procedural_hair_node_assets.blend`) | Can't go to the game directly; must be baked to cards/textures | **Authoring tool**: groom strands, bake cards textures from them |

Recommended layered approach (used in FlippedNormals' real-time hair tutorial
https://flippednormals.com/product/real-time-game-ready-hair-creation-629 and the 80.lv
Blender hair cards tutorial https://80.lv/articles/tutorial-create-game-ready-hair-with-hair-cards-in-blender):
1. **Scalp layer**: hair-colour painted on the scalp skin texture + a sculpted
   helmet 2-5 mm above the scalp with a hair-flow normal map. This kills see-through
   gaps.
2. **Base cards**: wide cards (2-4 cm wide) following the flow, 3-4 segments long,
   conforming to the helmet (shrinkwrap with offset 1-3 mm).
3. **Breakup cards**: narrower cards on top with fewer strands, alpha-cut, along the
   part line and front.
4. **Hairline / flyaway cards**: thin, very transparent, at the hairline, temples,
   neck taper.
Card counts for a short cut: 80-200 cards, 2,000-5,000 tris.

### 6.2 Making the card textures (original, from our own strands)

- In Blender, groom a strip of Hair Curves (or generate curves with Geometry Nodes)
  lying flat in a 1x1 frame, render/bake top-down orthographic to textures:
  - **Alpha** (coverage), **Root-to-tip gradient** (for darkening roots), **ID / random
    per strand** (colour variation), **Depth/height**, **Normal** (tangent), **Flow**
    (direction map, for anisotropic highlight).
  - Atlas: 2048x2048 with 8-16 strips of different widths/densities.
- Free GN route: Daniel Bystedt's hair-cards-from-curves setup
  (https://80.lv/articles/free-hair-cards-from-curves-setup-for-blender) - it takes a set
  of curves, a set of card meshes and a surface. Paid add-ons exist (Cardify,
  RapidHair) - not needed; and check licences if ever used.
- Shader (our D3D11): alpha test (clip 0.3-0.5) for most of the card + **alpha
  to coverage** with MSAA if available, or a two-pass (opaque clip pass then
  blended pass). Kajiya-Kay / Marschner-lite anisotropic specular using the flow
  (tangent) direction gives the pomade shine. Roots darker, tips lighter.
- Order cards from inside to outside in the index buffer to reduce sorting issues.

### 6.3 Hair curves in Blender 5.x from code

- `bpy.ops.object.curves_empty_hair_add()` creates a Curves object attached to the
  selected surface (VERIFIED operator present in 5.3); curves edited with
  `sculpt_curves` brushes (Add, Comb, Cut, Puff, Smooth, Density...) - those are brush
  assets in `essentials_brushes-curve_sculpt.blend`.
- Procedural hair node groups (Blender 3.5+): `datafiles/assets/nodes/procedural_hair_node_assets.blend`
  (Generate Hair Curves, Interpolate Hair Curves, Clump, Curl, Frizz, Trim, Smooth,
  Duplicate, Hair Curves Noise ...). In code: append the node group and add a Geometry
  Nodes modifier using it.
- Writing curves directly: `curves = ob.data` (`bpy.types.Curves`), `curves.add_curves(sizes)`
  then set `curves.position_data` / attributes via foreach_set. Convert to a mesh
  (ribbons) with Geometry Nodes "Curve to Mesh" with a 2-point profile line -> that is
  literally a hair card generator.

---

## 7. Hands and eyes in detail

### 7.1 Hands (first-person hands - most-seen asset in the mod!)

Proportions (adult male; hand length ~19 cm wrist crease to middle fingertip,
palm width ~8.5-9 cm):
- Palm length ~ finger length (middle finger ~ 8-8.5 cm, palm ~ 10-10.5 cm).
- Finger lengths relative to middle (=1.0): index 0.92, ring 0.95, little 0.75-0.8.
  Thumb tip reaches about the middle of the index finger's first phalanx
  (proximal) when held against the hand.
- Phalanges of each finger in ratio roughly **1 : 0.7 : 0.5** (proximal, middle,
  distal) - close to golden ratio, a famous rule.
- Knuckle line (metacarpal heads) is an **arc**, not straight: middle highest; the
  finger base line on the palm side sits *lower* than the knuckles on the back
  (fingers look shorter from the palm side because the palm skin web covers the first
  phalanx by ~1/3).
- Fingers are not cylinders: flattish on the palm side, squarer on the back; they
  taper slightly; they converge toward a point when bent into a fist.
- Thumb: 2 visible phalanges + the big thenar mass; rotated ~90 degrees from the
  fingers - the thumb nail faces sideways when the hand is relaxed.
- Knuckle creases: back side - 2-3 wrinkle arcs over each finger joint (more over
  middle joints); palm side - one crease at the distal joint, two at the middle joint,
  the finger-base crease; palm: three main lines (thenar crease, proximal and distal
  transverse). Sculpt them with Crease at very low strength, or bake from a detail
  pass, or paint into the normal map.
- Nails: ~ 60 % of the distal phalanx length, slightly curved across, a free
  edge 1-2 mm, a cuticle/eponychium fold; white lunula only on thumb/index.
- Tendons on the back of the hand fan from the wrist to each knuckle, visible when
  the hand spreads; veins (subtle, 1960 young man).
- Relaxed pose for the bind pose: fingers slightly curled (10-20 degrees per joint),
  thumb relaxed, spread ~5 degrees. This makes weights better than a flat hand.
- Chain tattoo on the wrists (Jack's look): **design our own chain**: e.g. a ring
  of 9-11 oval links around each wrist, link ~10 x 6 mm, rendered as a decal into the
  skin colour texture (dark blue-black, slightly blurred and greenish/blue faded old
  ink, with softer edges - tattoo ink sits under the skin, so keep it inside the skin
  shading, not glossy). Do it procedurally (9.7) on a cylindrical UV region around the
  wrist so links meet without a seam.

### 7.2 Eyes

Separate meshes, the way all pro real-time characters are built
(e.g. Epic's eye setup and most 80.lv portrait breakdowns):
1. **Eyeball/sclera + iris**: a sphere 24 mm diameter (adult eyeball ~24 mm).
   Iris ~ **11.5-12 mm** wide, pupil 3-5 mm (game: animated or fixed ~4 mm). The iris
   is a **concave/flat disc slightly sunk** behind the cornea (iris plane 2-3 mm
   behind the cornea apex) - this gives parallax and the "real eye" depth.
2. **Cornea**: a separate transparent bulge (sphere section of radius ~7.8 mm on the
   front), glossy, refractive look faked in shader (or skipped: put the highlight
   in a separate glossy shell). In our D3D11: draw the cornea as a blended glossy
   shell, or make the eye one mesh with a parallax iris shader.
3. **Tear line / meniscus** ("tearline"): a thin strip mesh (1-2 quads wide) along the
   lower and upper lid edges where the lid meets the eyeball, wet and glossy,
   semi-transparent - hides the hard intersection between lid and eyeball.
4. **Eye occlusion / "eye shadow" shell**: a thin transparent mesh over the eye with
   a soft dark gradient near the lids - fakes contact shadow so the eye doesn't glow.
5. **Caruncle** (pink inner corner) on the head mesh.
6. **Eyelid thickness**: 2-3 mm visible lid edge (the "waterline") between lashes and
   eyeball; lashes on the outer edge of it. Upper lid casts a shadow on the eyeball
   (occlusion shell does that).
7. Sclera colour is not white: off-white grey/cream with a little pink/red in the
   corners and tiny veins; iris has radial fibres, darker limbal ring at its edge.
8. Eyelashes: 2-4 cards per upper lid (curving up/out), 1-2 for lower lid, 60-120 tris
   total per eye. Eyebrows: cards or painted + normal (Jack's brows: dark, medium).
9. Rig: eye bones at the eyeball centre; lids follow the eye a little (upper lid
   moves ~ 1/3 of eye pitch) via corrective shape keys or bones.

---

## 8. Retopology and LODs

### 8.1 Manual retopology (most control)

Blender setup (Grant Abbitt's and CG Cookie's retopo lessons use the same base):
- New mesh object "Retopo" with **Snap** to Face (Face Project or Face Nearest), "Snap
  With: Closest", **Project individual elements** on; overlay: **Retopology** overlay
  (Viewport Overlays -> Retopology, offset ~0.01 m) so the new mesh draws over the
  sculpt.
- Modifiers on the retopo: **Mirror** (clipping) -> **Shrinkwrap** (target sculpt,
  Wrap Method *Project* or *Nearest Surface Point*, Wrap Mode *On Surface*, offset
  0.5-1 mm) - keep Shrinkwrap *below* Mirror and above Subdivision preview.
- Process: draw the important loops first (eye rings, mouth rings, nasolabial loop,
  jaw line, neck ring, limb rings), then fill between with quads (F2-style fill,
  Grid Fill, Bridge Edge Loops). Then relax (Smooth Vertices with "keep on surface"
  through the shrinkwrap).
- Poly Build tool (Ctrl-click quads) for hand work.

### 8.2 Automatic options

| Tool | What | Verdict |
|------|------|---------|
| **QuadriFlow** (`object.quadriflow_remesh(target_faces=...)`, built in) | Field-aligned quad remesher | OK for props and quick sculpt bases; *not* for face deformation. Note: it returned CANCELLED in our background test on a voxel-remeshed Suzanne (non-manifold/job issues) - check face count after calling. |
| **Voxel Remesh** | Uniform grid quads | Sculpt only, never final |
| **Instant Meshes** (free, BSD licence, https://github.com/wjakob/instant-meshes) | Field-aligned quads with paintable orientation and edge-length target | Good bodies/clothes start; still fix face loops by hand |
| **Quad Remesher** (Exoside, commercial add-on) | Best automatic quads, guides via curvature and edge loops | Commercial - licence decision needed, not required |
| **Decimate** | Triangle reduction | LODs and static props, not deformation topology |
| **Shrinkwrap a template** (our method, 9.2) | Our own base mesh topology fitted onto each new sculpt | **Best for us** - loops are right by construction |

What is acceptable for a game rig:
- Faces: clean concentric loops (no auto-remesh faces).
- Garments: automatic quads are acceptable on the torso/back if joints have the
  ring loops; hard-to-see triangles OK.
- Density: matches the bake (no huge triangles across curved forms - the normal map
  can't fix a faceted silhouette).
- No non-manifold, no interior faces, no zero-area faces, normals consistent,
  tris max 3-5 % in deforming areas.

### 8.3 LODs

- LOD0 = full (25-30k). LOD1 = 50 % (decimate garment folds geometry, cards reduced
  by merging), LOD2 = 25 % (one-piece hair helmet, no eye shells), LOD3 = 10 %
  (imposter-ish silhouette). Distances for a co-op 4-player game: LOD1 at ~8-10 m,
  LOD2 ~20 m, LOD3 ~40 m (tune by screen size, e.g. switch when the character is
  < 50 % / 25 % / 10 % screen height).
- Blender: `Decimate` modifier (`decimate_type='COLLAPSE'`, `ratio`, `use_symmetry`,
  vertex group to protect face/hands) after duplicating LOD0 with weights - decimate
  keeps vertex groups, so skinning carries over. Re-bake normals for LOD1/2 or reuse
  LOD0 maps (same UVs if decimation preserves UV seams: `delimit` UV).

---

## 9. How to do this from Blender Python scripts

This is the core of our method. We replace the tablet with **data + math**: landmarks,
falloff fields, cross-section lofts, procedural displacement, simulation and filters.
Hand-sculpting operators can be driven by code too, with limits listed below.

### 9.0 What we VERIFIED on this machine (Blender 5.3.1)

| Thing | Result |
|------|--------|
| `bpy.ops.brush.asset_activate(asset_library_type='ESSENTIALS', relative_asset_identifier="brushes/essentials_brushes-mesh_sculpt.blend/Brush/Draw")` | FINISHED; `tool_settings.sculpt.brush` becomes the linked Essentials brush |
| Setting `brush.strength = 0.2` on the activated Essentials brush from Python | Works (`is_editable` True from Python, even though the UI can't edit Essentials) |
| Own brush: `bpy.data.brushes.new("MyClay", mode='SCULPT')`, `sculpt_brush_type='CLAY_STRIPS'`, `asset_mark()`, then `asset_activate(asset_library_type='LOCAL', relative_asset_identifier="Brush/MyClay")` | Works - **this is how to make controllable brushes in code** |
| `bpy.ops.sculpt.brush_stroke(stroke=[...])` in **background mode** (`-b`) | **Fails**: poll() - needs a 3D View region |
| `brush_stroke` in a GUI session via `context.temp_override(window, area, region)` with `mouse` = (0,0) | FINISHED but **did nothing** (the stroke starts by ray-casting the mouse; must hit the mesh) |
| `brush_stroke` with `mouse` / `mouse_event` = projected screen coords of the target points (`bpy_extras.view3d_utils.location_3d_to_region_2d`) | **Works** - real sculpt displacement |
| `sculpt.mesh_filter(type='INFLATE', strength=0.3)` in GUI session | Works |
| `sculpt.mesh_filter` in background mode | **Crashes Blender 5.3.1** (EXCEPTION_ACCESS_VIOLATION in the sculpt undo push - no undo stack in -b) |
| `sculpt.cloth_filter(...)` called from Python | Returns PASS_THROUGH / "Invalid operator call" - it is modal (needs mouse events). Use the Cloth modifier instead. |
| `object.voxel_remesh()` (with `mesh.remesh_voxel_size`) in -b | Works |
| `object.multires_subdivide(modifier="Multires", mode='CATMULL_CLARK')` in -b | Works |
| `object.quadriflow_remesh(target_faces=3000)` in -b | Returned CANCELLED in the test - don't rely on it headless |
| `tool_settings.sculpt.unified_paint_settings` | In 5.x the unified size/strength settings are per paint mode (on `tool_settings.sculpt`) |

So we have two execution modes:
- **Headless (-b)**: everything that is pure data: bmesh, numpy vertex math,
  modifiers (apply), remesh, multires reshape, cloth modifier sim, baking (Cycles),
  geometry nodes. *This should be 90 % of our work.*
- **GUI session** (Blender launched normally with `-P script.py` and a timer, or via
  the Blender MCP connection to a live Blender): sculpt operators - brush strokes, mesh
  filters, mask/face set tools. Use them for things that are easier as strokes
  (cloth-brush folds, crease lines along a path).

### 9.1 Version changes to know (3.x -> 4.x -> 5.x)

- **4.3: brushes became assets.** `bpy.data.brushes["Draw"]` no longer reliably exists
  in a new file; activate via `bpy.ops.brush.asset_activate`. `Brush.sculpt_tool` ->
  `Brush.sculpt_brush_type`. `tool_settings.sculpt.brush` is **read-only**
  (`Paint.brush` "Active brush (readonly)" in the 5.3 API) - you can't assign a brush,
  you activate an asset. Texture mapping default became Area Plane.
  (https://code.blender.org/2024/07/brush-assets-is-out/,
  https://docs.blender.org/manual/en/latest/sculpt_paint/brush/brush_management.html)
- **4.1**: Auto Smooth removed from meshes -> use "Smooth by Angle" modifier/node or
  `mesh.shade_smooth()` + custom normals; Musgrave texture node merged into Noise.
- **4.2**: EEVEE Next (light probes, shadows changed) - affects preview renders only.
- **4.0-4.x**: Bone collections replace armature layers; node groups as modifiers
  everywhere; `bpy.ops.object.mode_set` unchanged.
- **4.x sculpt**: big sculpt performance rewrite (Hans Goudey) - large multires meshes
  are much faster; mesh filter list now includes ENHANCE_DETAILS and ERASE_DISPLACEMENT.
- **5.0**: UI overhaul; sculpt template overlays default; tablet pressure curves for
  size/strength/jitter; sculpt topology operators report memory to undo
  (https://developer.blender.org/docs/release_notes/5.0/sculpt/).
- **5.2 LTS**: Scene Project brush (https://developer.blender.org/docs/release_notes/5.2/sculpt/).
- **5.3**: Transform "Only Pivot" option (https://developer.blender.org/docs/release_notes/5.3/sculpt/).
- Trim tools have `trim_solver='MANIFOLD'` (new manifold boolean solver) in 5.x.
- Always check signatures in the bundled RST:
  `D:\chrome downloads\twitch project\tools\blender_mcp\mcp\blmcp\data\api\bpy.ops.sculpt.rst`.

### 9.2 Building base meshes from code with proper loops (bmesh)

Principle: **topology is designed once, as data; shape is fitted many times.**
Hand modellers spend hours on loops; we write the loop layout as code
(cross-section lofts for limbs/torso/fingers, a hand-authored head cage for the face)
and then fit it to proportions and to sculpts with landmarks + shrinkwrap.

**A. Cross-section loft (limbs, torso, fingers, sleeves, trouser legs).** Every limb is
a list of stations along a spine curve; each station is an ellipse (or a custom
profile) with the same vertex count, so loops are guaranteed and edge flow follows the
limb. Put 3 stations close together at each joint (the elbow/knee/knuckle rule in 3.3).

```python
import bpy, bmesh, math
from mathutils import Vector

def loft(bm, stations, ring_n, cap_start=True, cap_end=True):
    """stations: list of (center Vector, x_axis Vector, y_axis Vector, rx, ry).
    Axes must be unit length and perpendicular to the spine. Returns the rings."""
    rings = []
    for c, ax, ay, rx, ry in stations:
        ring = []
        for i in range(ring_n):
            a = 2.0 * math.pi * i / ring_n
            ring.append(bm.verts.new(c + ax * (rx * math.cos(a)) + ay * (ry * math.sin(a))))
        rings.append(ring)
    for r0, r1 in zip(rings, rings[1:]):
        for i in range(ring_n):
            j = (i + 1) % ring_n
            bm.faces.new((r0[i], r0[j], r1[j], r1[i]))
    if cap_start:
        bm.faces.new(list(reversed(rings[0])))   # n-gon cap; grid-fill it later
    if cap_end:
        bm.faces.new(rings[-1])
    return rings

bm = bmesh.new()
stations = []   # fill from the proportion table (Part 2.1); radii in metres
# e.g. upper arm rx=0.050 ry=0.045 ... elbow 3 rings 1.5 cm apart ... wrist rx=0.030 ry=0.022
me = bpy.data.meshes.new("ArmBase"); bm.to_mesh(me); bm.free()
ob = bpy.data.objects.new("ArmBase", me); bpy.context.collection.objects.link(ob)
```

Joining limbs to the torso: plan ring counts so they match. Delete a patch of torso
quads whose boundary has the same vertex count as the arm ring (e.g. a 2x4 patch has 12
boundary verts for a 12-vert arm) and call
`bmesh.ops.bridge_loops(bm, edges=hole_edges + arm_end_edges)` (VERIFIED 5.3 signature:
`bridge_loops(bm, edges=[], use_pairs=False, use_cyclic=False, use_merge=False,
merge_factor=0, twist_offset=0)`). n-gon caps become quads with
`bpy.ops.mesh.fill_grid(span=ring_n//4)` in Edit Mode on the selected boundary loop
(`bmesh.ops.grid_fill` needs two rails, i.e. the loop pre-split into two edge chains),
or stay n-gons on a sculpt-only base (voxel remesh removes them).

**B. Head cage as data.** Design (once) a ~600-900 quad head topology stored as JSON:
`{"verts": [[x,y,z]...], "faces": [[i,j,k,l]...], "loops": {"eye_L_1": [...], "mouth_1":
[...], "nasolabial_L": [...]}, "seams": [[i,j]...], "landmarks": {"pupil_L": vid,
"mouth_corner_L": vid, "nose_tip": vid, "chin": vid, ...}}`. Build it with the layout of
3.2: a generator script makes the concentric eye/mouth rings from parametric ellipses
and fills between them with bridge/grid-fill; then we inspect renders of the wireframe
and fix by editing the data. Every head we ever make is this cage, fitted: same UV
layout, same loops, same rig weights, same shape key names - "base mesh wrapping", the
way studios keep heads consistent. It also makes our ARKit-style facial shape keys
transferable between characters.

**C. Skin modifier from code** (quick sculpt bases):

```python
me = bpy.data.meshes.new("Skel"); ob = bpy.data.objects.new("Skel", me)
bpy.context.collection.objects.link(ob)
me.from_pydata(verts, edges, [])            # stick figure (verts in metres)
sk = ob.modifiers.new("Skin", 'SKIN'); sk.branch_smoothness = 0.7
for v, r in zip(me.skin_vertices[0].data, radii):
    v.radius = (r, r * 0.8)                  # x / y radius per vertex
me.skin_vertices[0].data[0].use_root = True
sub = ob.modifiers.new("Sub", 'SUBSURF'); sub.levels = 2
```

### 9.3 Modifier stacks (code-friendly order)

| Purpose | Stack (top -> bottom) | Key settings |
|---------|----------------------|--------------|
| Base mesh editing | Mirror -> Subdivision (viewport 1-2) | Mirror `use_clip=True`, `use_mirror_merge=True`, `merge_threshold=1e-4` |
| Retopo fitting | Mirror -> Shrinkwrap -> (Subdivision preview) | Shrinkwrap `wrap_method='PROJECT'` or `'NEAREST_SURFACEPOINT'`, `wrap_mode='ON_SURFACE'`, `offset=0.0005` |
| Garment shell | Shrinkwrap (to body, offset 3-8 mm) -> Cloth -> Solidify -> Subdivision | Solidify `thickness=0.004`, `use_even_offset=True`, `use_rim=True`, `offset=1` (outward) |
| High-poly detail | Subdivision (L3-5, applied) or Multires -> Displace (image/procedural) -> Geometry Nodes | Displace `texture_coords='UV'`, `mid_level=0.5`, `strength` in metres (0.0005-0.002) |
| Proportion edits without shape keys | Lattice / Mesh Deform / Surface Deform | Lattice 4x4x6 around the head; Surface Deform carries a garment onto a changed body |
| Hard surface (shoes, buckle) | Bevel (`limit_method='ANGLE'`, 2 segments, `harden_normals=True`) -> Weighted Normal (`keep_sharp=True`) -> Triangulate | |
| Game export | Armature (Triangulate applied before baking) | Identical triangulation for bake and engine |

Applying modifiers headless: `with bpy.context.temp_override(object=ob, active_object=ob):
bpy.ops.object.modifier_apply(modifier="Subdivision")`. Or without operators:
`me_new = bpy.data.meshes.new_from_object(ob.evaluated_get(depsgraph))`.

Multires from code: `object.multires_subdivide` works headless (VERIFIED). To put
code-made detail *into* multires levels, the API offers
`bpy.ops.object.multires_reshape(modifier="Multires")` ("copy vertex coordinates from
another object": active = multires object, selected = a mesh with the same topology as
the top level, e.g. an applied Subdivision copy we deformed with numpy). Simpler and
fully headless: skip multires and use the applied dense copy directly as the bake
source.

### 9.4 Programmatic sculpting - three routes

**Route 1 (recommended, headless): our own numpy "brushes".** A sculpt brush is just
"for vertices near a point, move them by f(distance) along a direction". We can
reproduce Draw / Inflate / Crease / Pinch / Smooth / Grab / Layer deterministically and
headless, and re-run with one changed number (ideal for our one-change-per-iteration
review).

```python
import bpy, numpy as np
from mathutils.kdtree import KDTree

def get_co(me):
    co = np.empty(len(me.vertices) * 3); me.vertices.foreach_get("co", co)
    return co.reshape(-1, 3)
def set_co(me, V):
    me.vertices.foreach_set("co", V.ravel()); me.update()
def get_normals(me):
    n = np.empty(len(me.vertices) * 3); me.vertices.foreach_get("normal", n)
    return n.reshape(-1, 3)

def falloff(d, r, kind="smooth"):
    t = np.clip(1.0 - d / r, 0.0, 1.0)
    if kind == "smooth": return t * t * (3 - 2 * t)      # like Blender's Smooth curve
    if kind == "sharp":  return t ** 3                     # crease-like
    if kind == "const":  return (t > 0).astype(float)      # plateau (smooth after)
    return t

def stroke_points(path, spacing):
    """resample a polyline every `spacing` metres"""
    P = np.asarray(path, float); out = [P[0]]
    for a, b in zip(P, P[1:]):
        n = max(1, int(np.linalg.norm(b - a) / spacing))
        out += [a + (b - a) * (k / n) for k in range(1, n + 1)]
    return np.array(out)

def brush(me, path, radius, strength, mode="draw", spacing=None, kind="smooth"):
    V = get_co(me); N = get_normals(me)
    kd = KDTree(len(V))
    for i, v in enumerate(V): kd.insert(v, i)
    kd.balance()
    acc = np.zeros_like(V); wmax = np.zeros(len(V))
    for p in stroke_points(path, spacing or radius * 0.25):
        hits = kd.find_range(p, radius)
        if not hits: continue
        idx = np.array([h[1] for h in hits]); d = np.array([h[2] for h in hits])
        w = falloff(d, radius, kind)
        wmax[idx] = np.maximum(wmax[idx], w)               # no stacking (Layer-like)
        if mode == "pinch":                                 # pull toward stroke line
            acc[idx] += (p - V[idx]) * (w * strength)[:, None]
    if mode == "draw":     V += N * (wmax * strength)[:, None]     # strength in metres
    elif mode == "crease": V -= N * (wmax * strength)[:, None]
    elif mode == "pinch":  V += acc
    set_co(me, V)
```

Smoothing (Taubin lambda/mu, no shrinkage), vectorised over edges:

```python
def smooth(me, weights, iters=5, lam=0.5, mu=-0.53):
    e = np.empty(len(me.edges) * 2, np.int64); me.edges.foreach_get("vertices", e)
    e = e.reshape(-1, 2); V = get_co(me); n = len(V)
    deg = np.bincount(e.ravel(), minlength=n).astype(float)[:, None]
    for _ in range(iters):
        for f in (lam, mu):
            acc = np.zeros_like(V)
            np.add.at(acc, e[:, 0], V[e[:, 1]]); np.add.at(acc, e[:, 1], V[e[:, 0]])
            V += f * weights[:, None] * (acc / np.maximum(deg, 1) - V)
    set_co(me, V)
```

Recipes built from these primitives:
- Upper-lid crease: crease along a path ~9 mm above the lash line, radius 2 mm,
  strength 0.6 mm, kind sharp; then pinch radius 3 mm (strength 0.05); smooth 2 iters
  with weight 0.3.
- Lip vermilion border: crease 0.3 mm along the border, draw +0.4 mm just inside it.
- Cloth fold: draw a ridge (radius 8-15 mm, +3-6 mm) along a curved path leaving a
  tension point; crease the valleys one radius to either side; pinch the ridge top;
  smooth lightly. Paths come from fold rules (armpit -> chest diagonals, zigzag in the
  inner elbow, horizontal blouse folds over the waistband) or from cloth-sim output.
- Flatten-to-plane (planes = anti-blob): fit a plane to verts in radius (mean +
  smallest PCA axis via `np.linalg.svd`), move verts toward it by w * strength.
- Grab: `V += delta * w[:, None]` with a large radius - see landmark moves (9.6).
- Masks = per-vertex weight arrays (from vertex groups or computed). Sculpt mode's own
  mask / face sets are mesh attributes: the 5.3 manual lists `sculpt_mask` (float,
  point) and `sculpt_face_set` (int, face); internally recent versions store them as
  hidden `.sculpt_mask` / `.sculpt_face_set` - print `me.attributes.keys()` on a test
  file before writing them.

Performance: numpy over 1-4 M vertices takes seconds. Building a KDTree of 2 M points
takes a few seconds: build once per pass, not per stroke.

**Route 2 (GUI session): real sculpt operators driven by code.** VERIFIED recipe:

```python
import bpy
from bpy_extras.view3d_utils import location_3d_to_region_2d
from mathutils import Euler

def run():
    win = bpy.context.window_manager.windows[0]
    area = next(a for a in win.screen.areas if a.type == 'VIEW_3D')
    region = next(r for r in area.regions if r.type == 'WINDOW')
    rv3d = area.spaces.active.region_3d
    with bpy.context.temp_override(window=win, area=area, region=region):
        bpy.ops.object.mode_set(mode='SCULPT')
        bpy.ops.brush.asset_activate(
            asset_library_type='ESSENTIALS',
            relative_asset_identifier="brushes/essentials_brushes-mesh_sculpt.blend/Brush/Clay Strips")
        br = bpy.context.tool_settings.sculpt.brush
        br.strength = 0.4                        # editable from Python (verified)
        rv3d.view_perspective = 'ORTHO'          # aim the view at the target surface
        rv3d.view_rotation = Euler((1.5708, 0, 0)).to_quaternion()     # front view
        rv3d.view_location = (0, 0, 1.6); rv3d.view_distance = 0.6
        bpy.context.view_layer.update()
        stroke = []
        for i, p in enumerate(world_points):     # points ON the surface, in order
            m = location_3d_to_region_2d(region, rv3d, p)    # must land on the mesh
            stroke.append({"name": "", "location": p, "mouse": m, "mouse_event": m,
                           "pressure": 1.0, "size": 40,     # brush size in pixels
                           "time": i * 0.01, "is_start": i == 0,
                           "x_tilt": 0.0, "y_tilt": 0.0})
        bpy.ops.sculpt.brush_stroke(stroke=stroke, mode='NORMAL')   # or 'INVERT'
        bpy.ops.sculpt.mesh_filter(type='SURFACE_SMOOTH', strength=0.5, iteration_count=2)
        bpy.ops.object.mode_set(mode='OBJECT')
    bpy.ops.wm.save_as_mainfile(filepath=OUT_PATH)   # new numbered version
    bpy.ops.wm.quit_blender()
bpy.app.timers.register(run, first_interval=2.0)
```

Run it as `blender.exe --factory-startup in.blend -P script.py` (no `-b`; a window opens
for a few seconds), or send the body of `run()` through the Blender MCP
`execute_blender_code` tool to a live Blender. Key facts:
- `OperatorStrokeElement` fields in 5.3: `is_start, location, mouse, mouse_event,
  pressure, size, time, x_tilt, y_tilt` (plus `name`).
- `Brush.size` is "diameter of the brush in pixels" in 5.3, so the world size depends on
  zoom. To work in world units: `br.use_locked_size = 'SCENE'` and
  `br.unprojected_size = 0.02` (diameter in metres) - both exist in the 5.3 API (also on
  `tool_settings.sculpt.unified_paint_settings` when unified size is on).
- Symmetry: `ob.data.use_mirror_x = True` (mesh symmetry used by sculpt mode).
- Masks via operators: `bpy.ops.paint.mask_flood_fill(mode='VALUE', value=0.0)`,
  `sculpt.mask_filter(filter_type='GROW'|'SHRINK'|'SMOOTH'|'SHARPEN'|...)`,
  `sculpt.mask_from_cavity`, `sculpt.mask_from_boundary`, `sculpt.mask_by_color`.
  `sculpt.expand` is modal - prefer writing mask weights directly.
- Own brushes: `nb = bpy.data.brushes.new("Fold", mode='SCULPT')`; set
  `nb.sculpt_brush_type` (5.3 enum: DRAW, DRAW_SHARP, CLAY, CLAY_STRIPS, CLAY_THUMB,
  LAYER, INFLATE, BLOB, CREASE, SMOOTH, PLANE, MULTIPLANE_SCRAPE, PINCH, GRAB,
  ELASTIC_DEFORM, SNAKE_HOOK, THUMB, POSE, NUDGE, ROTATE, TOPOLOGY, BOUNDARY,
  SCENE_PROJECT, CLOTH, SIMPLIFY, MASK, DRAW_FACE_SETS, DISPLACEMENT_ERASER,
  DISPLACEMENT_SMEAR, PAINT, SMEAR, BLUR); `nb.asset_mark()`; then
  `bpy.ops.brush.asset_activate(asset_library_type='LOCAL', relative_asset_identifier="Brush/Fold")`
  (VERIFIED). Texture alphas: `nb.texture = bpy.data.textures.new("Pores", 'IMAGE')`,
  `nb.texture_slot.map_mode = 'AREA_PLANE'`.
- `sculpt.mesh_filter` **crashes Blender 5.3.1 when run with -b** (no undo stack) - only
  use it in GUI sessions.

**Route 3: simulation.** Folds from the Cloth modifier (9.5). The sculpt-mode
**Cloth Filter cannot be called non-interactively** (modal; verified) - use the Cloth
modifier with pin groups instead.

### 9.5 Cloth simulation from code (headless)

```python
import bpy
scn = bpy.context.scene
body = bpy.data.objects["BodyProxy"]; g = bpy.data.objects["SweaterPanels"]
body.modifiers.new("Collision", 'COLLISION')
body.collision.thickness_outer = 0.003; body.collision.cloth_friction = 8

cl = g.modifiers.new("Cloth", 'CLOTH'); s = cl.settings
s.quality = 10; s.mass = 0.3
s.tension_stiffness = 8; s.compression_stiffness = 8; s.shear_stiffness = 6
s.bending_stiffness = 1.0
s.tension_damping = 5; s.bending_damping = 0.5; s.air_damping = 1
s.use_sewing_springs = True; s.sewing_force_max = 10
s.vertex_group_shrink = "rib_bands"; s.shrink_min = 0.12   # tighten ribbing only
s.vertex_group_mass = "pin_collar"; s.pin_stiffness = 2      # pin group
c = cl.collision_settings
c.distance_min = 0.0025; c.use_self_collision = True; c.self_distance_min = 0.002
cl.point_cache.frame_start = 1; cl.point_cache.frame_end = 120

for f in range(1, 121):            # step frames in order so the cache fills
    scn.frame_set(f)
with bpy.context.temp_override(object=g, active_object=g):
    bpy.ops.object.modifier_apply(modifier="Cloth")
```
(All ClothSettings / ClothCollisionSettings / CollisionSettings names above exist in
the 5.3 API docs; run a small test first - sim apply in background is not yet verified
on this machine.)

Sewing in code: build the panels with bmesh, then add **loose edges**
(`bm.edges.new((va, vb))`) between matching boundary vertices of neighbouring panels
(front side-seam vertex k <-> back side-seam vertex k); keep the same vertex count along
both edges of each seam. Start the panels around the body (front 5 cm in front of the
chest, back 5 cm behind), let the sewing springs pull them closed over 20-30 frames with
gravity off, then turn gravity on (`s.effector_weights.gravity` keyed 0 -> 1 at frame 30).

Panels from 2D pattern data (our own drafted pattern, centimetres - e.g. chest half
width 27, body length 66, armhole depth 23, sleeve length 62, cuff flat width 10):
outline polygon -> `bmesh.ops.triangle_fill` or a regular grid clipped to the outline,
edge length ~1 cm.

### 9.6 Landmark-driven deformation (no shape keys needed)

**A. Local falloff move ("grab" by data).** Use geodesic distance (along the surface,
Dijkstra over edges with `scipy`-free heapq) near lips/eyelids so the upper lip doesn't
drag the lower lip; Euclidean distance is fine for big masses.

```python
def grab(me, center, delta, radius, weights=None):
    V = get_co(me)
    w = falloff(np.linalg.norm(V - np.asarray(center), axis=1), radius, "smooth")
    if weights is not None: w *= weights          # mask / vertex-group weights
    V += w[:, None] * np.asarray(delta); set_co(me, V)
```

**B. Global RBF warp (fit the whole head to landmarks).** 30-80 landmarks (pupils, eye
corners, nose tip, alae, mouth corners, lip centres, chin, jaw angles, ear top/bottom/
tragus, brow peaks, hairline, cheekbone peaks, back of skull, neck). Source = landmark
positions on our cage, target = positions measured from reference (9.8). A radial-basis
warp with an affine term (biharmonic kernel phi(r) = r in 3D) moves every vertex
smoothly so the landmarks land exactly on target.

```python
def rbf_warp(me, src, dst, reg=1e-5, chunk=200000):
    P = np.asarray(src, float); Q = np.asarray(dst, float); n = len(P)
    K = np.linalg.norm(P[:, None] - P[None], axis=2)            # phi(r) = r
    A = np.ones((n, 4)); A[:, 1:] = P
    M = np.zeros((n + 4, n + 4)); M[:n, :n] = K + reg * np.eye(n)
    M[:n, n:] = A; M[n:, :n] = A.T
    rhs = np.zeros((n + 4, 3)); rhs[:n] = Q - P
    W = np.linalg.solve(M, rhs)
    V = get_co(me)
    for s in range(0, len(V), chunk):
        Vs = V[s:s + chunk]
        Ks = np.linalg.norm(Vs[:, None] - P[None], axis=2)
        As = np.ones((len(Vs), 4)); As[:, 1:] = Vs
        V[s:s + chunk] = Vs + Ks @ W[:n] + As @ W[n:]
    set_co(me, V)
```

Apply the same warp (same W) to eyeballs, teeth and the hair helmet so everything moves
together. For garments after a body change: Surface Deform (bind to old body, then
update the body) or the same RBF.

**C. Lattice for proportion tweaks:** `lat = bpy.data.lattices.new("L")`,
`lat.points_u, lat.points_v, lat.points_w = 4, 4, 6`, object around the head,
`ob.modifiers.new("Lat", 'LATTICE').object = lat_ob`, edit `lat.points[i].co_deform`.
Perfect for "jaw 4 % wider", "skull 2 % longer".

**D. Shrinkwrap projection** to snap retopo onto the sculpt (`ON_SURFACE`, offset
0.5 mm), then 2-3 rounds of "smooth then re-shrinkwrap" (relax on surface).

### 9.7 Detail without a brush: displacement, procedural textures, geometry nodes

1. **Displacement on a dense copy**: Subdivision L4-5 applied -> Displace modifier with
   an image texture (`tex = bpy.data.textures.new("Knit", type='IMAGE'); tex.image = img`),
   `texture_coords='UV'`, strength ~0.0008 m for knit, ~0.00008 m for pores.
2. **Geometry Nodes**: Set Position with Offset = Normal x (Noise / Voronoi / sampled
   image) x mask attribute. Build in code (4.0+ interface API):
   `ng = bpy.data.node_groups.new("Detail", 'GeometryNodeTree')`;
   `ng.interface.new_socket("Geometry", in_out='INPUT', socket_type='NodeSocketGeometry')`
   (and an OUTPUT); nodes `GeometryNodeSetPosition`, `GeometryNodeInputNormal`,
   `ShaderNodeTexVoronoi`, `ShaderNodeVectorMath` (operation 'SCALE'); link with
   `ng.links.new(...)`; `ob.modifiers.new("GN", 'NODES').node_group = ng`.
3. **Texture-space detail (best for games)**: generate height maps with numpy, convert
   to tangent normals, blend onto the baked normal in the shader (detail normal,
   Reoriented Normal Mapping or UDN blend). Example - knit stockinette tile:

```python
import numpy as np, bpy
def knit_height(res=512, cols=8, rows=8, seed=1):
    y, x = np.mgrid[0:res, 0:res] / res
    u = (x * cols) % 1.0; v = (y * rows) % 1.0
    h = np.zeros((res, res))
    for side in (-1, 1):                         # two leaning lobes = one V stitch
        cx = 0.5 + side * 0.22; ang = side * np.radians(28)
        du, dv = u - cx, v - 0.5
        ru = du * np.cos(ang) - dv * np.sin(ang); rv = du * np.sin(ang) + dv * np.cos(ang)
        h = np.maximum(h, np.exp(-(ru / 0.16) ** 2 - (rv / 0.42) ** 2))
    h += 0.04 * np.random.default_rng(seed).standard_normal(h.shape)   # fibre noise
    return np.clip(h, 0, 1)

def height_to_normal(h, strength=6.0, directx=False):
    gx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * 0.5     # wraps -> tileable
    gy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * 0.5
    n = np.dstack([-gx * strength, -gy * strength, np.ones_like(h)])
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    if directx: n[..., 1] *= -1
    return n * 0.5 + 0.5          # check G orientation once against a known bump

def save_rgb(name, rgb, path):
    hgt, wid = rgb.shape[:2]
    img = bpy.data.images.new(name, wid, hgt, alpha=True)
    rgba = np.dstack([rgb, np.ones((hgt, wid))]).astype(np.float32)
    img.pixels.foreach_set(rgba[::-1].ravel())    # Blender rows start at the bottom
    img.filepath_raw = path; img.file_format = 'PNG'; img.save()
```
   Ribbing tile: `h = 0.5 + 0.5 * cos(2 * pi * u * cols)` across the band plus small
   stitch bumps. Pores: jittered-grid cell distance (nearest of 9 neighbour points) with
   numpy, inverted and sharpened; 3 sizes blended by zone masks.
4. **Chain tattoo**: unwrap each wrist band as a straight UV strip (U around the wrist,
   V along the arm) and draw links as signed-distance shapes: link k centred at
   u = k/N; even links seen flat (elliptical ring, semi-axes 5 x 3 mm, line 0.8 mm), odd
   links edge-on (capsule 6 x 1 mm) - the classic chain alternation. Blue-black ink at
   70-85 % opacity, 0.3 mm blur, slight bleed noise, *multiplied* into the skin albedo
   so skin variation shows through; not glossy. Our own design, not traced.

### 9.8 Reference images and camera matching

- **Orthographic reference planes** (our own front/side drawings or measured sheets):
  `e = bpy.data.objects.new("RefFront", None); e.empty_display_type = 'IMAGE';
  e.data = bpy.data.images.load(path); e.empty_display_size = 1.78` (image height in m),
  rotate 90 deg on X, place behind the model, `e.empty_image_depth = 'BACK'`,
  `e.use_empty_image_alpha = True` + `e.color[3] = 0.5`.
- **Photo reference with perspective** (only our own photos of a consenting
  volunteer): camera `sensor_width = 36`, focal length = 35 mm-equivalent from EXIF
  (85-135 mm best for faces), measured distance; background image on the camera
  (`cam.data.show_background_images = True; bg = cam.data.background_images.new();
  bg.image = img`). Solve the camera pose from 6+ 2D-3D landmark pairs with a DLT/PnP
  in numpy (or OpenCV `solvePnP`, Apache 2.0, outside Blender). Then project our cage's
  landmarks to 2D, compare to the photo points and RBF-warp until the error is < 1-2 px.
- **Automatic landmarks**: MediaPipe Face Landmarker (Apache 2.0; already used in the
  twitch project) gives 478 face points per photo - a frontal plus a profile photo
  becomes 3D targets for the RBF warp.
- **Comparison renders from code**: same camera, Workbench with cavity
  (`scene.display.shading.show_cavity = True`, matcap) for form; EEVEE/Cycles with a
  3-point rig for materials; save side by side with the reference.

### 9.9 Retopo, UV, bake, export from code

- Retopo: cage + RBF + shrinkwrap (9.6). Validate with bmesh: non-manifold edges
  (`not e.is_manifold`), triangle count, poles (`len(v.link_edges) != 4` on interior
  verts) printed with positions - none at mouth/eye corners.
- UV: seams from the cage data (`edge.use_seam = True`), `bpy.ops.uv.unwrap(method='CONFORMAL'
  or 'ANGLE_BASED', margin=0.003)`, `bpy.ops.uv.pack_islands(margin=0.004)`. Texel
  density check: per island (UV area / 3D area) within +-10 % (face may be 1.5x).
  Maps: head+neck 2048; body+clothes 2048; first-person hands their own 1024-2048;
  hair atlas 2048; eyes 512.
- Bake (Cycles, works headless):

```python
scn.render.engine = 'CYCLES'; scn.cycles.samples = 4
# low poly active + selected, high poly selected; the low poly's material has an Image
# Texture node (Non-Color image) set as the ACTIVE node: nt.nodes.active = img_node
bpy.ops.object.bake(type='NORMAL', use_selected_to_active=True,
                    cage_extrusion=0.004, max_ray_distance=0.012,
                    margin=16, margin_type='EXTEND', normal_space='TANGENT',
                    normal_r='POS_X', normal_g='POS_Y', normal_b='POS_Z')
```
  - Our D3D11 renderer: choose the convention once. Blender bakes **OpenGL (Y+)**;
    DirectX-style is Y- -> bake with `normal_g='NEG_Y'` *or* flip G in the shader.
    Engine tangents must be **MikkTSpace** on the *same triangulation* (triangulate the
    low poly before baking and export exactly that mesh).
  - Also bake AO (`type='AO'`), curvature/cavity masks (pointiness or GN curvature
    stored as colour, baked via `EMIT`), and material ID (`DIFFUSE`,
    `pass_filter={'COLOR'}`).
  - `cage_extrusion` 2-6 mm for a head, 5-10 mm for loose clothes. Waviness -> more
    low-poly loops on curved forms; holes/misses -> raise extrusion/ray distance.
    Hard edges (split normals) **only on UV seams**.
- Export: glTF (`bpy.ops.export_scene.gltf`) or FBX, transforms applied, deform bones
  only.

### 9.10 The script-driven workflow per character

1. `ref.py`: reference planes, landmark targets (JSON, metres).
2. `base.py`: body from loft data + head cage; RBF fit; save `char_v001.blend` (always a
   new numbered version).
3. `primary.py`: numpy grab / flatten / inflate passes on a 5 mm voxel copy; comparison
   render; iterate numbers until silhouette and landmarks match.
4. `secondary.py`: dense copy (L3); numpy brushes along authored paths (lids, lips,
   nasolabial, ears, tendons, folds) + cloth sim for garments.
5. `tertiary.py`: L5 + displacement from generated tiles - or texture-space only.
6. `retopo.py`: shrinkwrap cage/garment game meshes; validate counts and poles.
7. `uv_bake.py`: seams, unwrap, pack, bake normal/AO/curvature/ID.
8. `texture.py`: procedural albedo/roughness from masks (skin zones, wool variation,
   dirt in AO, tattoo decal).
9. `rig.py` + `export.py`.
10. Review renders under 3 lights + in-engine. Change ONE thing per iteration and
    compare with the previous render.

---

## 10. Quality checklists and top amateur mistakes

### 10.1 Per-stage checklist

**Reference**
- [ ] Front/side/3-4 views of face type, sweater, trousers, shoes, haircut of the late
      1950s-1960 (period catalogues and photos).
- [ ] Height, head size and key measurements written down as numbers.
- [ ] Material swatches (wool, leather, skin tone).

**Blockout / primary**
- [ ] 7.5 heads; landmarks within 1 cm of the table in 2.1.
- [ ] Silhouette reads in solid black from front/side/back/3-4.
- [ ] Pelvis tilt, rib cage, shoulder slope, neck forward 15-20 deg.
- [ ] Skull wider at the back (top view), jaw angle, cheekbone mass.

**Secondary**
- [ ] Eyelids thick and wrapping the eyeball; caruncle; lid crease.
- [ ] Lips wrap the teeth barrel; recessed corners; philtrum.
- [ ] Ears right size/place/angle, not flat.
- [ ] Folds start at tension points, grouped, with quiet areas between.
- [ ] Asymmetry pass after the mirror is applied.

**Tertiary**
- [ ] Pore size varies by zone; none on the lip red; subtle on a young man.
- [ ] Knit scale ~5 stitches/cm, oriented along the garment panels.
- [ ] Seams/stitching where real garments have them.

**Retopo**
- [ ] Concentric eye/mouth loops, nasolabial loop, jaw loop.
- [ ] 3 loops at elbows/knees/knuckles; shoulder and armpit loops.
- [ ] Tri budget met (3.3); no hidden body under clothes.
- [ ] No n-gons, no non-manifold; poles in safe places.

**UV / bake**
- [ ] Consistent texel density; seams hidden (behind ears, under arms, inner legs).
- [ ] No waviness, ray misses or projection skew.
- [ ] Normal convention matches the renderer; triangulation identical to export.

**Texture**
- [ ] Skin zones (red nose/ears/cheeks/knuckles, yellow bony areas, blue-ish jaw);
      no lighting in albedo except soft AO.
- [ ] Roughness variation (oily T-zone; wool 0.8-0.95; leather 0.4-0.6 with polished
      toes; pomade hair shiny).
- [ ] Logical wear (cuffs, elbows, knees, shoe toes).

**Rig / export**
- [ ] Test poses: arms up, arms forward (first person!), crouch, fist, head turns.
- [ ] No candy-wrapper wrists, collapsing elbows, pinched shoulders.
- [ ] LODs switch without silhouette popping.

### 10.2 Top amateur mistakes -> fixes

1. **Detail before form** -> lock primary forms at low resolution; check silhouette first.
2. **Blobby, balloon forms** -> add planes (Scrape/Flatten, or the numpy
   flatten-to-plane): forehead front plane, cheek planes, jaw side plane. Real forms are
   planes joined by curves.
3. **Lips and eyes stuck on a flat face** -> build teeth barrel and eyeballs first; wrap
   lips and lids over them.
4. **Eyes too big/far apart, ears too low** -> measure with the 5-eye-width rule.
5. **Perfect symmetry** -> 1-3 % asymmetry at the end.
6. **Wrinkles everywhere / uniform cloth noise** -> few big logical folds, quiet areas,
   gravity + tension logic.
7. **Paper-thin garments** -> Solidify with rim; thicker ribbed bands; turned hems.
8. **Plastic helmet hair** -> helmet + layered cards + hairline cards + anisotropic
   highlight + darker roots.
9. **Radial/spiral face topology, poles at mouth corners** -> fixed concentric cage.
10. **Uniform density** -> tris on silhouette and joints; save on back and cranium.
11. **Normal map asked to do the silhouette** -> silhouette is geometry (ears, nose,
    fingers, collar, shoe toe).
12. **Wrong normal green channel / tangent mismatch** -> seams and inverted light;
    match convention + MikkTSpace.
13. **Flat albedo** -> colour zones, micro-variation, AO in crevices only.
14. **Reviewed in one light only** -> fixed review rig + in-game scene.
15. **No real-world scale** -> metres everywhere (stitch, button, shoe size).
16. **Many changes per iteration** -> one change, compare renders.

### 10.3 What makes it look professional (short list)

1. Measured proportions and strong primary forms.
2. Planes and hard/soft contrast: crisp where anatomy/fabric is crisp, soft elsewhere.
3. Layered eyes (sclera, sunken iris, cornea, tearline, occlusion shell) and thick lids.
4. Believable clothes: real pattern construction, thickness, ribbing, few logical folds,
   tiling material detail at real-world scale.
5. Layered hair cards with a good atlas and anisotropic shading.
6. Texture variation (skin zones, wool fibres, wear, roughness).
7. Clean deforming topology and an artefact-free bake.
8. Asymmetry and imperfection at the end.

---

## 11. Sources

Educators / courses
- Grant Abbitt (Gabbitt Media): https://gabbitt.co.uk ; Blender Character Creator
  (modelling, sculpting, retopology, texturing, rigging): https://gamedev.tv/courses/blender4-character-creator ;
  GameDev.tv author page (sculpting brushes, low-poly, anime courses): https://gamedev.tv/courses/author/554666 ;
  free head-proportions series: https://classcentral.com/course/youtube-head-proportions-4-sculpting-detailed-follow-along-tutorial-154329 ;
  stylized face: https://classcentral.com/classroom/youtube-sculpting-a-stylized-face-detailed-beginners-tutorial-blender-3-154332
- Yansculpts: https://yansculpts.gumroad.com/l/mastersculptingheads ;
  https://blendermarket.com/products/master-sculpting-heads-3d-blender-course ;
  https://www.blendernation.com/2017/05/04/yans-daily-tips-124-sculpting-head-advanced-blender-tutorial/
- Danny Mac 3D: https://80.lv/articles/check-out-this-course-learn-how-to-sculpt-a-stylized-head-in-blender ;
  https://www.blendernation.com/author/danny-mac/
- FlippedNormals: https://flippednormals.com/product/head-anatomy-and-sculpting-exercises-tutorial-24067 ;
  https://flippednormals.com/product/real-time-game-ready-hair-creation-629 ;
  https://flippednormals.com/product/creating-hair-for-games-in-blender-13829
- CG Cookie: https://cgcookie.com/courses/modeling-realistic-characters-with-blender ;
  https://cgcookie.com/lessons/intro-to-sculpting-the-human-head ;
  https://cgcookie.com/courses/creating-hair-cards-for-realtime-characters
- Blender Studio: https://studio.blender.org/training/stylized-character-workflow/ ;
  https://studio.blender.org/training/low-poly-character-creation/59776aa58119172af7d13685
- Blender Guru (Andrew Price): general Blender modelling/rendering fundamentals on
  YouTube; not used for specific character numbers here.

Blender development / manual
- Brush assets (4.3): https://code.blender.org/2024/07/brush-assets-is-out/ ;
  https://developer.blender.org/docs/features/asset_system/brush_assets/ ;
  https://projects.blender.org/blender/blender-assets/pulls/11 ;
  https://docs.blender.org/manual/en/latest/sculpt_paint/brush/brush_management.html
- Sculpt release notes: 2.83 https://wiki.blender.org/release_notes/2.83/sculpt/ ;
  2.91 (cloth collisions, Pablo Dobarro) https://developer.blender.org/docs/release_notes/2.91/sculpt/ ;
  https://code.blender.org/?p=4620 ; 4.4 https://developer.blender.org/docs/release_notes/4.4/sculpt/ ;
  5.0 https://developer.blender.org/docs/release_notes/5.0/sculpt/ ;
  5.2 https://developer.blender.org/docs/release_notes/5.2/sculpt/ ;
  5.3 https://developer.blender.org/docs/release_notes/5.3/sculpt/
- Cloth filter / cloth sculpting: https://docs.blender.org/manual/en/latest/sculpt_paint/sculpting/tools/cloth_filter.html ;
  https://docs.blender.org/manual/en/latest/sculpt_paint/sculpting/introduction/cloth_sculpting.html
- Cloth physics: https://docs.blender.org/manual/en/latest/physics/cloth/index.html
- Modifiers: https://docs.blender.org/manual/en/latest/modeling/modifiers/index.html
- Python API: https://docs.blender.org/api/current/ and the local 5.3 RST copy in
  `D:\chrome downloads\twitch project\tools\blender_mcp\mcp\blmcp\data\api\`
  (`bpy.ops.sculpt.rst`, `bpy.ops.brush.rst`, `bpy.types.Brush.rst`,
  `bpy.types.OperatorStrokeElement.rst`, `bpy.types.ClothSettings.rst`, `bmesh.ops.rst`,
  `bpy_types_enum_items/brush_sculpt_brush_type_items.rst`)

Topology / game art
- Polycount head topology: https://polycount.com/discussion/91387/head-topology ;
  wiki: http://wiki.polycount.com/wiki/FaceTopology
- Weighted normals / mid-poly: https://polycount.com/discussion/238054/weighted-normals-mid-poly-workflow-clarification
- Instant Meshes (BSD): https://github.com/wjakob/instant-meshes
- 80.lv breakdowns: https://80.lv/articles/game-character-production-from-a-2d-concept ;
  https://80.lv/articles/the-punisher-clothes-production-retopology-texturing ;
  https://80.lv/articles/how-to-create-wwii-inspired-trousers-with-marvelous-designer-zbrush ;
  https://80.lv/articles/designing-clothes-for-a-3d-character-in-marvelous-designer/ ;
  https://80.lv/articles/making-a-dress-and-a-leather-jacket-in-marvelous-designer/ ;
  https://80.lv/articles/character-art-modeling-fabrics-creation-and-production-tips
- Hair cards: https://80.lv/articles/tutorial-create-game-ready-hair-with-hair-cards-in-blender ;
  https://80.lv/articles/free-hair-cards-from-curves-setup-for-blender (Daniel Bystedt GN setup)

Not found / still to verify
- Josh Gambrell: no source by him surfaced in our searches; the hard-surface advice in
  5.5 is general bevel + weighted-normal practice (Polycount). Check his YouTube channel
  before quoting him.
- The Polycount wiki FaceTopology page could not be retrieved; forum threads were used.
- Body proportions, hand ratios and eye sizes are standard anatomy/art-canon figures
  written from general knowledge - check them against our own measured reference.
- Jack's exact 2007 outfit details: confirm from your own screenshots; we match only
  the description (dark knit sweater, trousers, shoes, short dark hair, chain wrist
  tattoos) with original designs.
- Not yet run on this machine: cloth-modifier apply in background, multires_reshape,
  the bake snippet. Run a small test before relying on them.
