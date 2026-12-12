# 03 - UVs, Baking, Texturing and Shading Handbook

For: the team building Jack (BioShock, 2007) and other human characters in Blender 5.3, driven by
Python scripts (background mode `D:\Steam\steamapps\common\Blender\blender.exe -b --python ...`) and
the Blender MCP connection. The character is drawn in-game by **our own D3D11 renderer and our own
HLSL**. Everything here is written so it can be done from code.

Written 2026-12-12. API names in section 9 were checked against the Blender 5.3 Python API reference
bundled with the Blender MCP server (`tools/blender_mcp/mcp/blmcp/data/api/*.rst`) **and** by running
probe scripts in Blender 5.3.1 in background mode (bake, socket names, 16-bit PNG save all tested).

How to read this: sections 1-2 are the technical base (UVs, baking). Sections 3-5 are the "what
should it look like" material knowledge (skin, cloth, hair, eyes, teeth). Section 6 is the art
direction (BioShock painterly realism). Sections 7-8 are the engine side (HLSL, formats, memory).
Section 9 is the code cookbook. Section 10 is the checklist to run before anything is called done.

Rules that apply everywhere:

- **Original work only.** We build every texture ourselves from procedural code, our own sculpts and
  our own painting. CC0 sources (Poly Haven https://polyhaven.com/license, ambientCG
  https://docs.ambientcg.com/license/) are allowed as raw material, and each one used must be listed
  with its URL and licence in `docs/licenses.md`. No purchased packs, no scans of unclear licence, and
  nothing extracted from the game. Game screenshots are used as *reference* only (looking, comparing
  values), never traced or sampled into our textures.
- **Units:** Blender scene in metres, 1 unit = 1 m. A real-scale human (Jack ~1.78 m).
- **Colour:** all lighting maths is linear. Colour textures are stored sRGB-encoded; data textures
  (normal, roughness, AO, masks) are linear ("Non-Color" in Blender).

---------------------------------------------------------------------------------------------------

## 0. The mental model: what a "texture set" is

A modern game character material is a small stack of images that each answer one physical question
per texel (texture pixel):

| Map | Question it answers | Storage |
|---|---|---|
| Base colour (albedo) | What colour is the surface **with all lighting removed**? | sRGB |
| Normal | Which way does the surface face at a finer scale than the mesh? | linear, 2 channels |
| Roughness | How blurry are reflections? (0 = mirror, 1 = chalk) | linear |
| Metallic | Is this bare metal? (characters: almost always 0; buttons/buckles 1) | linear |
| Ambient occlusion (AO) | How much of the sky/ambient light can reach this point? | linear |
| Cavity / specular occlusion | Tiny crevices that should also lose reflections | linear |
| Thickness / translucency | How thin is the skin here (ears, nostrils) so light shines through? | linear |
| Masks (wear, dirt, wet, ID) | Where do material variants apply (for the shader or for authoring)? | linear |

Two kinds of texture exist and must never be confused:

1. **Authoring maps** - helpers we bake only to *make* the final textures: curvature, cavity,
   world-position, world-normal, height gradient, thickness, material ID. They drive procedural masks.
2. **Shipping maps** - what the D3D11 shader samples at runtime: base colour, normal, a packed
   "mask" texture (AO/roughness/cavity/translucency), plus a few small tiling detail maps.

The single most important idea of the whole handbook: **"CG basic" look = uniform values.** Real
surfaces vary in colour, roughness and micro-normal at every scale (centimetres, millimetres,
sub-millimetre), and the variation follows *logic* (anatomy, wear, gravity, contact). Almost every
technique below is a way to introduce logical variation from code.

Good primers for the theory, read once each:
- Marmoset, "Basic Theory of Physically-Based Rendering": https://marmoset.co/posts/basic-theory-of-physically-based-rendering/
- Marmoset, "PBR Texture Conversion": https://marmoset.co/posts/pbr-texture-conversion/
- Adobe Substance, "The PBR Guide" (part 1 and 2): https://www.adobe.com/learn/substance-3d-designer/web/the-pbr-guide-part-1
- Polycount wiki, Normal map: http://wiki.polycount.com/wiki/Normal_map
- LearnOpenGL PBR theory: https://learnopengl.com/PBR/Theory
- Google Filament documentation (the best single reference for real-time BRDF maths): https://google.github.io/filament/Filament.html

---------------------------------------------------------------------------------------------------

## 1. UV unwrapping for characters

### 1.1 What UVs must achieve

A UV map flattens the 3D surface onto the 0-1 square. A good character UV layout has:

1. **Low distortion** - a circle painted in UV space stays (nearly) a circle on the mesh. Target:
   stretch under ~5 % on the face and hands, under ~10 % elsewhere. Check in the UV editor overlay
   "Display Stretch" (Area mode and Angle mode).
2. **Hidden seams** - every UV seam is a potential visible line (colour, normal or mip bleed).
   Put them where the eye does not look or where real-world seams already exist.
3. **Consistent texel density** - roughly the same number of pixels per centimetre everywhere of
   the same importance, so detail does not jump in sharpness between parts.
4. **Good packing** - 70-80 % of the square covered, islands straight, enough padding.
5. **Straight islands for patterned materials** - knit ribs, twill, stitches and chain-link tattoos
   are generated along U/V directions, so those islands must be aligned with the garment's grain.

References: Polycount "Texture Coordinates" http://wiki.polycount.com/wiki/Texture_Coordinates ,
Polycount "Texel density" http://wiki.polycount.com/wiki/Texel_density , Blender manual "UV
Unwrapping" https://docs.blender.org/manual/en/latest/modeling/meshes/uv/unwrapping/index.html ,
Grant Abbitt's UV unwrapping videos (YouTube channel "Grant Abbitt (Gabbitt)") for the click-level
workflow that we reproduce in code.

### 1.2 Seam placement, part by part (human male, Jack)

General rules (in priority order):

1. **Every hard edge (split normal) must also be a UV seam.** Otherwise the baked normal map has to
   fight the shading break and you get a visible line (Polycount Normal map page, "Smoothing groups
   & UV seams"). For organic characters we use *one smooth group* (all edges smooth) and therefore
   this rarely applies, except for hard-surface items like a belt buckle.
2. Put seams **where real seams are** on clothing (side seams, inseams, shoulder seams, collar join).
   The eye accepts a texture discontinuity where it expects a stitch line.
3. Put seams **in occluded or rarely seen places**: under the arm, inside the legs, behind the ears,
   under the chin, on the back of the head under hair, under the collar, under the shoe sole edge.
4. **Seams cut across low-detail areas, not across features.** Never cut through the lips, eyelids,
   nose tip, or the front of the face.
5. **Follow edge loops**, so the seam is straight in UV space (cleaner packing, less staircase bleed).
6. Fewer, larger islands are better for painting and blurring; more, smaller islands are better for
   low distortion. Character standard: one island per natural "shell" below.

**Head (most important island in the whole character):**
- One main seam runs from the crown down the back of the head along the midline to the nape,
  then around the neck at the collar line (hidden by the sweater collar). Hair cards cover it.
- Ears: either part of the head island (seam runs behind the ear, around the ear root at the back)
  or a separate island each (cleaner, the ear has deep folds that distort). Separate is recommended;
  the seam goes along the back of the ear root where the ear meets the skull, which is in shadow.
- Inner mouth (gums, mouth bag), inner eye socket rims (if modelled), nostril interiors: separate
  small islands, scaled down (rarely seen) - 25-50 % of face density.
- Eyelid lash line and tear-duct area must stay **inside** the face island (no seams), because they
  carry colour gradients that seams would break.
- The face itself is unwrapped "flat": front of face roughly facing the UV plane, the cut at the back
  lets the sides of the head fan outward like a mask. This is the classic "face mask" unwrap.

**Hands:**
- Seam along the outer edge of the hand (from wrist, along the little-finger side), then along the
  side of each finger between palm and back, so you get a "glove" with a back half and a palm half
  joined at the thumb side, or two islands (back, palm). Back of hand is seen more - give it the
  cleaner, larger area.
- Wrist seam: put it **under the cuff line** of the sweater, but note Jack's chain tattoo is on the
  wrists. The tattoo band must not cross a seam if at all possible: place the wrist cut further up
  the forearm (hidden under the sleeve), so the visible wrist band lies inside one island. The inner
  side of the forearm needs its own seam to unroll the cylinder - put it on the inside of the forearm
  toward the body (least seen), and make the tattoo's link pattern tile seamlessly around that seam
  (see 3.8).
- Fingernails: part of the finger island (they need the colour gradient to the skin).

**Sweater (dark knit crew neck):**
- Front and back torso panels separated by side seams running from armpit to hem (where real
  sweaters have them).
- Sleeves: one island each, cut along the underside (the inseam of the sleeve, armpit to cuff).
  Unroll so the **sleeve's length runs along V** (vertical in UV) - the knit columns (wales) run
  along the sleeve.
- Collar/neck rib, cuffs and waist rib: **separate, straightened rectangles** (use "Follow Active
  Quads" on a quad strip), ribs running along V. Rib knit is the most pattern-sensitive area.
- Armhole seam where sleeve meets body, along the real set-in sleeve seam.

**Trousers:** inseam (crotch to hem on the inside of each leg) and optionally the outer side seam;
waistband as straightened strip; pockets/flaps as separate islands; belt loops share a small island.
Leg length runs along V so the twill diagonal goes the right way.

**Shoes:** sole (flat bottom, rarely seen, 30-50 % density), upper cut at the back heel seam and
along the welt where the upper meets the sole; tongue and laces separate.

**Eyes, teeth, hair:** separate texture set or a reserved corner (see 1.6).

### 1.3 Texel density targets

Texel density (TD) = pixels per metre (px/m), or per cm. Compute it as

    TD = sqrt(UV_area_fraction / surface_area_m2) * texture_size_px

where `UV_area_fraction` is the area that the islands cover in the 0-1 square (0-1), and
`surface_area_m2` is the real 3D area of those faces.

Worked budget for Jack (assuming a 2048 head+hands set and a 2048 body/clothing set, 75 % packing):

| Part | Approx. area | Texture share | Result |
|---|---|---|---|
| Head + neck (rule of nines: ~9 % of 1.9 m^2 body) | ~0.17 m^2 | 0.75 x 0.70 of the 2048 head set (rest is hands) | ~37 px/cm |
| Face front only (if scaled 1.5x vs the back of the head) | | | ~50 px/cm |
| Both hands (~5 % of body) | ~0.09 m^2 | 0.75 x 0.30 of the head set | ~32 px/cm |
| Clothes (sweater + trousers + shoes) | ~1.6 m^2 | 0.75 of the 2048 body set | ~14 px/cm |

Typical industry figures for comparison (Polycount discussions and studio guides): third-person
current-gen hero characters aim at roughly 10-20 px/cm for the body and 2-4x that for the face;
first-person weapons and hands 20-40 px/cm. Jack is seen by other players in third person at
2-15 m, so 14 px/cm on clothes is plenty; the face gets the most.

Rules:
- **Uniform first, then deliberately bias.** Run "Average Islands Scale" (equalises density), then
  scale the face island up 1.3-1.6x, the back of the head (under hair) down 0.7x, soles/inner mouth
  down 0.3-0.5x.
- **Tiling detail maps need consistent density** across islands of the same material, otherwise the
  knit stitches are bigger on one sleeve than on the other. Keep cloth islands at exactly the same
  scale (no per-island bias on clothing).
- Record the final TD per part in the asset's README so other heads/characters match.

A density checker in bpy/bmesh is in 9.3.

### 1.4 Island packing, padding and orientation

- **Padding (gap between islands):** must survive mipmapping. Each mip level halves the pixel gap.
  Rule of thumb: 8 px at 1024, 16 px at 2048, 32 px at 4096 between islands, and the bake "margin"
  (dilation) filling those gaps with the edge colour (Blender bake `margin=16`, `margin_type='EXTEND'`).
- In Blender's `pack_islands`, `margin_method='FRACTION'` makes `margin` an exact fraction of UV
  space: `margin = 16 / 2048 = 0.0078` gives exactly 16 px at 2048.
- **Rotation:** allow 90-degree steps only for patterned clothing (`rotate_method='CARDINAL'`, or
  `rotate=False` after you align them yourself), free rotation for skin islands is fine but straight
  is still better (horizontal/vertical island edges compress better and bleed less).
- **Shape method:** `shape_method='CONCAVE'` packs tightest (slowest); `'AABB'` keeps boxes (good for
  strips like cuffs).
- **Do not waste space:** fill small gaps with small islands (inner mouth, buttons). Aim 70-80 %.
- **Keep the island bounding edges 1-2 texels away from 0/1 borders.**
- **Group islands by material.** Each D3D11 draw call uses one texture set: skin islands in the head
  set, clothing in the body set.

### 1.5 Mirroring (symmetry) - when and how

Mirroring (both halves share the same UVs) doubles texel density for free but makes the character
look symmetric, which reads as "CG". Policy:

- **Never mirror the face.** Real faces are asymmetric; the asymmetry in colour (one cheek redder,
  freckle placement, a scar) is a huge realism cue.
- **Hands: allowed to mirror** if the budget demands, because a symmetric chain tattoo is plausible.
  Better: unique hands, and use the saved space for the face.
- **Clothes: do not mirror** the sweater front (wear and dirt should differ left/right). Shoes may be
  mirrored if the scuffs come from a second, unique mask channel or a world-space dirt layer in the
  shader.
- **If you mirror:** MikkTSpace handles mirrored tangent frames via the tangent's `w` (bitangent sign),
  so the normal map works on both sides as long as our HLSL uses `B = w * cross(N, T)` (see 7.3).
- **Baking mirrored meshes:** bake on a copy of the low-poly with the mirrored half deleted (only the
  "master" half remains), then use the full mesh with overlapping UVs at runtime. This avoids rays
  from both halves fighting for the same texels. (The common "move the mirrored half's UVs by +1 U"
  trick from other bakers relies on the baker ignoring texels outside 0-1; deleting the half is the
  unambiguous method in Blender.)

### 1.6 UDIM vs single atlas (games)

- **UDIM** (several 0-1 tiles: 1001, 1002, ...) is a film/VFX workflow: many high-res tiles per asset.
  Blender supports UDIM images and packing, but games bind one texture per sampler, so UDIMs would
  need texture arrays and per-vertex tile index logic in our shader. Not worth it here.
- **Single atlas per texture set** is the game standard. Recommended sets for Jack:

| Set | Content | Shader |
|---|---|---|
| `jack_head` 2048 | face, scalp, ears, neck, hands, inner mouth | skin |
| `jack_body` 2048 | sweater, trousers, shoes, belt | cloth / leather (per-texel mask selects) |
| `jack_hair` 1024 (or 2048x1024) | hair card atlas | hair |
| `jack_eyes` 512 | iris, sclera (one eye, both eyeballs share UVs) | eye |
| `jack_teeth` 512 (or a corner of the head set) | teeth, tongue, gums | skin-lite |
| detail tiles 512 each | skin pores, knit, twill, leather grain | tiled in shader |

Separate sets per *shader* keep each HLSL path simple and let us change cloth without rebaking skin.

### 1.7 UV work from bpy - operator list (Blender 5.3, verified)

All are in `bpy.ops.uv` and need Edit Mode with faces selected (unless noted):

| Operator | Use |
|---|---|
| `bpy.ops.mesh.mark_seam(clear=False)` | mark selected edges as seams (also `bpy.ops.uv.mark_seam`) |
| `bpy.ops.uv.unwrap(method='ANGLE_BASED'\|'CONFORMAL'\|'MINIMUM_STRETCH', fill_holes, correct_aspect, margin_method, margin, iterations, use_weights, weight_group)` | the main unwrap. `ANGLE_BASED` is best for organics; `MINIMUM_STRETCH` (new in 4.x/5.x) further lowers area distortion; default is `CONFORMAL` |
| `bpy.ops.uv.follow_active_quads(mode=...)` | straighten quad strips (cuffs, collar, waistband) |
| `bpy.ops.uv.minimize_stretch(fill_holes, blend, iterations)` | relax distortion after unwrap |
| `bpy.ops.uv.average_islands_scale(scale_uv=False, shear=False)` | equalise texel density between islands |
| `bpy.ops.uv.pack_islands(udim_source, rotate, rotate_method, scale, merge_overlap, margin_method, margin, pin, pin_method, shape_method)` | packing; `rotate_method` in `ANY, CARDINAL, AXIS_ALIGNED, AXIS_ALIGNED_X, AXIS_ALIGNED_Y`; `margin_method` in `SCALED, ADD, FRACTION`; `shape_method` in `CONCAVE, CONVEX, AABB` |
| `bpy.ops.uv.seams_from_islands(mark_seams=True, mark_sharp=False)` | regenerate seams from an existing layout |
| `bpy.ops.uv.select_overlap()` | find overlapping UVs (must be none unless deliberately mirrored) |
| `bpy.ops.uv.copy_mirrored_faces()` | copy UVs from one side to the mirrored side |
| `bpy.ops.uv.smart_project(angle_limit, island_margin, area_weight, ...)` | quick auto UVs, **never for skin or patterned cloth**; fine for small props |
| `bpy.ops.uv.weld()`, `bpy.ops.uv.stitch()` | join islands |
| `bpy.ops.uv.pin(clear=False)` | pin UVs so later unwraps keep them |

Data access (no operator): `mesh.uv_layers.active.uv` (per-loop vectors, `foreach_get("vector", ...)`),
or `bm.loops.layers.uv.active` in bmesh. Seams: `mesh.edges[i].use_seam`.

Scripted seam strategy that works well for characters: **mark seams from vertex groups or edge
attributes** created during modelling (e.g. an edge attribute `seam` written by the modelling
script), so re-modelling regenerates the same seams. Never hand-pick edge indices in a script; they
change when topology changes.

---------------------------------------------------------------------------------------------------

## 2. Baking high-to-low

### 2.1 Why bake

We author detail where it is cheap to author (a dense sculpt or a procedural shader with millions of
evaluations) and transfer it to the game mesh (~10-30k triangles for Jack) as textures. Bakes either
**ship** (normal, AO) or **feed** procedural masks (curvature, cavity, thickness, position).

Reading list:
- Marmoset Toolbag baking tutorial (theory applies to any baker): https://marmoset.co/posts/toolbag-baking-tutorial/
- Polycount "Texture Baking": http://wiki.polycount.com/wiki/Texture_Baking
- Polycount "Normal map": http://wiki.polycount.com/wiki/Normal_map
- Blender manual, Cycles "Render Baking": https://docs.blender.org/manual/en/latest/render/cycles/baking.html
- MikkTSpace: http://www.mikktspace.com/
- Adobe Substance Painter baking docs (concepts: cage, skew, ray distance): https://helpx.adobe.com/substance-3d-painter/texturing/baking.html
- Substance "Skew correction": https://experienceleague.adobe.com/en/docs/substance-3d-painter/using/baking/skew-correction

### 2.2 Tangent-space normal maps and MikkTSpace

A tangent-space normal map stores the high-poly normal *relative to* the low-poly's interpolated
frame (Tangent T, Bitangent B, Normal N) at each texel. RGB = (x, y, z) * 0.5 + 0.5; a flat texel is
(0.5, 0.5, 1.0) = the familiar lilac (128, 128, 255).

The decoder (our pixel shader) must reconstruct **exactly the same TBN** the baker used, otherwise
you see faint seams, shading "smears" and lighting that looks wrong on smooth curved areas. That is
why the industry standardised on **MikkTSpace** (Morten Mikkelsen's tangent basis). Blender's
baker, its glTF/FBX exporters and Unity/Unreal all use it. Requirements for a "synced" pipeline:

1. The **same triangulation** at bake time and runtime. Triangulate the low-poly (Triangulate
   modifier, `quad_method='BEAUTY'` or `'FIXED'`) **before** baking and export that exact mesh.
   A quad split along the other diagonal produces a different tangent interpolation.
2. The **same vertex normals** (smooth/sharp edges, custom normals) at bake and runtime.
3. Export **tangents with sign** (`w` = +-1), e.g. glTF export `export_tangents=True`. Our loader
   must not recompute tangents itself.
4. Shader: compute `B = w * cross(N, T)` **per pixel** from the *interpolated, un-normalised* N and T,
   then normalise the final perturbed normal (the mikktspace.com recommendation).
5. **Green channel convention.** Blender bakes OpenGL style (Y+, green up: `normal_g='POS_Y'`).
   DirectX-style engines expect Y- (green down). This is not a D3D11 hardware rule - it is a
   convention between baker and shader. **We keep OpenGL (Y+) maps** and our HLSL uses `B` as above;
   if a texture ever looks lit from below, the green channel is flipped. Blender 5.x's Normal Map
   node now has `convention = 'OPENGL' | 'DIRECTX'` for previewing either kind.

### 2.3 Cage, extrusion and ray distance

Bakers shoot a ray per texel from the low-poly toward the high-poly and record what it hits.

- **Extrusion (cage):** rays start from an inflated copy of the low-poly ("cage"), pushed out along
  the vertex normals by `cage_extrusion`, and travel inward. The cage must fully enclose the
  high-poly; if the high-poly pokes outside the cage you get holes/black spots.
- **Max ray distance:** how far a ray may travel (0 = unlimited). Too long and rays hit the wrong
  surface (the other side of a thin ear, the cheek hitting the nose); too short and they miss.
- **Custom cage object** (`use_cage=True, cage_object="Jack_cage"`): a duplicate of the low-poly with
  the same topology, pushed out by hand/script where needed (thicker around the ears, tighter between
  fingers). Best quality for difficult places.
- **Averaged vs. explicit normals for the cage:** if the low-poly has hard edges, rays split there and
  leave gaps; that is another reason to keep characters fully smooth.

Starting numbers for a real-scale human in metres:

| Area | Typical high/low difference | `cage_extrusion` | `max_ray_distance` |
|---|---|---|---|
| Face, hands (sculpted wrinkles, pores) | 0.5-3 mm | 0.004-0.008 m | 0.010-0.015 m |
| Clothing folds | 5-20 mm | 0.02-0.03 m | 0.04-0.06 m |
| Buttons, seams sculpted on cloth | 2-5 mm | 0.006-0.01 m | 0.02 m |

Always check the bake for misses (flat lilac patches where detail should be) and for intersections
(details from neighbouring parts appearing in the wrong place).

### 2.4 Common artefacts and their fixes

| Symptom | Cause | Fix |
|---|---|---|
| Wavy lines on cylinders (fingers, arms) | low-poly too coarse, vertex normals bend rays | more segments (8-12 around fingers), or cage tweaks |
| Skewed details (round button bakes as a smear) | rays shoot at angles at the edges of flat areas | support loops near the detail, a custom cage, or float the detail as a separate high-poly piece |
| Black/red/odd spots | rays start inside the high-poly (cage too small) or miss | raise extrusion; check high-poly normals point outward |
| Detail from another part (sleeve bakes into torso) | rays hit the wrong high-poly part | "exploded" bake: move each low/high pair apart before baking, or limit ray distance |
| Seams visible at UV borders | missing padding, differing tangents, mip bleed | margin 16 px at 2048, synced MikkTSpace, padding survives mips |
| Hard lighting break on the low mesh | sharp edges without UV split | split UVs on every hard edge, or make all smooth |
| Staircase/jagged edges in bakes | aliasing (1 ray per texel) | bake at 2x then downsample (box filter), or more samples |
| Banding on smooth gradients | 8-bit storage of subtle normals | bake to float (`float_buffer=True`), save 16-bit PNG, convert with dithering / BC5 |
| Mirrored side wrong in lighting | tangent sign ignored in shader | `B = w * cross(N, T)` |
| Normal map looks "inverted" (dents look like bumps) | green channel convention mismatch | flip G (or set `normal_g='NEG_Y'` at bake) - pick one convention, document it |

### 2.5 The authoring maps and how to get each in Blender

Blender's Cycles bake pass types (`bpy.ops.object.bake(type=...)`, verified in 5.3): `COMBINED, AO,
SHADOW, POSITION, NORMAL, UV, ROUGHNESS, EMIT, ENVIRONMENT, DIFFUSE, GLOSSY, TRANSMISSION`.
There is **no built-in curvature, cavity or thickness bake** - we make them ourselves. The universal
trick: **build any procedural value as an Emission shader, then bake type `EMIT`.** Emission bakes
are exact, noise-free at 1-4 samples, and work with selected-to-active, so the value is computed on
the high-poly and stored in the low-poly's UVs.

| Map | How (Blender) | Notes |
|---|---|---|
| Tangent normal | `type='NORMAL', normal_space='TANGENT'` | ship it. 16 samples is enough for antialiasing |
| Object/world-space normal | `type='NORMAL', normal_space='OBJECT'` | authoring: "up-facing" masks (dust on top, drips under), and for curvature (9.6) |
| Ambient occlusion | `type='AO'` (uses world AO distance), **or** Emission fed by the *Ambient Occlusion* node's `AO` output with an explicit `Distance` | 128-512 samples; distance 0.05-0.15 m for a whole character, 0.01-0.02 m for "cavity AO". `only_local=True` ignores other objects |
| Thickness | Emission <- *Ambient Occlusion* node with `inside=True`, distance 0.02-0.1 m | our convention: store `translucency = 1 - AO_inside` (1 = thin: ears, nostrils, eyelids, finger webs) |
| Cavity | small-radius AO (distance 3-10 mm), or the negative part of curvature | multiplies albedo and specular in creases |
| Curvature | (a) *Geometry* node `Pointiness` (Cycles only, needs a dense high-poly), (b) computed in numpy from object-space normal + position maps (9.6), (c) from the tangent normal map (fine detail only) | convex = edges (wear), concave = crevices (dirt) |
| Position | `type='POSITION'` (world space) or Emission <- *Texture Coordinate* `Object` | float image! Lets numpy evaluate any 3D function per texel (9.7) |
| Height gradient | Emission <- Separate XYZ(position).Z mapped 0 (feet) to 1 (head) | gravity dirt, top-down "painted" light |
| Material/ID map | Emission <- flat colour per high-poly material or per object | selection masks while authoring |
| Displacement / normal from Multires | `scene.render.use_bake_multires = True`, `scene.render.bake.type = 'NORMALS'\|'DISPLACEMENT'`, `bpy.ops.object.bake_image()` | only for sculpts kept as a Multires modifier |
| Procedural detail -> normal map **on the same mesh** | Material with Bump/Normal nodes, bake `NORMAL` without selected-to-active | Cycles bakes the *shading* normal, including Bump node detail. Our main way to turn procedural pores/knit into shipped normal maps |

### 2.6 Bake settings that matter

- Render engine must be Cycles (`scene.render.engine = 'CYCLES'`). EEVEE cannot bake.
- `scene.cycles.samples`: 4-16 for NORMAL/EMIT/POSITION; 128-512 for AO/thickness.
- `scene.cycles.device = 'GPU'` after enabling devices in the Cycles add-on preferences (9.4).
- The bake **target** is the *active Image Texture node* in each material of the active (low) object
  (`material.node_tree.nodes.active = image_node`). The node does not need to be connected.
- Data maps: create the image with `is_data=True` (Non-Color) and `float_buffer=True`.
  Colour bakes (e.g. a baked base colour): `is_data=False` (sRGB).
- `margin=16` (pixels), `margin_type='EXTEND'` (stretch the edge texels outward; better than
  `ADJACENT_FACES` for most of our maps; `ADJACENT_FACES` copies from the neighbour across the seam,
  which can be better for normal maps).
- `use_clear=True` clears the image first.
- Selected-to-active: select high-poly object(s), then the low-poly, low-poly active,
  `use_selected_to_active=True`. Join many high-poly parts into one object first (Blender manual:
  each source object has a fixed CPU memory cost).
- Saving: a float image saved as PNG with `image.save()` writes 16-bit, raw values, no view transform
  (verified in 5.3.1). If you use `image.save_render()` instead, it applies the scene's view
  transform (default **AgX** in 5.x, which would ruin data maps) unless
  `scene.render.image_settings.color_management = 'OVERRIDE'` with view transform `'Standard'`.


### 2.7 Our bake order for a character

1. Low-poly final: topology frozen, triangulated (modifier kept for export), all smooth, UVs packed,
   no overlaps except deliberate mirrors (`bpy.ops.uv.select_overlap()` reports none).
2. High-poly: Multires/sculpt or a subdivided copy with displacement; joined into as few objects as
   possible; normals outward.
3. Optional custom cage.
4. Bake at **2x the target resolution** (4096 for a 2048 ship), float images:
   - tangent normal (ship), object-space normal (authoring), position (authoring),
   - AO 0.1 m (ship, into the mask texture), cavity AO 0.006 m (authoring + ship),
   - thickness 0.05 m (ship as translucency), height gradient (authoring), ID (authoring).
5. Downsample to 2048 with a box filter in numpy (9.5) - this is the antialiasing.
6. Generate curvature from object-normal + position (9.6).
7. Run the procedural texture scripts (sections 3-4) which read these maps and write the shipped maps.
8. Inspect in Blender (preview material, 9.16) **and** in our D3D11 renderer under game lighting.

---------------------------------------------------------------------------------------------------

## 3. Skin texturing

Sources: Adobe Substance 3D tutorials (layer stacks driven by masks), https://substance3d.adobe.com/tutorials/ ;
d'Eon & Luebke, "Advanced Techniques for Realistic Real-Time Skin Rendering", GPU Gems 3 ch. 14:
https://developer.nvidia.com/gpugems/GPUGems3/gpugems3_ch14.html ;
Epic, "Creating Human Skin in Unreal Engine": https://dev.epicgames.com/documentation/unreal-engine/creating-human-skin-in-unreal-engine ;
Epic, "Subsurface Profile Shading Model": https://dev.epicgames.com/documentation/unreal-engine/subsurface-profile-shading-model-in-unreal-engine ;
Jimenez, "Next-Generation Character Rendering" (GDC 2013): http://www.iryoku.com/ ;
Naughty Dog, "Character Shading of Uncharted 4" (SIGGRAPH 2016):
https://history.siggraph.org/wp-content/uploads/2022/06/2016-Realtime-Live-Jiang_-Character-Shading-Of-Uncharted-4.pdf ;
portrait colour theory, e.g. James Gurney's blog https://gurneyjourney.blogspot.com/ (search "color zones of the face").

### 3.1 What real skin looks like (the facts that drive every decision)

- Skin colour comes from **melanin** (brown, epidermis) and **haemoglobin** (red, blood in the
  dermis). Most variation across one face is blood (redness) and thickness, not melanin.
- Light enters skin and **scatters** under the surface: shadow edges glow reddish, small details
  soften, thin parts (ears, nostrils) transmit red light. Do **not** fake this with strong red shadows
  painted into albedo - the shader does it (7.5). Slightly red-tinted occlusion in creases *is* right
  in albedo (a crease really shows deeper, redder tissue).
- Skin specular is a dielectric with IOR ~1.4 -> **F0 ~ 0.028** (`((1.4-1)/(1.4+1))^2`). Grey, never
  coloured. Variation lives in roughness and cavity masking.
- Skin is optically two-layered: thin oily film (sharp highlight) over rougher epidermis (broad
  highlight) -> **dual-lobe specular** (7.5).

### 3.2 Base colour values (sanity ranges)

Albedo contains no lighting. Measured skin albedos are lower and less saturated than people expect.
Average face colour (sRGB 8-bit, as an image editor shows it):

| Skin | Typical sRGB average | Linear luminance (approx.) |
|---|---|---|
| Very light | (215-235, 170-190, 150-170) | 0.45-0.55 |
| Light (Jack, 1960 white American man) | (195-215, 145-165, 120-140) | 0.32-0.42 |
| Medium | (160-185, 115-135, 90-110) | 0.20-0.28 |
| Dark | (90-120, 60-80, 45-60) | 0.06-0.10 |

Checks: average skin saturation (HSV S) **0.25-0.40** - above ~0.45 reads as sunburnt/orange (a top
amateur mistake). Hue 15-30 degrees. No albedo above ~0.92 value; sclera/teeth stay ~0.75-0.85.

### 3.3 The colour zones of the face (portrait painters' "three thirds")

1. **Upper third (forehead, temples):** golden/yellowish - bone near the surface, less blood.
   Hue +3-5 degrees toward yellow, value +2-4 %, saturation -5 %.
2. **Middle third (nose, cheeks, ears):** ruddy - dense capillaries. Hue -3 degrees toward red,
   saturation +10-20 %, value -2 %. Nose tip, nostril rims and ears are the reddest points; ears are
   thin -> high translucency.
3. **Lower third (upper lip, chin, jaw):** in men, cool blue-grey-green **beard shadow** (follicles
   under the skin) even when clean shaven: mix 8-15 % of desaturated blue-green (sRGB ~ (110, 120, 125)),
   value -5-12 %.

| Zone | Colour logic | Roughness | Notes |
|---|---|---|---|
| Eye sockets / under-eye | darker, slightly purple/blue (thin skin over veins), value -8-15 % | 0.40-0.45 | "tired" cue - Jack survived a crash, push a bit |
| Upper eyelid crease | darker, warmer | 0.45 | |
| Eyelid rims (lash line) | pink/red, wet; darkest line at lash roots | 0.25-0.35 | paint a lash-line shadow |
| Tear duct (caruncle) | pink-red, wet | 0.15-0.25 | |
| Lips | not "red": desaturated rose to brownish mauve; lighter vermilion border; inner wet part darker, redder | 0.30-0.45 outer, 0.15-0.25 wet line | vertical lip lines in the normal map |
| Nose | redder, bigger visible pores, oily | 0.35-0.45 | |
| Forehead | oily (T-zone) | 0.35-0.45 | |
| Cheeks | drier, redder blotches | 0.50-0.58 | |
| Chin | oily-ish | 0.40-0.50 | |
| Neck | yellower, less red; horizontal folds | 0.55-0.65 | |
| Ears | red, translucent, darker in folds | 0.50-0.55 | |
| Scalp (under short hair) | lighter, cooler + painted hair colour (5.1) | 0.55-0.70 | |

### 3.4 Layers of variation (large to small)

Base colour = a stack of layers, each driven by a mask, with **small amplitudes**. Realism is many
small layers, not a few strong ones.

1. **Base tone** - one flat colour (3.2).
2. **Zones** (3.3) - soft masks defined in 3D (distances from landmarks: brow line, nose tip, chin),
   2-4 cm falloff.
3. **Large mottling** - low-frequency noise, feature size 2-6 cm; hue +-3 degrees, value +-3 %.
4. **Redness from blood** in thin/curved areas: `mask = translucency*0.6 + convex_curvature*0.4`
   (face only); saturation +10-15 % toward sRGB (200, 90, 80).
5. **Subdermal veins** - very subtle blue-green branches (value -2-4 %, hue toward ~190 degrees) on
   temples, eyelids, neck sides, inner wrists, back of hands. Procedural: Noise with
   `noise_type='RIDGED_MULTIFRACTAL'`, or Voronoi `feature='DISTANCE_TO_EDGE'` with domain warping,
   thresholded into thin lines, times a zone mask.
6. **Blotches, freckles, moles** on sun-exposed areas (nose bridge, upper cheeks, forehead, back of
   hands, top of ears). Freckles 1-4 mm, irregular, clustered: Voronoi F1 (~3 mm cells) kept where the
   per-cell random (`Color` output) passes a threshold, times a cluster-noise mask (node version in
   9.13); colour desaturated brown (sRGB ~ (150, 100, 75)) mixed 15-40 %. Moles: 2-6 on face/neck,
   2-5 mm, darker, slightly raised.
7. **Beard shadow + follicles** (3.6).
8. **Cavity darkening** - multiply by `lerp(1, 0.85-0.92, cavity)`, tinted red-brown, not grey.
9. **AO tint** - only a little AO in albedo (strength 0.2-0.35), tinted red:
   `albedo *= lerp(1, float3(0.85, 0.55, 0.50), (1-AO)*k)`. The shader applies the rest of the AO to
   ambient light (7.8).
10. **Grime / sweat / story** - 4.5 logic on skin: dirt in creases, knuckles, neck folds; a few
    scratches or abrasions (optional, subtle).

### 3.5 Roughness and specular variation

- Base skin roughness (GGX *perceptual* roughness, our shader convention): **0.45-0.55**.
- Zones per the table. Hands: back 0.55-0.65, knuckles 0.6-0.7, palms 0.45-0.5, nails 0.25-0.35.
- **Pores and creases are rougher and occluded:** roughness +0.05-0.1 in cavity, and cavity scales
  specular (`specOcc = lerp(1, 0.3-0.5, cavity)`). This breaks up highlights on nose and forehead -
  the single biggest realism cue in skin specular.
- Roughness noise at 1-3 cm, +-0.04. Without it skin highlights look like plastic.
- Wet/sweaty variant (Rapture is humid; Jack just swam): roughness -0.1 on forehead, nose, upper lip,
  plus a "wetness" mask the shader can scale.

### 3.6 Beard shadow and stubble (1960 clean-shaven man)

- Beard mask in 3D: below a line from the sideburn bottom along the lower cheekbone edge to the mouth
  corner; includes upper lip, chin, jaw, upper neck to the Adam's apple; 1-2 cm fade. Built from
  landmark points (9.7), never by hand-picking pixels.
- Colour: mix toward cool desaturated grey-green-blue (sRGB ~ (105, 115, 120)) by 10-20 % for dark
  hair; value -5-12 %.
- **Follicle dots:** Voronoi F1, cells ~0.4-0.7 mm (1.5-3 texels at 37 px/cm, so a fine speckle),
  10-20 % darker; optionally tiny dimples in the normal.
- Eyebrows: painted hair-colour base under the brow cards (or as the only brows): strokes follow
  growth (inner hairs point up, outer hairs point outward), dense at the head, thinning to the tail.

### 3.7 Micro-normal detail (pores, wrinkles)

| Scale | Size | Where it lives |
|---|---|---|
| Primary forms (folds, nasolabial fold, big wrinkles) | 2-20 mm | sculpt / mesh -> baked normal map |
| Secondary (crow's feet, lip lines, knuckle creases) | 0.3-2 mm | baked normal map |
| Tertiary (pores, micro-furrow crosshatch) | 0.05-0.3 mm | **tiling detail normal map**, masked |

At ~37-50 px/cm a texel is 0.2-0.27 mm, so pores are 1-2 texels - too small for the main map:

- Make a 512x512 tileable pore normal map representing ~2x2 cm of skin, tiled 8-20x across the face UV
  (`uvDetail = uv * tiling`). Procedural on a plane: Voronoi `SMOOTH_F1` dimples + crosshatch furrows
  from two directional patterns at +-60 degrees (Wave or **Gabor**) + fine noise -> Bump -> bake
  NORMAL; or compute in numpy with periodic noise and `height_to_normal(..., wrap=True)` (9.6), which
  is tileable by construction.
- A **detail mask** sets pore strength: strong on nose, cheeks, forehead; weak on eyelids and lips
  (lips get vertical lines); medium on neck; hands use a separate directional crosshatch tile.
- Combine macro + detail normals with **Reoriented Normal Mapping** (7.3; Barre-Brisebois & Hill,
  https://blog.selfshadow.com/publications/blending-in-detail/). Never average two normal maps.
- Blender 5.x `ShaderNodeTexGabor` (inputs `Vector, Scale, Frequency, Anisotropy, Orientation`;
  outputs `Value, Phase, Intensity`) is ideal for directional micro-furrows.
- Expression wrinkles: light in the base map; animated wrinkle-map blending is a later upgrade.

### 3.8 Hands, knuckles, nails and the chain tattoos

- **Back of hand:** thin skin; tendons/veins raised in the normal (0.3-1 mm), slight blue-green, value
  -3 %; drier (0.55-0.65); diamond crosshatch micro-texture.
- **Knuckles:** redder and darker (+15 % saturation toward red, value -5-8 %), concentric wrinkle
  rings around a 3D landmark, rougher (0.65).
- **Finger joints:** 2-3 crease lines per side, darker in cavity. **Fingertips:** redder.
- **Palms:** lighter and yellower, darker palm lines, roughness 0.45-0.5.
- **Nails:** light pink (sRGB ~ (210, 160, 150)), whiter free edge, pale lunula, darker/redder cuticle;
  roughness 0.25-0.35; fine longitudinal ridges; a little dirt under the free edge.
- **Chain-link tattoos (wrists):** ink sits in the dermis, under the surface:
  - colour: aged ink is blue-green-black and desaturated, sRGB ~ (40, 50, 55) at full density, mixed
    70-90 % so skin tone shows through;
  - soft edges (ink spreads): 0.3-0.6 mm (1-2 texels) plus irregular edge noise;
  - **no change** to roughness or normal;
  - generated procedurally in cylindrical coordinates around the wrist axis (`chain_tattoo`, 9.8):
    alternating face-on ring links and edge-on bars, link ~12-15 mm, ~12-14 links around a ~17-18 cm
    wrist, slight sag/spiral and per-link jitter so it is not machine-perfect (tested, works);
  - the user's game screenshots are *reference only*; design our own link shape and spacing.

### 3.9 Procedural-first workflow for skin from code

1. Bake authoring maps (2.7): position, object normal, AO, cavity, curvature, thickness.
2. Define **landmarks** in object space (eye corners, nose tip, mouth corners, chin, ear centres, brow
   points, jaw angles, knuckles, wrist axis points) and save them as JSON beside the model. Other
   heads only need their landmarks re-picked.
3. In numpy, per texel, read its 3D position and normal and compute masks from landmark distances
   (soft falloffs), curvature, AO, thickness and world-up. Masks computed in 3D are **continuous
   across UV seams** - no seam fixing needed.
4. 3D noise: numpy on the position map (`fbm3`, 9.9) or Blender nodes baked with EMIT (9.13).
5. Compose layers (3.4) in linear space; convert to sRGB at the end.
6. Write base colour, roughness, cavity, translucency, detail mask; save; channel-pack (8.4).
7. "Hand-painted" touches (asymmetry, a scar, particular blotches) = scripted strokes: 3D points +
   radius + colour + opacity as soft spheres/capsules (`apply_strokes`, 9.7), stored in JSON, so they
   are versioned and repeatable.

---------------------------------------------------------------------------------------------------

## 4. Cloth, leather and grime

Sources: Filament cloth model, https://google.github.io/filament/Filament.html ("Cloth model");
Estevez & Kulla, "Production Friendly Microfacet Sheen BRDF" (SIGGRAPH 2017):
https://blog.selfshadow.com/publications/s2017-shading-course/imageworks/s2017_pbs_imageworks_sheen.pdf ;
Neubelt & Pettineo, "Crafting a Next-Gen Material Pipeline for The Order: 1886" (SIGGRAPH 2013):
https://blog.selfshadow.com/publications/s2013-shading-course/rad/s2013_pbs_rad_notes.pdf ;
Adobe Substance fabric/knit tutorials (concepts).

### 4.1 Jack's knit sweater

Working assumption (check against our reference screenshots): dark, near-black navy/charcoal wool
crew-neck pullover with ribbed cuffs, hem and neckband; 1960 machine-knit jersey.

**Knit facts:**
- Stockinette (jersey) face = columns of "V"s (wales) vertically, rows (courses) horizontally; each
  stitch is two legs leaning toward each other.
- Gauge: fine machine knit ~7-9 stitches/inch (2.8-3.5 st/cm); sturdy sweater 4-6 st/inch
  (1.6-2.4 st/cm). Pick ~2.4 st/cm wide, ~3.2 rows/cm tall.
- Rib (cuffs, hem, collar): 1x1 or 2x2; raised knit columns alternate with recessed purl columns;
  compressed sideways, opening where stretched.

**Can 14 px/cm show stitches?** ~6 texels per stitch - barely. So:
- **Main baked map:** folds, seams, rib *columns* (2-4 mm, resolves), wear, pilling.
- **Tiling detail map:** the V stitch pattern - a 512x512 tile of e.g. 16x16 stitches (~6.7 x 5 cm),
  tiled at `uv * tiles`, `tiles = UV-island-size-cm / tile-size-cm`. All cloth islands share one
  texel density (1.3), so one tiling factor fits all.

**Procedural stitch height** (one stitch cell, `u, v` in [0,1], v up):

    leg(u, v, s):  p = rotate((u - 0.5 - s*0.18, v - 0.55), s * 28 deg)   # s = -1 left leg, +1 right
                   d = length(p / (0.20, 0.45))                           # tall ellipse, overlaps next row
                   h = smoothstep(1.0, 0.3, d)                            # rounded yarn bump
    stitch = max(leg(u, v, -1), leg(u, v, +1))
    yarn   = stitch * (0.85 + 0.15 * ply_noise(u*8, v*16))               # twisted-ply striations
    height = yarn - 0.15 * fuzz_noise

The legs reach slightly past the cell top so each row's Vs interlock with the row above. Height ->
normal with `height_to_normal(wrap=True)` (9.6); strength so the steepest yarn slope is ~40-50 degrees.

**Rib:** `rib = 0.5 + 0.5*cos(2*pi*x_cm / period_cm)`, period 0.4-0.6 cm (1x1) or 0.8-1.2 cm (2x2),
sharpened with `pow`; knit columns carry the V detail, purl valleys small horizontal bumps.

**Material response:**
- Base colour dark navy/charcoal, e.g. sRGB (35-45, 38-48, 52-62) - not pure black (black wool is
  ~0.02-0.03 linear). Heathered yarn: per-fibre colour noise +-6-8 % value; 2-3 % lighter fibres.
- Roughness 0.8-0.95.
- **Sheen** - the defining look of wool at grazing angles: Charlie sheen lobe (7.6), sheen roughness
  0.35-0.55, sheen colour a lighter desaturated base (`~ sqrt(baseColor) * 0.5-0.8`, cf. Filament).
- **Fuzz:** low-contrast fibre noise in the texture; the sheen lobe makes the silhouette halo; a fuzz
  mask can boost sheen on pilled areas.
- **Fading:** shoulders/upper back +4-6 % value, -10 % saturation; underarms darker (-5 %).
- **Pilling:** fibre balls where cloth rubs - torso sides under the arms, inner sleeves, cuffs, belt
  line. Sparse Voronoi dots 1-3 mm, lighter/greyer, raised, more sheen; density = friction mask.
- **Elbows:** stretched (scale the detail V along the sleeve 1.2-1.4x), abraded (+8-12 % value,
  desaturated), slightly shinier (roughness -0.1). **Cuffs:** stretched rib, frayed edge, darker grime
  inside (hands, grease), a few loose yarn ends.
- Snags (optional, sparing): 1-2 pulled loops; no moth-eaten mess.

### 4.2 Wool trousers

- 1960: wool worsted or flannel, mid-grey/charcoal/brown; pleats, belt loops, pressed front crease,
  often turn-ups.
- Weave: twill (diagonal ribs at ~45 degrees, 0.5-1 mm pitch -> tiling detail) or flannel (felted
  noise, no weave).
- Base: charcoal sRGB ~ (55-70, 55-70, 60-75) or mid-grey ~ (90-110); heathered +-4 %.
- Roughness 0.7-0.85; mild sheen (sheen roughness 0.5-0.6, lower intensity than the knit).
- Folds (cloth sim / sculpt high-poly): knee bags, back-of-knee Z-folds, crotch "whiskers", hip creases.
- **Worn wool gets shiny:** seat, knees, pocket edges -> roughness 0.5-0.6, more sheen; frayed
  lighter pocket edges and hems.
- Dirt and water: darker hems (gravity, splashes); Rapture leaks -> **tide lines**: an irregular line
  5-25 cm above the shoe, lighter salt-crust edge (+10 % value, rough), darker damp below (value -15 %,
  roughness -0.2).

### 4.3 Leather shoes

- 1960 oxford/derby, black or dark brown, leather sole.
- Base: black leather sRGB ~ (25-35); dark brown ~ (55-70, 38-48, 28-35). Dielectric, F0 0.04.
- Roughness: polished toe cap/heel counter 0.2-0.35; vamp (flex area) 0.45-0.6 (creases break the
  polish); sole edge 0.6-0.7.
- Normal: fine grain (Voronoi F1 0.3-0.8 mm, very weak) as tiling detail; **flex creases** across the
  vamp (3-6 wavy lines where the foot bends); welt stitching (dashes at 3-4 mm pitch); eyelets.
- Wear: toe-cap scuffs (lighter, desaturated, roughness ~0.75 - polish gone); heel rubs; worn sole
  edge; salt/dust at the welt. Wet: darker and glossier; the lower 1-2 cm often wet in Rapture.

### 4.4 Shirt collar, belt, buttons

- Shirt collar under the sweater: not pure white - sRGB ~ (210-225), warm; dirt ring on the inner
  edge; roughness 0.75; tiny weave.
- Belt: leather as 4.3 with lighter bent edges; buckle metallic = 1, roughness 0.25-0.5, tarnish
  (darker, rougher) in cavities, polished on edges.

### 4.5 Grime and wear placement logic (all materials)

Wear has a cause; masks follow the cause. Masks 0-1 from authoring maps:

| Cause | Mask recipe | Effect |
|---|---|---|
| **Edge wear** (convex edges rub) | `smoothstep(c0, c1, curvature_convex)`, broken by noise | cloth lighter/desaturated; leather polish removed (rougher); worn wool smoother/shinier |
| **Cavity dirt** | `cavity * (1-AO)^0.5`, noise-modulated | darker, browner, rougher |
| **Contact / friction** | 3D zones (spheres/capsules at elbows, cuffs, knees, seat, inner thighs, underarms, pocket mouths) x noise | pilling, shine, thinning |
| **Bend creases** | concave curvature in fold areas (inside elbows, behind knees) | darker (trapped dirt) |
| **Gravity dirt** | `(1 - height_gradient)^2` + dust on upward faces `max(0, N_world.z)` | dusty/wet lower legs and shoes; dusty shoulder tops |
| **Drips / streaks** | noise stretched 1:8 along world Z below sources (collar, cuffs) x downward-facing | darker damp streaks |
| **Water / damp** | `smoothstep` on world Z with a noisy offset (tide line) | darker, roughness -0.2-0.3, lighter salt edge |
| **Hands' reach** | pocket fronts, front thighs, sweater hem | grease: darker, slightly *lower* roughness |
| **Story** (crash, swim) | a few large soot/oil patches, soaked lower body | sparing |

Amplitude: dirt changes value 5-25 %, not 50 %. Use **2-3 noise frequencies** per mask (large shape,
medium breakup, fine grain). Equal grime everywhere looks like a dirty filter, not dirt.

Dirt materials: dust sRGB ~ (70-90, 60-75, 45-55), roughness 0.85-0.95; grease/oil darker, roughness
0.3-0.5; damp: base x 0.6-0.8, roughness x 0.5.

---------------------------------------------------------------------------------------------------

## 5. Hair cards, eyes, teeth

### 5.1 Hair cards (Jack: short dark 1960 men's cut)

Short back and sides, longer on top, side part, likely pomade -> **clumpy, shinier** hair.
Sources: Karis, "Physically Based Hair Shading in Unreal" (SIGGRAPH 2016):
https://blog.selfshadow.com/publications/s2016-shading-course/karis/s2016_pbs_epic_hair.pdf ;
Scheuermann, "Hair Rendering and Shading" (ATI, GDC 2004):
https://web.engr.oregonstate.edu/~mjb/cs519/Projects/Papers/HairRendering.pdf ;
Castano, "Computing Alpha Mipmaps": http://the-witness.net/news/2010/09/computing-alpha-mipmaps/ ;
80.lv hair-card breakdowns (search "hair cards" at https://80.lv/).

**Card atlas** (1024x1024 or 2048x1024): rows of strand clumps - thick base clumps (scalp coverage),
medium, thin wispy, single flyaways, short "fuzz" patches for hairline and nape; 6-12 variants.

| Map | Content | Storage |
|---|---|---|
| Opacity | strand coverage | A of the colour texture (BC7) |
| Base colour | dark brown-black, per-strand variation (+-10 % value, slight hue) | sRGB |
| Root-to-tip | 0 at root, 1 at tip | linear (mask R) |
| Strand ID / random | random grey per strand | linear (mask G) |
| Depth | strand height above the card | linear (mask B) |
| AO | darker at roots and between clumps | linear (mask A) |
| Flow (optional) | strand direction in card space, RG 0.5-centred; straight cards use the V axis | linear |

**Making it in Blender:** grow strands as curves (Geometry Nodes hair or a script), convert to mesh,
lay them flat above a plane per atlas slot, **render orthographically from above** with
`scene.render.film_transparent = True` and passes for alpha, normal, depth, plus **Shader AOV**
outputs (AOV Output node) for root-to-tip and ID. Rendering gives antialiased coverage for free and
is easier than selected-to-active baking for cards.

**Colour:** dark hair is not black: albedo ~ sRGB (35-50, 25-35, 20-28) for dark brown; roots a bit
darker, tips a touch lighter/warmer (+5 %).

**Scalp:** paint hair colour onto the scalp skin where hair grows (3D scalp mask, soft hairline with
short strokes along the growth direction). This hides card gaps - light scalp showing through is the
most common amateur hair problem.

**Alpha in our D3D11 renderer:**
- Robust: **alpha test** (`clip(alpha - 0.5)`) + **alpha-to-coverage** with MSAA.
- Better edges: pass 1 opaque, alpha test ~0.9, depth write; pass 2 blended, depth test `LESS_EQUAL`,
  no depth write, for soft edges (sort cards back-to-front if possible; small error for short hair).
- **Alpha-tested mips lose coverage** (hair thins at distance): coverage-preserving mips (Castano) -
  per mip, scale alpha so the fraction of texels above the cutoff equals mip 0's.

### 5.2 Eyes

Sources: Jimenez et al., "Next-Generation Character Rendering" (GDC 2013, eyes with refraction
parallax): http://www.iryoku.com/stare-into-the-future ; Epic "Eye" shading model docs (search
"Eye shading model" at https://dev.epicgames.com/documentation/); Naughty Dog link in section 3.

Anatomy: eyeball ~24 mm; cornea ~11.5-12 mm wide, bulging ~2.5-3 mm in front of the sclera; iris
~11.5-12 mm; pupil 2-4 mm in bright light, **5-7 mm in dim light** (Rapture: 4.5-6 mm reads natural);
cornea IOR ~1.376 -> F0 ~0.025.

Geometry: eyeball (sclera + slightly concave iris) + cornea shell (or one mesh with the bulge) + a thin
**tear-line strip** along the lower lid + an **eye-occlusion shell** (transparent mesh that darkens
top and corners = lid shadow; without it eyes look stuck-on and too bright).

**Iris (procedural, polar coordinates r, theta):**
- Radial fibres: noise stretched ~1:20 along r (sample at (r*4, theta*80)).
- **Collarette:** wavy ring at ~35-40 % of the iris radius between the inner pupillary zone (often
  warmer/lighter) and the outer ciliary zone.
- **Crypts:** a few darker lens-shaped holes near the collarette.
- **Limbal ring:** dark ring at the iris edge (value -30-50 %), 0.3-0.5 mm soft. Hugely important.
- Colour per reference, modest saturation; blue = grey-blue base with lighter fibres; brown = warmer.
- Pupil ~0.02 linear, slightly soft edge.

**Sclera:** not white - sRGB ~ (200-220, 195-210, 185-200); warmer/yellower and **pinker toward the
corners**; a few thin red veins from the corners fading out 3-4 mm before the limbus; slightly
bluish-grey near the limbus. Wet layer (cornea + tear film) roughness 0.02-0.08. Shader in 7.9.

### 5.3 Teeth, gums, tongue

- Enamel ivory, not white: sRGB ~ (205-220, 195-205, 165-180); yellower/darker at the gum line,
  translucent blue-grey at incisor edges; light brown staining between teeth (1960 adult).
- Roughness 0.2-0.35 (wet); F0 ~0.05 (enamel IOR ~1.6).
- Gums sRGB ~ (180, 90, 90), roughness 0.25-0.35, a little wrap. Tongue pinkish-red, papillae rougher
  (0.5-0.6), wet edges.
- **Mouth darkness:** back teeth and mouth interior darken strongly (baked AO, or a vertex-colour
  front-to-back gradient: back teeth at 20-30 % brightness). Bright back teeth = "dentures" look.

---------------------------------------------------------------------------------------------------

## 6. Stylised realism: the BioShock / Dishonored painterly look

### 6.1 What we are matching

BioShock (2007) is not photoreal. Characters and world share a **"painted realism"**: believable
materials, but simplified, with exaggerated shapes and lighting, heavy grime, Art Deco shapes, and a
dark world lit by strong local coloured lights (warm amber lamps, cyan/teal water light, neon). Facts
we can lean on:

- Arkane's Dishonored team describe the same family of look: textures hand-painted in Photoshop over
  photo-sourced frequencies, focusing on **volumes and masses**, deliberately **removing visual noise**
  of photo texturing, using shared brushes so everything feels unified; and stress that "painterly"
  means a pictorial feel, not imitating brush strokes. 80.lv "Asset & Material Production in
  Dishonored 2": https://80.lv/articles/asset-material-production-in-dishonored-2/ ; 80.lv "The Wall
  Materials of Dishonored 2": https://80.lv/articles/the-wall-materials-of-dishonored-2 ; Game Informer
  feature on Dishonored 2's art direction:
  https://gameinformer.com/b/features/archive/2016/05/23/oppression-opulence-and-decay-inside-dishonored-2s-bold-art-direction
- BioShock's art direction (Scott Sinclair, art director) and its splicer design are discussed in
  press interviews (e.g. GamesRadar's BioShock post-mortem interview
  https://www.gamesradar.com/bioshock-post-mortem-interview/3); technical texturing details are not
  published, so we **study the game directly**: take screenshots in the user's own game of splicers,
  the Atlas/Ryan/Jack cutscene frames and environment materials, and measure values/saturation in
  an image editor. Reference only - never sample or trace.

### 6.2 What "painterly" means in numbers

1. **Simplify frequencies.** Fewer, bigger shapes; less high-frequency noise. Our layer amplitudes in
   sections 3-4 stay, but fine noise layers are halved and mid-scale "form" layers kept or boosted.
   Squint test: the texture at 25 % size must still show clear zones (face thirds, worn elbows,
   dirty hems).
2. **Value structure first.** Decide light/dark *masses* (lighter top, darker bottom of each form;
   darker toward the feet) and paint them in very gently:
   - top-down gradient multiply on clothing: 1.05 at shoulders -> 0.90 at shoes;
   - per-form "rounding": slight darkening toward silhouettes of big forms (use the object-space
     normal: `1 - 0.08 * (1 - |N . viewForward|)` from a *front* direction baked once - very subtle);
   - **never directional sunlight** in albedo - the game lights Jack dynamically from any side.
3. **Exaggerated, painted occlusion.** AO and cavity are stronger than physically correct and
   **hue-shifted**: skin crevices toward red-brown, cloth crevices toward cool blue-violet or a darker
   saturated version of the base, metal crevices toward warm brown tarnish. Typical: AO-in-albedo
   strength 0.35-0.5 (vs. 0.2-0.35 for realism), cavity 0.25-0.4.
4. **Edge highlights.** Convex-curvature edges brightened 5-12 % and slightly desaturated (painted
   "catch light" + real wear). On cloth: fold ridges; on leather: toe-cap ridge and seams; on skin:
   nose bridge, brow ridge, cheekbones very gently (3-5 %).
5. **Colour temperature push.** Painters' rule: warm light -> cool shadows, and vice versa. Rapture's
   key lights are warm (lamps), fill is cool (water). In albedo: shift occluded areas slightly cool on
   cloth, keep lit-facing parts neutral-warm. In the shader: warm key light colour, cool ambient
   (7.11).
6. **Gradient maps** (one greyscale -> colour ramp): turn a combined greyscale "detail" layer
   (AO x cavity x noise x wear) into colour through a ramp from dark-cool-desaturated to light-warm.
   Applying the *same family of ramps* to every material of a character is what makes the textures
   feel painted by one hand. In Blender: `ShaderNodeValToRGB` (Color Ramp) with several stops; in numpy:
   `np.interp` per channel (9.10).
7. **Limited palette.** Choose 5-7 key colours for the character (skin mid, skin shadow-red, sweater
   navy, trousers charcoal, leather brown-black, dirt brown, accent: tattoo ink) and derive every
   material from them. Desaturate everything slightly (-10-15 %) compared with "realistic" and let
   the lights add colour.
8. **Readable silhouette and face.** Characters should be ~10-15 % brighter in value and slightly
   higher contrast than the surrounding environment textures, and get a rim light (7.10), so they
   read against dark rooms - the same trick games use.

### 6.3 Keeping it cohesive with the game's lighting

- Albedo stays inside plausible PBR ranges (skin 0.3-0.45 linear luminance for Jack, cloth 0.02-0.25,
  nothing near 1.0). Painted lighting stays **low-amplitude and non-directional** (AO, cavity, gentle
  top-down). This lets the same textures work in dark corridors and under bright lamps.
- **Test in game, under the game's own lights**, next to a splicer NPC. Compare: overall value of
  the face, saturation of skin, how dark the clothes get, specular intensity. Our renderer's lights
  must be fed from the scene's lights (or a matched approximation), and our output must pass through
  the same **fog** and post look as the game (7.12), or Jack will "pop" like a sticker.
- Use a "grey world" check: render Jack in our renderer with all textures replaced by 0.18 grey and
  roughness 0.5: shapes must still read. Then put textures back. If textures carry the form more than
  the lighting, the painted lighting is too strong.
- Make a **look-dev scene** in Blender that imitates a Rapture corridor: dark, one warm point light,
  one cool fill, teal rim from behind, exponential fog. Preview every texture change there first.

---------------------------------------------------------------------------------------------------

## 7. Real-time shading we implement in HLSL

Notation: N normal, V view (to eye), L light (to light), H = normalize(V + L), all unit;
`NoL = saturate(dot(N, L))` etc. `r` = perceptual roughness from the texture, `a = r*r` (GGX alpha).
All in linear space. Main references: Filament docs https://google.github.io/filament/Filament.html ;
Karis, "Real Shading in Unreal Engine 4" (SIGGRAPH 2013 PBS course):
https://blog.selfshadow.com/publications/s2013-shading-course/karis/s2013_pbs_epic_notes_v2.pdf ;
Lagarde & de Rousiers, "Moving Frostbite to PBR" (SIGGRAPH 2014):
https://seblagarde.files.wordpress.com/2015/07/course_notes_moving_frostbite_to_pbr_v32.pdf ;
Burley, "Physically-Based Shading at Disney" (SIGGRAPH 2012):
https://media.disneyanimation.com/uploads/production/publication_asset/48/asset/s2012_pbs_disney_brdf_notes_v3.pdf

### 7.1 Inputs and conventions

- Textures: base colour `DXGI_FORMAT_BC7_UNORM_SRGB` (hardware converts to linear on sample); normal
  `BC5_UNORM` (RG); masks `BC7_UNORM` (linear). Samplers: anisotropic 8-16x, wrap for tiling details,
  clamp is not needed for atlases (padding handles it).
- Clamp roughness: `r = max(r, 0.045)` (avoids GGX precision problems; Filament's value), and for
  very small lights use `r >= 0.08`.
- Light units: we do not need physical units; keep light intensities so a lit 0.18 grey reaches
  ~0.18-0.5 before tone mapping in typical game lights.

### 7.2 Standard PBR (metal/rough, GGX)

    float D_GGX(float NoH, float a) {
        float a2 = a * a;
        float d  = (NoH * NoH) * (a2 - 1.0) + 1.0;
        return a2 / (PI * d * d);
    }
    // Height-correlated Smith visibility (includes the 1/(4 NoL NoV) term)
    float V_SmithGGXCorrelated(float NoV, float NoL, float a) {
        float a2 = a * a;
        float gv = NoL * sqrt(NoV * NoV * (1.0 - a2) + a2);
        float gl = NoV * sqrt(NoL * NoL * (1.0 - a2) + a2);
        return 0.5 / max(gv + gl, 1e-5);
    }
    float3 F_Schlick(float VoH, float3 f0) {
        return f0 + (1.0 - f0) * pow(1.0 - VoH, 5.0);
    }
    float3 DirectPBR(float3 N, float3 V, float3 L, float3 lightColor,
                     float3 baseColor, float metallic, float r, float specLevel /*F0 dielectric*/) {
        float3 H = normalize(V + L);
        float NoV = abs(dot(N, V)) + 1e-5, NoL = saturate(dot(N, L));
        float NoH = saturate(dot(N, H)),   VoH = saturate(dot(V, H));
        float a = r * r;
        float3 f0 = lerp(specLevel.xxx, baseColor, metallic);      // specLevel 0.04 default, skin 0.028
        float3 F  = F_Schlick(VoH, f0);
        float3 spec = D_GGX(NoH, a) * V_SmithGGXCorrelated(NoV, NoL, a) * F;
        float3 diff = (1.0 - metallic) * baseColor / PI * (1.0 - F);   // simple energy split
        return (diff + spec) * lightColor * NoL;
    }

Parameter ranges: dielectric F0 0.02-0.05 (0.04 default; skin 0.028; water 0.02; cornea 0.025;
enamel 0.05); metals F0 = base colour (0.5-1.0); roughness 0.045-1.0.

### 7.3 Normal mapping (MikkTSpace-correct)

    // VS outputs: float3 nrmWS, float4 tanWS (xyz tangent, w sign) - NOT normalised in VS->PS interpolation
    float3 DecodeBC5(float2 rg) {
        float2 xy = rg * 2.0 - 1.0;
        return float3(xy, sqrt(saturate(1.0 - dot(xy, xy))));
    }
    float3 PerturbNormal(float3 nI, float4 tI, float3 nTS) {
        float3 B = tI.w * cross(nI, tI.xyz);          // per pixel, from interpolated vectors
        return normalize(nTS.x * tI.xyz + nTS.y * B + nTS.z * nI);
    }
    // Detail blending: Reoriented Normal Mapping (Barre-Brisebois & Hill 2012)
    float3 BlendRNM(float3 base, float3 detail) {     // both tangent-space, unit
        float3 t = base   + float3(0, 0, 1);
        float3 u = detail * float3(-1, -1, 1);
        return normalize(t * dot(t, u) / t.z - u);
    }
    // detail strength: scale detail.xy by mask before renormalising: detail.xy *= k; detail = normalize(detail)

Skinned meshes: skin the tangent with the same matrices as the normal; keep `w` from the vertex.
If using mirrored UVs, the `w` sign is what makes them work - do not drop it.

### 7.4 Specular anti-aliasing (stops glittering highlights on detailed normals)

Filament's geometric specular AA (Kaplanyan/Tokuyoshi-style), applied to `r` before shading:

    float SpecularAA(float3 Nws, float r, float sigma2 /*0.15-0.25*/, float kappa /*0.18-0.2*/) {
        float3 du = ddx(Nws), dv = ddy(Nws);
        float variance = sigma2 * (dot(du, du) + dot(dv, dv));
        float kernel   = min(2.0 * variance, kappa);
        float a2 = saturate(r * r * r * r + kernel);       // r^4 = alpha^2
        return sqrt(sqrt(a2));                              // back to perceptual roughness
    }

Plus offline: when building normal-map mips, store the shortening of averaged normals as extra
roughness in the roughness mips (Toksvig / "LEAN-lite"): for each mip texel, `len = |avg(n)|`,
`a2' = a2 + (1 - len) / len` (clamped), written to the roughness mip.

### 7.5 Skin

Three options, cheapest first. Implement A+B now; C later if we ever add a screen-space pass.

**A. Wrapped, tinted diffuse (very cheap).**

    float3 SkinWrapDiffuse(float NoL_signed, float3 w /*per channel wrap*/) {
        return saturate((NoL_signed + w) / (1.0 + w)) / (1.0 + w);   // energy-normalised wrap
    }
    // w ~ float3(0.45, 0.20, 0.15): red light wraps further into shadow than green/blue

Gives soft, red-shifted terminators. Use the **blurred normal for the red channel** (sample the normal
map at a lower mip/biased LOD, e.g. +2-3) and the sharp normal for G/B and specular: skin details
look softer in diffuse because light scatters (Penner and d'Eon both recommend separate diffuse
normals per channel).

**B. Pre-integrated skin (Penner & Borshukov 2011).** Precompute a 2D LUT indexed by
`u = NoL*0.5+0.5` and `v = curvature` (1/radius) that stores the diffuse response of a sphere of that
radius under the skin diffusion profile. At runtime `diffuse = LUT(u, v) * albedo * lightColor`
(no extra NoL - it is inside the LUT). Curvature from a **baked curvature map** (stable; screen-space
`length(fwidth(N))/length(fwidth(P))` flickers). The diffusion profile is the sum of six Gaussians
from d'Eon & Luebke (GPU Gems 3 ch. 14):

| variance (mm^2) | R | G | B |
|---|---|---|---|
| 0.0064 | 0.233 | 0.455 | 0.649 |
| 0.0484 | 0.100 | 0.336 | 0.344 |
| 0.187 | 0.118 | 0.198 | 0.000 |
| 0.567 | 0.113 | 0.007 | 0.007 |
| 1.99 | 0.358 | 0.004 | 0.000 |
| 7.41 | 0.078 | 0.000 | 0.000 |

LUT integral for radius `rad` (mm) and angle `theta` (`NoL = cos theta`), integrating over the ring:

    D(theta, rad) = sum_x [ saturate(cos(theta + x)) * R(2*rad*sin(x/2)) ] / sum_x R(2*rad*sin(x/2)),  x in [-pi, pi]
    R(d) = sum_i w_i * exp(-d^2 / (2 v_i))          (per channel; 1/(2 pi v) normalisation is optional because we divide)

Generate a 256x256 RGBA16F LUT offline in numpy (9.11). Note the known bug report about Penner's
original integration bounds (https://jonmoore.squarespace.com/blog/2014/4/19/notes-on-skin-shading.html) -
integrate the full -pi..pi. Penner also softens shadow edges with a "penumbra LUT" (shadow value
remapped red-first); a simple version: `shadowRGB = pow(shadow, float3(0.5, 1.0, 1.2))`.
Penner's slides: https://www.slideshare.net/slideshow/penner-preintegrated-skin-rendering-siggraph-2011-advances-in-realtime-rendering-course/13966747

**C. Separable screen-space SSS (Jimenez et al. 2015).** Blur the diffuse lighting buffer of skin
pixels with two 1D passes (~7-17 samples each) using a separable kernel fitted to skin. Highest
quality real-time, needs a diffuse-only render target and stencil for skin. Paper:
https://graphics.unizar.es/papers/Separable-Subsurface-Scattering.pdf ; expanded Activision report:
https://www.activision.com/cdn/research/Separable_Subsurface_Scattering_Expanded_Technical_Report_NEW.pdf .
Unreal's Subsurface Profile model is this family (Burley option too):
https://dev.epicgames.com/documentation/unreal-engine/subsurface-profile-shading-model-in-unreal-engine

**Transmission (ears, nostrils, fingers in backlight)**, from the thickness/translucency map:

    float3 SkinTransmit(float3 N, float3 L, float3 V, float translucency, float3 lightColor, float shadow) {
        float  wrapBack = saturate(dot(V, -L) * 0.5 + 0.5);              // light behind the surface
        float  thin     = translucency;                                    // 1 = thin
        float3 tint     = float3(1.0, 0.25, 0.12);                         // blood-red transmission
        return lightColor * tint * thin * thin * pow(wrapBack, 4.0) * saturate(-dot(N, L) + 0.3) * shadow_soft(shadow);
    }

(shadow_soft = a widened/softened shadow sample; use 1.0 if no shadow map.)

**Dual-lobe specular for skin:** two GGX lobes, mixed:

    spec = lerp(SpecGGX(a0), SpecGGX(a1), mix)  with  r0 = r * 0.75, r1 = r * 1.3 (clamped), mix ~ 0.15-0.25
    F0 = 0.028; cavity multiplies spec; specular is NOT tinted by albedo.

The sharp lobe gives the oily glint, the broad lobe the sheen across cheeks. (Unreal's Subsurface
Profile exposes the same three controls - two roughness multipliers and a lobe mix - see its doc for
its defaults.) Ranges: r0 multiplier 0.6-0.9, r1 multiplier 1.1-1.6, mix 0.1-0.35.

### 7.6 Cloth sheen (wool, flannel)

Charlie sheen (Estevez & Kulla 2017), with the Neubelt-Pettineo visibility (as in Filament):

    float D_Charlie(float a, float NoH) {          // a = sheenRoughness^2
        float invA  = 1.0 / a;
        float sin2h = max(1.0 - NoH * NoH, 0.0078125);
        return (2.0 + invA) * pow(sin2h, invA * 0.5) / (2.0 * PI);
    }
    float V_Neubelt(float NoV, float NoL) {
        return saturate(1.0 / (4.0 * (NoL + NoV - NoL * NoV)));
    }
    float3 ClothSheen(..) { return D_Charlie(a, NoH) * V_Neubelt(NoV, NoL) * sheenColor; }

Alternative: Ashikhmin velvet distribution (used by The Order: 1886):

    float D_Ashikhmin(float a, float NoH) {
        float a2 = a * a, cos2h = NoH * NoH, sin2h = max(1.0 - cos2h, 0.0078125), sin4h = sin2h * sin2h;
        float cot2 = -cos2h / (a2 * sin2h);
        return 1.0 / (PI * (4.0 * a2 + 1.0) * sin4h) * (4.0 * exp(cot2) + sin4h);
    }

Cloth diffuse: Lambert with a gentle wrap so folds are not pitch black, and an optional subsurface tint
(Filament: `Fd *= saturate((NoL + 0.5) / 2.25)`; with `subsurfaceColor`: `Fd *= saturate(subsurfaceColor + NoL)`).
Combine: `cloth = diffuse + sheen` (+ a weak GGX lobe with roughness 0.8-0.9 and F0 0.04 if desired,
scaled by `1 - sheenWeight`). Ranges: wool sheen roughness 0.35-0.55, sheen colour 0.04-0.25 linear;
flannel trousers 0.5-0.6 roughness, sheen 0.03-0.12. Leather does not use sheen - plain GGX.

### 7.7 Hair (cards)

**Kajiya-Kay with Scheuermann's two shifted highlights** (cheap, robust):

    float StrandSpec(float3 T, float3 H, float exponent) {
        float ToH = dot(T, H);
        float sinTH = sqrt(saturate(1.0 - ToH * ToH));
        float dirAtten = smoothstep(-1.0, 0.0, ToH);
        return dirAtten * pow(sinTH, exponent);
    }
    float3 ShiftT(float3 T, float3 N, float shift) { return normalize(T + shift * N); }

    // T = strand direction (card tangent along root->tip, from mesh tangent or flow map)
    float shiftTex = mask.g - 0.5;                       // per-strand random from ID map
    float3 T1 = ShiftT(T, N, primaryShift   + shiftTex * 0.2);   // primaryShift   ~ -0.1 .. 0.0 (toward tip)
    float3 T2 = ShiftT(T, N, secondaryShift + shiftTex * 0.2);   // secondaryShift ~ +0.1 .. +0.2 (toward root)
    float3 spec = specColor1 * StrandSpec(T1, H, exp1)                    // exp1 ~ 150-400, specColor1 ~ 0.1-0.3 neutral
                + specColor2 * baseColor * StrandSpec(T2, H, exp2) * sparkle;  // exp2 ~ 30-100, tinted, sparkle noise 0.3-1
    float3 diff = baseColor * saturate(lerp(0.25, 1.0, dot(N, L)));       // Scheuermann's wrapped diffuse
    color = (diff + spec * NoL_wrapped) * lightColor * shadow * ao;

Pomade (Jack): higher exp1 (300-500), stronger specColor1, cleaner (less shift noise).

**Physically-based option (Marschner approximation, as in Karis 2016):** three lobes along the
longitudinal angle: **R** (surface reflection, shifted by `alpha ~ -3..-8 deg` toward the root,
width `beta_R ~ roughness`), **TT** (light through the strand, strong in backlight, tinted by
absorption, shift `-alpha/2`, width `beta/2`), **TRT** (internal reflection, tinted, shift `-3*alpha/2`,
width `2*beta`). Each lobe = longitudinal Gaussian `M(theta_h)` x azimuthal term `N(phi)`. Use when
the cheap model looks too plasticky; for short hair Kajiya-Kay is usually enough.

Hair shadowing: hair should self-shadow and shadow the scalp. Minimum: AO in the card texture,
depth-based darkening toward the scalp, and a shadow map that includes the cards (alpha tested).

### 7.8 Ambient light, ambient occlusion, specular occlusion, micro-shadows

Our renderer lives inside BioShock's dark scenes. Ambient model options:
- **Hemisphere ambient:** `amb = lerp(groundColor, skyColor, N.y*0.5+0.5)` (cool blue-teal above,
  dark warm below for Rapture); or 2nd-order spherical harmonics fitted to a few scene probe colours.
- **Specular ambient:** a small prefiltered cubemap (128^2, mips = roughness) of a generic Rapture
  interior we make ourselves, or no cubemap and Karis's analytic env-BRDF approximation times an
  ambient colour:

        float3 EnvBRDFApprox(float3 specColor, float r, float NoV) {   // Karis 2014, "PBS on Mobile"
            const float4 c0 = float4(-1, -0.0275, -0.572, 0.022);
            const float4 c1 = float4( 1,  0.0425,  1.04, -0.04);
            float4 rr = r * c0 + c1;
            float a004 = min(rr.x * rr.x, exp2(-9.28 * NoV)) * rr.x + rr.y;
            float2 AB = float2(-1.04, 1.04) * a004 + rr.zw;
            return specColor * AB.x + AB.y;
        }

  (https://www.unrealengine.com/en-US/blog/physically-based-shading-on-mobile)

**Ambient occlusion applies to ambient light only**, never to direct lights (a top mistake: it makes
everything dirty and flat). Use the **multi-bounce** fit so AO on bright albedo is not too dark
(Jimenez et al. 2016, "Practical Real-Time Strategies for Accurate Indirect Occlusion"):

    float3 MultiBounceAO(float ao, float3 albedo) {
        float3 a =  2.0404 * albedo - 0.3324;
        float3 b = -4.7951 * albedo + 0.6417;
        float3 c =  2.7552 * albedo + 0.6903;
        return max(ao, ((ao * a + b) * ao + c) * ao);
    }

**Specular occlusion** (Lagarde, Frostbite):

    float SpecOcclusion(float NoV, float ao, float r) {
        return saturate(pow(NoV + ao, exp2(-16.0 * r - 1.0)) - 1.0 + ao);
    }
    // multiply by the cavity-derived specOcc too

**Micro-shadowing** (direct light attenuated in creases; Naughty Dog, as given in Filament):

    float MicroShadow(float NoL, float ao) {
        float aperture = rsqrt(max(1.0 - ao, 1e-4));
        return saturate(NoL * aperture);
    }

Apply it to direct lights with the *cavity/AO* map so creases do not light up when a lamp hits them
at grazing angles.

### 7.9 Eyes

- **Cornea / wet layer:** GGX with r = 0.02-0.08, F0 0.025, normal = smooth geometric eyeball normal
  (not the iris detail). Always add the env/ambient spec so there is a catchlight; in very dark scenes
  add a dim fake light near the camera (`catchlight = 0.05-0.15 * D_GGX(...)`, eyes only).
- **Iris:** diffuse with the iris colour, **refraction parallax**: move the iris UV by
  `offset = irisDepth * refractedV.xy` where `refractedV = refract(-V, N_cornea, 1/1.376)` expressed in
  the eye's tangent frame; `irisDepth ~ 2-3 mm` mapped to UV units (iris radius in UV). Dark limbal
  ring from the texture; iris receives little specular of its own.
- **Sclera:** wrapped diffuse (w ~ 0.3, slightly red), small roughness under the wet layer.
- **Occlusion:** the eye-occlusion shell and baked AO; shadow from the upper lid is what makes eyes
  look set in the head.

### 7.10 Rim light (artistic, for readability)

    float rim = pow(1.0 - saturate(dot(N, V)), rimPower) * saturate(dot(N, rimDirWS) * 0.5 + 0.5);
    color += rim * rimColor * rimMask;      // rimPower 3-5, rimColor teal (water light), intensity 0.05-0.3

Use a "back light" direction in view space (e.g. above-behind), multiply by AO so creases do not
rim-light, and keep it subtle; reduce on skin with roughness (rim is a fake Fresnel/backlight).

### 7.11 Shadowing

- Main light shadow map: 1024-2048 for the character only (tight frustum around Jack); PCF 3x3-5x5
  Poisson, slope-scaled depth bias + **normal-offset bias** (offset the lookup position along the normal
  by ~1-2 shadow texels in world size) to kill acne on skin.
- Skin: soften the shadow edge (bigger PCF radius for skin pixels or Penner's penumbra tint, 7.5).
- If no shadow map yet: at least a capsule/blob AO under the feet and self-occlusion via the AO map.
- Contact shadows: optional short screen-space ray (8-16 steps over 2-5 cm) toward the light.

### 7.12 Tone mapping and matching a dark game scene

Our pixels end up in BioShock's frame. Two cases:

1. **We render before the game's post-processing** (into its HDR/scene buffer): output linear values
   in the game's scale; the game tone-maps, blooms and fogs us. Best match.
2. **We render after** (into the final LDR back buffer): we must tone-map, fog and gamma-encode
   ourselves to *imitate* the game. Then:

        // ACES fit (Narkowicz 2015): https://knarkowicz.wordpress.com/2016/01/06/aces-filmic-tone-mapping-curve/
        float3 ACESFilm(float3 x) { return saturate((x*(2.51*x+0.03)) / (x*(2.43*x+0.59)+0.14)); }
        // Hable / Uncharted 2 filmic: A=0.15 B=0.50 C=0.10 D=0.20 E=0.02 F=0.30, white W=11.2
        float3 Hable(float3 x) { return ((x*(0.15*x+0.05)+0.004)/(x*(0.15*x+0.50)+0.06)) - 0.0667; }
        float3 HableTM(float3 c, float exposure) { return Hable(c*exposure) / Hable(11.2.xxx); }
        // then fog (match game's fog colour/density), then linear -> sRGB (or write to an _SRGB RTV)

   Tune `exposure` (start 1.0-2.0) and fog by **side-by-side screenshots against NPCs** in the same
   room. BioShock's look has crushed, slightly lifted blacks in places and saturated highlights:
   a final small curve (lift 0.01-0.02, saturation 0.9-1.0) may be needed. Measure, don't guess.

- **Fog is mandatory**: underwater Rapture uses distance/height fog; an unfogged character looks
  pasted on. Apply `color = lerp(color, fogColor, 1 - exp(-density * distance))` with the scene's
  values (from the engine if accessible, otherwise matched by eye).

### 7.13 Putting the skin shader together (outline)

    // per light:
    float3 Nd_r = normal from biased-LOD sample (blurred), Nd = sharp normal
    float  sh  = shadow(L);
    float3 diff = PreIntegratedLUT(dot(Nd_r..) per channel, curvature) * albedo;   // or wrap (7.5 A)
    float3 spec = lerp(GGX(r*0.75), GGX(r*1.3), 0.2) * F(0.028) * cavitySpecOcc;
    float3 tr   = SkinTransmit(...);
    lit += (diff * shadowRGB(sh) + spec * sh * MicroShadow(NoL, cavityAO)) * lightColor + tr;
    // ambient:
    lit += albedo * ambient(N) * MultiBounceAO(ao, albedo)
         + EnvBRDFApprox(0.028, r, NoV) * ambientSpec(R) * SpecOcclusion(NoV, ao, r);
    lit += rim;  then fog / tone map per 7.12

---------------------------------------------------------------------------------------------------

## 8. Resolutions, memory, mipmaps, colour spaces, packing

### 8.1 Block-compressed formats (D3D11 feature level 11_0)

| Format | Bytes/pixel | Channels | Use |
|---|---|---|---|
| BC1 | 0.5 | RGB (+1-bit A) | cheap colour, low quality on gradients |
| BC3 | 1 | RGBA | legacy RGBA |
| BC4 | 0.5 | R | single masks (alpha, height) |
| BC5 | 1 | RG | **normal maps** (reconstruct Z) |
| BC7 | 1 | RGB(A) high quality | **base colour (+A), packed masks** |
| BC6H | 1 | RGB HDR | cubemaps / HDR |
| R8G8B8A8 | 4 | | uncompressed (debug only) |

Mip chain adds 1/3: `size_with_mips = size * 1.333`.

| Size | BC7/BC5 with mips | BC1/BC4 with mips | RGBA8 with mips |
|---|---|---|---|
| 512^2 | 0.33 MiB | 0.17 MiB | 1.33 MiB |
| 1024^2 | 1.33 MiB | 0.67 MiB | 5.33 MiB |
| 2048^2 | 5.33 MiB | 2.67 MiB | 21.3 MiB |
| 4096^2 | 21.3 MiB | 10.7 MiB | 85.3 MiB |

### 8.2 Jack's budget (recommended)

| Set | Maps | Memory |
|---|---|---|
| Head+hands 2048 | colour BC7 sRGB (A = translucency), normal BC5, mask BC7 (R AO, G rough, B cavity, A detail-mask) | 16 MiB |
| Body 2048 | colour BC7 sRGB (A = sheen/fuzz weight), normal BC5, mask BC7 (R AO, G rough, B material select (cloth/leather/metal), A wear) | 16 MiB |
| Hair 1024 (or 2048x1024) | colour+alpha BC7 sRGB, mask BC7 (root-tip, ID, depth, AO), normal/flow BC5 optional | 2.7-5.3 MiB |
| Eyes 512, teeth 512 | colour BC7, mask BC7 | ~1.3 MiB |
| Detail tiles 512 | pore, knit, rib, twill, leather grain normals (BC5) | ~1.7 MiB |
| LUT | pre-integrated skin 256x256 RGBA16F | 0.5 MiB |
| **Total** | | **~38-41 MiB** |

All co-op players drawn with the same Jack share one copy. If 4 different characters: ~160 MiB, still
fine on 2 GB+ GPUs. A "low" option: drop the top mip at load (2048 -> 1024) = one quarter memory.
Consistency check with the 2007 world: BioShock's environment textures are much lower res; a 2048
character can look *sharper* than the world. If so, bias the LOD (+0.5) or ship 1024 for body.

### 8.3 Mipmaps done right

- Generate mips **in linear space** for colour (sRGB -> linear, filter, -> sRGB). DirectXTex `texconv`
  does this when told the input is sRGB (`-srgbi` / `-srgb`).
- Filter: box is acceptable; Kaiser/Lanczos keeps sharper mips (texconv `-if FANT`/`CUBIC`, or our own).
- **Normal maps:** filter XY, renormalise; store lost length as extra roughness (7.4 Toksvig) so
  distant cloth doesn't sparkle.
- **Alpha-test hair:** coverage-preserving mips (5.1).
- Padding must hold at least until mip 4 (16 px at 2048 -> 1 px at mip 4).

### 8.4 sRGB vs linear, channel packing rules

- **sRGB:** base colour, sheen colour, hair colour, any "colour you would pick in a picker".
- **Linear:** normal, roughness, metallic, AO, cavity, thickness, masks, height, flow, IDs, LUTs.
- Never pack linear data into the RGB of an sRGB texture (it gets "gamma-decoded" by the sampler).
  The **alpha of an sRGB BC7 texture is always linear**, so putting translucency/sheen weight in the
  colour texture's alpha is fine.
- Pack maps that are sampled together and need similar precision. If you ever use BC1, put roughness
  in G (6 bits vs 5 for R and B); in BC7 all channels have similar quality.
- Our packing standard (8.2). The glTF convention for preview exports is ORM (R = AO, G = roughness,
  B = metallic): https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html#metallic-roughness-material

### 8.5 Export to DDS

- Save from Blender as 16-bit PNG (data) / 8- or 16-bit PNG (colour), then convert:
  - Microsoft **DirectXTex texconv** (MIT licence): https://github.com/microsoft/DirectXTex
    - colour: `texconv -f BC7_UNORM_SRGB -srgbi -m 0 -y -o out jack_head_col.png`
    - normal: `texconv -f BC5_UNORM -m 0 -y -o out jack_head_nrm.png`
    - mask:   `texconv -f BC7_UNORM -m 0 -y -o out jack_head_msk.png`
    (`-m 0` = full mip chain; check `texconv -help` for the exact flags of the downloaded version.)
  - Cross-platform alternative: AMD **Compressonator** (MIT): https://github.com/GPUOpen-Tools/compressonator
- Record both tools in `docs/licenses.md` when added.
- Or write our own mip generator in numpy (for Toksvig and coverage mips) and let texconv only compress
  (`-m 1` with pre-built mips in a DDS, or feed each mip level).

---------------------------------------------------------------------------------------------------

## 9. Doing all of this from Blender Python scripts

Everything in this section was run in **Blender 5.3.1 background mode** on 2026-12-12 (a test scene:
a 24-sided "forearm" low-poly, a subdivided + displaced high-poly, baking position / object normal /
tangent normal / AO by selected-to-active, then curvature, 3D noise, the chain tattoo, a stroke, a
gradient map, a decal, the skin LUT, and 16-bit PNG saving - total 3 s on CPU at 512 px).

### 9.0 Blender 5.x API facts that bite (verified)

- `material.node_tree` exists for every new material (no need for the old `use_nodes = True`).
- Principled BSDF input names in 5.3: `Base Color, Metallic, Roughness, IOR, Alpha, Thin Wall, Normal,
  Weight, Diffuse Roughness, Subsurface Weight, Subsurface Radius, Subsurface Scale, Subsurface IOR,
  Subsurface Anisotropy, Specular IOR Level, Specular Tint, Anisotropic, Anisotropic Rotation, Tangent,
  Transmission Weight, ..., Coat Weight, Coat Roughness, Coat IOR, Coat Tint, Coat Normal, Sheen Weight,
  Sheen Roughness, Sheen Tint, Emission Color, Emission Strength, Thin Film Thickness, Thin Film IOR`.
- Noise/Wave/Color Ramp "Fac" sockets are now **displayed as `Factor`**; the identifier is still `Fac`
  (`outputs["Fac"]` still works). Noise outputs: `Factor, Color`; Voronoi outputs: `Distance, Color,
  Position, W, Radius`; Noise `noise_type` in `MULTIFRACTAL, RIDGED_MULTIFRACTAL, HYBRID_MULTIFRACTAL,
  FBM, HETERO_TERRAIN` (the old Musgrave node is merged into Noise).
- **Mix node** (`ShaderNodeMix`) has several sockets with the same name (`A`, `B`, `Result` for each
  data type). Address them by identifier: `Factor_Float`, `A_Color`, `B_Color`, `Result_Color`
  (or by index 0, 6, 7 and output 2 for `data_type='RGBA'`). The `sock()` helper below does this.
- Geometry node outputs include `Pointiness` (Cycles only) and `Random Per Island`.
- Ambient Occlusion node: properties `inside`, `only_local`, `samples`; inputs `Color, Distance, Normal`;
  outputs `Color, AO`. Bevel node: `samples`, inputs `Radius, Normal`.
- Normal Map node: `space` (`TANGENT, OBJECT, WORLD, BLENDER_OBJECT, BLENDER_WORLD`), `uv_map`, and
  new `convention` (`OPENGL` / `DIRECTX`).
- `bpy.data.images.new(name, width, height, alpha=False, float_buffer=False, stereo3d=False,
  is_data=False, tiled=False)`.
- `Image.pixels.foreach_get/foreach_set` with a float32 numpy array is the fast path (orders of
  magnitude faster than `img.pixels[:]`). Pixel rows start at the **bottom** (V = 0).
- `img.save()` on a float image with `file_format='PNG'` writes **16-bit** with raw values (no view
  transform). `img.save_render()` applies the scene view transform (AgX by default) unless overridden.
- Cycles bake pass type lives on `bpy.ops.object.bake(type=...)` / `scene.cycles.bake_type`;
  `scene.render.bake` (`BakeSettings`) holds margin, cage, normal space, selected-to-active etc.;
  `scene.render.bake.type` is only for **Multires** baking (`NORMALS, DISPLACEMENT, VECTOR_DISPLACEMENT`).
- Bundled offline API docs: `D:\chrome downloads\twitch project\tools\blender_mcp\mcp\blmcp\data\api\`
  (`bpy.ops.object.rst` for bake, `bpy.ops.uv.rst`, `bpy.types.*.rst`), manual in `...\data\manual\`.
  Online: https://docs.blender.org/api/current/ .

### 9.1-9.12 The helper library (`texlib.py`)

Save as `tools/blender/texlib.py` (or similar) and `sys.path.insert` its folder in each script.
Contents: node building (9.1), texel density (9.3), Cycles/GPU setup and baking (9.4), image <-> numpy,
16-bit save, sRGB conversion, downsampling (9.5), curvature and height->normal, blur (9.6), 3D masks
and scripted strokes (9.7), the wrist chain tattoo (9.8), 3D fBm noise (9.9), gradient maps (9.10),
the pre-integrated skin LUT (9.11) and box-projected decals (9.12).

```python
# texlib.py - texture-authoring helpers for Blender 5.3 (bpy + numpy only)
import bpy, bmesh, math
import numpy as np

# ---------------------------------------------------------------- 9.1 node building
def new_material(name):
    mat = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    nt = mat.node_tree                     # 5.x: materials always have a node tree
    for n in list(nt.nodes):
        nt.nodes.remove(n)
    return mat, nt

def node(nt, type_name, loc=(0, 0), **props):
    n = nt.nodes.new(type_name)
    n.location = loc
    for k, v in props.items():
        setattr(n, k, v)
    return n

def link(nt, out_socket, in_socket):
    nt.links.new(out_socket, in_socket)

def sock(n, name_or_id, output=True):
    """Find a socket by identifier first (stable), then by display name.
    Needed because e.g. Mix has several inputs called 'A'; Noise 'Fac' is shown as 'Factor' in 5.x."""
    coll = n.outputs if output else n.inputs
    for s in coll:
        if s.identifier == name_or_id and s.enabled:
            return s
    for s in coll:
        if s.name == name_or_id and s.enabled:
            return s
    raise KeyError(f"{n.bl_idname}: no enabled socket {name_or_id!r}")

def mix_color(nt, loc, blend='MIX', fac=0.5):
    m = node(nt, "ShaderNodeMix", loc, data_type='RGBA', blend_type=blend)
    sock(m, "Factor_Float", output=False).default_value = fac
    return m, sock(m, "A_Color", False), sock(m, "B_Color", False), sock(m, "Result_Color")

def emission_output(nt, color_socket, loc=(800, 0)):
    em = node(nt, "ShaderNodeEmission", (loc[0] - 200, loc[1]))
    out = node(nt, "ShaderNodeOutputMaterial", loc)
    link(nt, color_socket, em.inputs["Color"])
    link(nt, em.outputs["Emission"], out.inputs["Surface"])
    return out

# ---------------------------------------------------------------- 9.3 texel density
def texel_density(obj, tex_px=2048, face_filter=None):
    """Returns px/cm for the faces of obj (optionally only those where face_filter(face) is True)."""
    bm = bmesh.new(); bm.from_mesh(obj.data)
    bm.transform(obj.matrix_world)
    uv = bm.loops.layers.uv.active
    a3, auv = 0.0, 0.0
    for f in bm.faces:
        if face_filter and not face_filter(f):
            continue
        a3 += f.calc_area()
        pts = [l[uv].uv for l in f.loops]
        s = 0.0
        for i in range(len(pts)):
            x0, y0 = pts[i]; x1, y1 = pts[(i + 1) % len(pts)]
            s += x0 * y1 - x1 * y0
        auv += abs(s) * 0.5
    bm.free()
    if a3 == 0:
        return 0.0
    return math.sqrt(auv / a3) * tex_px / 100.0       # px per cm

# ---------------------------------------------------------------- 9.4 baking
def setup_cycles(samples=16, gpu=True):
    sc = bpy.context.scene
    sc.render.engine = 'CYCLES'
    sc.cycles.samples = samples
    if gpu:
        prefs = bpy.context.preferences.addons['cycles'].preferences
        for kind in ('OPTIX', 'CUDA', 'HIP', 'ONEAPI', 'METAL'):
            try:
                prefs.compute_device_type = kind
                prefs.get_devices()
                if any(d.type == kind for d in prefs.devices):
                    for d in prefs.devices:
                        d.use = (d.type == kind)
                    sc.cycles.device = 'GPU'
                    return kind
            except TypeError:
                continue
    sc.cycles.device = 'CPU'
    return 'CPU'

def new_image(name, size, data=True, float_buffer=True):
    old = bpy.data.images.get(name)
    if old:
        bpy.data.images.remove(old)
    w, h = (size, size) if isinstance(size, int) else size
    return bpy.data.images.new(name, w, h, alpha=True, float_buffer=float_buffer, is_data=data)

def set_bake_target(obj, img):
    """Put an (unconnected) image node in every material of obj and make it active."""
    for slot in obj.material_slots:
        nt = slot.material.node_tree
        n = nt.nodes.get("__bake_target") or nt.nodes.new("ShaderNodeTexImage")
        n.name = "__bake_target"; n.image = img; n.location = (-600, -600)
        nt.nodes.active = n

def bake(low, img, bake_type='NORMAL', high=None, samples=None, margin=16,
         extrusion=0.006, ray_dist=0.015, cage=None, normal_space='TANGENT'):
    sc = bpy.context.scene
    if samples is not None:
        sc.cycles.samples = samples
    set_bake_target(low, img)
    bpy.ops.object.select_all(action='DESELECT')
    if high:
        for h in (high if isinstance(high, (list, tuple)) else [high]):
            h.select_set(True)
    low.select_set(True)
    bpy.context.view_layer.objects.active = low
    kw = dict(type=bake_type, margin=margin, margin_type='EXTEND', use_clear=True,
              normal_space=normal_space, normal_r='POS_X', normal_g='POS_Y', normal_b='POS_Z')
    if high:
        kw.update(use_selected_to_active=True, cage_extrusion=extrusion, max_ray_distance=ray_dist)
        if cage:
            kw.update(use_cage=True, cage_object=cage.name)
    return bpy.ops.object.bake(**kw)

# ---------------------------------------------------------------- 9.5 image <-> numpy
def img_to_np(img):
    w, h = img.size
    a = np.empty(w * h * 4, np.float32)
    img.pixels.foreach_get(a)
    return a.reshape(h, w, 4)              # row 0 = BOTTOM of the image (V = 0)

def np_to_img(arr, img):
    arr = np.ascontiguousarray(arr, dtype=np.float32)
    if arr.ndim == 2:
        arr = np.dstack([arr, arr, arr, np.ones_like(arr)])
    elif arr.shape[2] == 3:
        arr = np.dstack([arr, np.ones(arr.shape[:2], np.float32)])
    img.pixels.foreach_set(arr.ravel())
    img.update()

def save_png16(img, path):
    img.filepath_raw = path
    img.file_format = 'PNG'
    img.save()                             # float image -> 16-bit PNG, raw values (tested in 5.3.1)

def downsample2(a):
    h, w = a.shape[:2]
    return a.reshape(h // 2, 2, w // 2, 2, -1).mean(axis=(1, 3))

def srgb_to_linear(c):
    c = np.clip(c, 0, 1)
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)

def linear_to_srgb(c):
    c = np.clip(c, 0, 1)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * np.power(c, 1 / 2.4) - 0.055)

def coverage(a):
    """Texels written by the bake (alpha 1). Bake margin also writes alpha; use a separate UV mask if needed."""
    return a[..., 3] > 0.5

# ---------------------------------------------------------------- 9.6 curvature / normals
def curvature_from_maps(pos, nrm_obj, valid, scale_m=0.01):
    """pos: (H,W,3) object-space metres, nrm_obj: (H,W,3) object-space unit normals (decoded -1..1).
    Returns signed curvature (+ convex, - concave) in 1/m * scale_m, zero across UV seams."""
    k = np.zeros(pos.shape[:2], np.float32)
    cnt = np.zeros_like(k)
    for axis in (0, 1):
        dp = np.roll(pos, -1, axis) - pos
        dn = np.roll(nrm_obj, -1, axis) - nrm_obj
        d2 = (dp * dp).sum(-1)
        ok = valid & np.roll(valid, -1, axis) & (d2 > 1e-12)
        med = np.median(np.sqrt(d2[ok])) if ok.any() else 0
        ok &= np.sqrt(d2) < med * 4          # reject jumps across seams
        kk = np.where(ok, (dn * dp).sum(-1) / np.maximum(d2, 1e-12), 0)
        k += kk; cnt += ok
    return np.where(cnt > 0, k / np.maximum(cnt, 1), 0) * scale_m

def height_to_normal(height, strength=1.0, wrap=True):
    """Tangent-space OpenGL (Y+) normal from a height field; row 0 = bottom (Blender convention)."""
    if wrap:
        dx = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) * 0.5
        dy = (np.roll(height, -1, 0) - np.roll(height, 1, 0)) * 0.5
    else:
        dy, dx = np.gradient(height)
    n = np.dstack([-dx * strength, -dy * strength, np.ones_like(height)])
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    return n * 0.5 + 0.5

def blur(a, radius_px):
    """Gaussian blur via FFT (wraps at the borders). Blur MASKS computed in 3D, not across UV seams."""
    if radius_px <= 0:
        return a
    h, w = a.shape[:2]
    fy = np.fft.fftfreq(h)[:, None]; fx = np.fft.fftfreq(w)[None, :]
    g = np.exp(-2 * (math.pi * radius_px) ** 2 * (fx * fx + fy * fy))
    if a.ndim == 2:
        return np.real(np.fft.ifft2(np.fft.fft2(a) * g)).astype(np.float32)
    return np.dstack([blur(a[..., c], radius_px) for c in range(a.shape[2])])

# ---------------------------------------------------------------- 9.7 3D masks from landmarks / strokes
def smooth01(x):
    x = np.clip(x, 0, 1)
    return x * x * (3 - 2 * x)

def sphere_mask(pos, center, radius, falloff):
    d = np.linalg.norm(pos - np.asarray(center, np.float32), axis=-1)
    return 1 - smooth01((d - radius) / max(falloff, 1e-6))

def capsule_mask(pos, a, b, radius, falloff):
    a = np.asarray(a, np.float32); b = np.asarray(b, np.float32)
    ab = b - a
    t = np.clip(((pos - a) @ ab) / max(ab @ ab, 1e-12), 0, 1)
    d = np.linalg.norm(pos - (a + t[..., None] * ab), axis=-1)
    return 1 - smooth01((d - radius) / max(falloff, 1e-6))

def apply_strokes(col, pos, strokes):
    """strokes: list of dicts {p:[x,y,z], r:0.01, f:0.01, color:[r,g,b] (linear), opacity:0.3, mode:'mix'|'mul'}"""
    for s in strokes:
        m = sphere_mask(pos, s["p"], s["r"], s.get("f", s["r"])) * s.get("opacity", 1.0)
        c = np.asarray(s["color"], np.float32)
        if s.get("mode", "mix") == "mul":
            col = col * (1 - m[..., None] + m[..., None] * c)
        else:
            col = col * (1 - m[..., None]) + c * m[..., None]
    return col

# ---------------------------------------------------------------- 9.8 chain tattoo around a wrist
def chain_tattoo(pos, wrist_a, wrist_b, band_center_t=0.5, link_len=0.013, link_w=0.006,
                 wire=0.0012, ring_radius=0.028, jitter=0.0008, seed=3):
    """Ink density (0..1) of a chain band around the segment wrist_a->wrist_b (object space, metres).
    Uses cylindrical coords: s = along the arm, theta = around it."""
    a = np.asarray(wrist_a, np.float32); b = np.asarray(wrist_b, np.float32)
    axis = (b - a) / np.linalg.norm(b - a)
    ref = np.array([0, 0, 1], np.float32) if abs(axis[2]) < 0.9 else np.array([1, 0, 0], np.float32)
    u = np.cross(axis, ref); u /= np.linalg.norm(u); v = np.cross(axis, u)
    rel = pos - (a + (b - a) * band_center_t)
    s = rel @ axis
    theta = np.arctan2(rel @ v, rel @ u)
    n_links = max(4, int(round(2 * math.pi * ring_radius / link_len)) // 2 * 2)   # even -> closed ring
    arc = (theta / (2 * math.pi) + 0.5) * n_links                                 # 0..n_links around
    s = s + 0.002 * np.sin(theta * 2 + 1.3)                                       # slight sag/spiral
    i = np.floor(arc); f = arc - i                                                # link index, 0..1 within
    rng = np.random.default_rng(seed)
    jit = rng.normal(0, jitter, n_links).astype(np.float32)
    s = s + jit[(i.astype(int)) % n_links]
    # local coords inside the link (x along chain, y across), metres
    x = (f - 0.5) * link_len * 1.15          # 15 % overlap so links interlock
    y = s
    odd = (i.astype(int) % 2) == 1
    hw = np.where(odd, wire * 0.9, link_w * 0.5)             # odd links seen edge-on: a bar
    hl = link_len * 0.5
    # stadium (rounded rectangle) ring distance field
    qx = np.maximum(np.abs(x) - (hl - hw), 0)
    d_out = np.sqrt(qx * qx + y * y) - hw                    # distance to stadium outline (>0 outside)
    ring = np.where(odd, -d_out, wire - np.abs(d_out))       # odd: filled bar, even: ring outline
    ink = smooth01(ring / (wire * 0.6) + 0.5)
    return np.where(np.abs(s) < link_w * 2, ink, 0).astype(np.float32)

# ---------------------------------------------------------------- 9.9 3D value noise in numpy
def _hash3(ix, iy, iz, seed):
    h = (ix * 73856093) ^ (iy * 19349663) ^ (iz * 83492791) ^ (seed * 2654435761)
    h = (h ^ (h >> 13)) * 1274126177
    return ((h ^ (h >> 16)) & 0xFFFFFF).astype(np.float32) / float(0xFFFFFF)

def value_noise3(p, seed=0):
    p = np.asarray(p, np.float64)
    i = np.floor(p).astype(np.int64); f = p - i
    w = f * f * (3 - 2 * f)
    out = 0
    for dx in (0, 1):
        for dy in (0, 1):
            for dz in (0, 1):
                h = _hash3(i[..., 0] + dx, i[..., 1] + dy, i[..., 2] + dz, seed)
                wx = w[..., 0] if dx else 1 - w[..., 0]
                wy = w[..., 1] if dy else 1 - w[..., 1]
                wz = w[..., 2] if dz else 1 - w[..., 2]
                out = out + h * wx * wy * wz
    return out.astype(np.float32)

def fbm3(pos, feature_size_m, octaves=4, gain=0.5, seed=0):
    total, amp, norm = 0, 1.0, 0
    p = pos / feature_size_m
    for o in range(octaves):
        total = total + amp * value_noise3(p * (2 ** o), seed + o)
        norm += amp; amp *= gain
    return total / norm                    # ~0..1, mean 0.5

# ---------------------------------------------------------------- 9.10 gradient maps
def gradient_map(gray, stops):
    """stops: list of (t, (r,g,b) linear). Returns (H,W,3)."""
    t = np.array([s[0] for s in stops], np.float32)
    cols = np.array([s[1] for s in stops], np.float32)
    return np.dstack([np.interp(gray, t, cols[:, c]) for c in range(3)]).astype(np.float32)

# ---------------------------------------------------------------- 9.11 pre-integrated skin LUT
SKIN_GAUSS = [  # variance mm^2, (R, G, B) weights - d'Eon & Luebke, GPU Gems 3 ch.14
    (0.0064, (0.233, 0.455, 0.649)), (0.0484, (0.100, 0.336, 0.344)), (0.187, (0.118, 0.198, 0.0)),
    (0.567, (0.113, 0.007, 0.007)), (1.99, (0.358, 0.004, 0.0)), (7.41, (0.078, 0.0, 0.0))]

def preintegrated_lut(size=128, max_curv=1.0, steps=256):
    """u: NoL*0.5+0.5, v: curvature in 1/mm scaled 0..max_curv (radius = 1/curv mm). Returns (size,size,3)."""
    x = np.linspace(-math.pi, math.pi, steps)
    lut = np.zeros((size, size, 3), np.float32)
    for j in range(size):
        curv = max((j + 0.5) / size * max_curv, 1e-3)
        r = 1.0 / curv                                             # mm
        d = 2 * r * np.abs(np.sin(x / 2))                          # distance on the ring
        R = np.zeros((steps, 3))
        for var, w in SKIN_GAUSS:
            R += np.exp(-d[:, None] ** 2 / (2 * var)) / (2 * math.pi * var) * np.array(w)
        for i in range(size):
            theta = math.acos((i + 0.5) / size * 2 - 1)
            lit = np.clip(np.cos(theta + x), 0, None)[:, None]
            lut[j, i] = (lit * R).sum(0) / R.sum(0)
    return lut                                                     # linear; store as RGBA16F

# ---------------------------------------------------------------- 9.12 box-projected decal
def project_decal(col, pos, nrm, decal_rgba, center, x_axis, y_axis, size_xy, depth=0.01, min_facing=0.3):
    """decal_rgba: (h,w,4) linear, straight alpha. Axes: unit vectors in object space (decal plane)."""
    c = np.asarray(center, np.float32); ex = np.asarray(x_axis, np.float32); ey = np.asarray(y_axis, np.float32)
    ez = np.cross(ex, ey)
    rel = pos - c
    lx = rel @ ex / size_xy[0] + 0.5; ly = rel @ ey / size_xy[1] + 0.5; lz = rel @ ez
    inside = (lx >= 0) & (lx < 1) & (ly >= 0) & (ly < 1) & (np.abs(lz) < depth) & ((nrm @ ez) > min_facing)
    dh, dw = decal_rgba.shape[:2]
    px = np.clip((lx * dw).astype(int), 0, dw - 1); py = np.clip((ly * dh).astype(int), 0, dh - 1)
    samp = decal_rgba[py, px]
    a = np.where(inside, samp[..., 3], 0)[..., None]
    return col * (1 - a) + samp[..., :3] * a
```

Notes on the library:
- `curvature_from_maps` returns raw values with outliers at mesh borders; normalise before use, e.g.
  `k = np.clip(k / np.percentile(np.abs(k[valid]), 98), -1, 1)`, then `convex = max(k, 0)`,
  `concave = max(-k, 0)`, and blur 1-3 px. Run it at bake resolution (4096) and downsample after.
- `blur` wraps around the image borders and crosses UV seams; use it on masks that are already
  smooth in 3D, or to soften by 1-2 px only. Big soft falloffs belong in the 3D mask functions.
- `value_noise3` is a simple hashed value noise - fine for mottling and masks. For high-quality
  fine detail, build the noise as Blender nodes and bake EMIT (9.13), which also gives you the exact
  preview in the viewport.

### 9.13 Procedural layer built as nodes, then baked (Blender does the noise)

Example: the freckle mask on the high-poly (or on the low-poly itself), baked with EMIT:

```python
import texlib as T
mat, nt = T.new_material("bake_freckles")
tc  = T.node(nt, "ShaderNodeTexCoord", (-900, 0))
vor = T.node(nt, "ShaderNodeTexVoronoi", (-650, 0), feature='F1', distance='EUCLIDEAN')
vor.inputs["Scale"].default_value = 330.0          # object space in metres: 1/330 m = ~3 mm cells
vor.inputs["Randomness"].default_value = 1.0
T.link(nt, T.sock(tc, "Object"), vor.inputs["Vector"])
sep = T.node(nt, "ShaderNodeSeparateColor", (-450, 100))
T.link(nt, T.sock(vor, "Color"), sep.inputs["Color"])           # per-cell random value
keep = T.node(nt, "ShaderNodeMath", (-250, 100), operation='GREATER_THAN')
T.link(nt, sep.outputs["Red"], keep.inputs[0]); keep.inputs[1].default_value = 0.8   # keep 20 % of cells
dot = T.node(nt, "ShaderNodeMapRange", (-250, -100))
T.link(nt, T.sock(vor, "Distance"), dot.inputs["Value"])
dot.inputs["From Min"].default_value = 0.15; dot.inputs["From Max"].default_value = 0.45
dot.inputs["To Min"].default_value = 1.0;   dot.inputs["To Max"].default_value = 0.0
cl  = T.node(nt, "ShaderNodeTexNoise", (-450, -300))           # clusters, ~4 cm
cl.inputs["Scale"].default_value = 25.0
T.link(nt, T.sock(tc, "Object"), cl.inputs["Vector"])
m1 = T.node(nt, "ShaderNodeMath", (-50, 0), operation='MULTIPLY')
T.link(nt, keep.outputs[0], m1.inputs[0]); T.link(nt, dot.outputs["Result"], m1.inputs[1])
m2 = T.node(nt, "ShaderNodeMath", (150, 0), operation='MULTIPLY')
T.link(nt, m1.outputs[0], m2.inputs[0]); T.link(nt, T.sock(cl, "Fac"), m2.inputs[1])
T.emission_output(nt, m2.outputs[0], (600, 0))
# assign to the object whose surface is evaluated (the high-poly in selected-to-active), then:
# img = T.new_image("freckle_mask", 4096); T.bake(low, img, 'EMIT', high=high, samples=4)
```

Same pattern for every procedural mask: veins (Noise `noise_type='RIDGED_MULTIFRACTAL'`), knit
(Gabor/Wave + Math), pores (Voronoi `feature='SMOOTH_F1'` -> Bump node -> Principled Normal, then
bake `NORMAL` on the same mesh to turn the bump into a tangent normal map).

### 9.14 Full head pipeline (outline of the production script)

```python
# scripts/texture_head.py  -  blender -b scene.blend --python scripts/texture_head.py -- --res 2048
import sys, json, numpy as np, bpy
import texlib as T
RES, BAKE = 2048, 4096
low, high = bpy.data.objects["Jack_head_low"], bpy.data.objects["Jack_head_high"]
T.setup_cycles(samples=8, gpu=True)

# 1. authoring bakes at 2x (high carries a temporary emission material per pass)
pos  = bake_emit(high, "Object coords")               # helper that swaps high's material, calls T.bake(..., 'EMIT')
nob  = bake_normal(space='OBJECT')
ntan = bake_normal(space='TANGENT')                    # SHIP
ao   = bake_emit(high, "AO 0.10 m", samples=256)       # SHIP (mask R)
cav  = bake_emit(high, "AO 0.006 m", samples=128)
thin = 1 - bake_emit(high, "AO inside 0.05 m", samples=256)   # SHIP (colour A)
valid = coverage

# 2. downsample everything to RES (antialiasing)
# 3. derived maps
k = T.curvature_from_maps(pos, nob, valid); k = np.clip(k / np.percentile(abs(k[valid]), 98), -1, 1)
L = json.load(open("Jack_landmarks.json"))            # object-space points, metres
zones = dict(upper=..., middle=..., lower=..., beard=..., sockets=...)   # T.sphere_mask/capsule_mask + T.blur
# 4. base colour stack (section 3.4), linear
col = base_tone * zone_tints * (1 + 0.03*(T.fbm3(pos, 0.04)-0.5)) ...
col = T.apply_strokes(col, pos, json.load(open("Jack_strokes.json")))
for wrist in ("L", "R"):
    ink = T.chain_tattoo(pos, L[f"wrist_{wrist}_a"], L[f"wrist_{wrist}_b"])
    col = col * (1 - 0.8*ink[..., None]) + INK * 0.8 * ink[..., None]
# 5. roughness (3.5), cavity, detail mask
# 6. write + pack:   colour.rgb = linear_to_srgb(col), colour.a = thin
#                    mask = (ao, rough, cavity, detailMask)
# 7. save 16-bit PNGs -> texconv to BC7/BC5 DDS (8.5)
```

Keep each "layer" a separate function with its parameters in a JSON file (`jack_skin.json`: base
tone, zone tints, amplitudes). Re-running the script regenerates everything; tuning = editing numbers.

### 9.15 Texture painting from code (when procedural is not enough)

- **Strokes in 3D** (preferred): `apply_strokes` with spheres; `capsule_mask` for lines (a scar = a
  chain of capsules). Because it uses the position map, strokes cross UV seams cleanly.
- **Strokes in UV space:** rasterise directly into the numpy array (for things that are naturally 2D
  in UV, like a label on a flat strip). Pixel (x, y) <-> UV (x/W, y/H) with y from the bottom.
- **Decals / stencils:** `project_decal` box-projects a small RGBA image (our own painting or a
  procedural image) along a direction - like Substance's projection tool. Use it for chain tattoo
  variants drawn by hand, a stain, a label, a scar.
- **Blender's own paint operators** can also be scripted (`bpy.ops.paint.image_paint`,
  `bpy.ops.paint.project_image`, `bpy.ops.paint.add_texture_paint_slot`), but they need a UI
  context and are fragile in background mode. Use them only through the MCP (live Blender) for
  quick manual touch-ups, and prefer the numpy route for anything repeatable.
- **From 3D mesh attributes:** paint values on vertices (`mesh.color_attributes` or a float
  attribute set from code, e.g. "friction"), then bake EMIT with an Attribute node
  (`ShaderNodeAttribute.attribute_name`) to transfer to texture. Good for large soft zones.

### 9.16 Preview materials in Blender (look-dev only; the game uses our HLSL)

- Skin preview: Principled `Base Color` (image), `Roughness` (image, Non-Color), `Normal` via Normal
  Map node, `Subsurface Weight` 1.0, `Subsurface Radius` (1.0, 0.35, 0.2), `Subsurface Scale` 0.003-0.008
  (metres), `Specular IOR Level` 0.5 (F0 ~ 0.04; use ~0.35 for 0.028), `Coat Weight` 0.0-0.1 for oily
  zones via mask.
- Cloth preview: `Sheen Weight` 0.5-1.0, `Sheen Roughness` 0.3-0.5, `Sheen Tint` lighter base.
- Hair preview: Principled Hair BSDF (`ShaderNodeBsdfHairPrincipled`: `Melanin`, `Melanin Redness`,
  `Roughness`, `Radial Roughness`, `Coat`, `Random Color`, `Random Roughness`) for strand renders that
  feed the card atlas.
- Remember: Cycles/EEVEE previews are a sanity check. **Final sign-off is in our D3D11 renderer in
  game**, because our shader differs from Principled.

---------------------------------------------------------------------------------------------------

## 10. Quality checklist and top amateur mistakes

### 10.1 Top mistakes (and the fix)

| # | Mistake | Why it looks "CG basic" | Fix |
|---|---|---|---|
| 1 | Uniform roughness | plastic/wax; highlights the same everywhere | zone roughness + cavity + 1-3 cm noise (3.5, 4.x) |
| 2 | Flat albedo | lifeless, mannequin | layered zones and mottling, many small amplitudes (3.4) |
| 3 | Too-saturated skin (orange/pink) | sunburn, toy | HSV S 0.25-0.40 average, check numbers |
| 4 | Directional light baked into albedo | wrong under game lights | only AO/cavity/gentle top-down in albedo (6.3) |
| 5 | No AO in creases / AO on direct light | floating parts, or dirty flat look | AO on ambient only, multi-bounce, micro-shadow (7.8) |
| 6 | Grey AO in skin albedo | dead, dirty skin | red-tinted, low-strength AO (3.4 step 9) |
| 7 | Normal map seams | visible lines | synced MikkTSpace, triangulate before bake, padding, tangent `w` (2.2) |
| 8 | Wrong green channel | dents read as bumps | one convention (OpenGL Y+), documented |
| 9 | sRGB data textures | roughness/normal wrong | Non-Color in Blender, `_UNORM` (not `_SRGB`) for data |
| 10 | Pure white sclera/teeth, black hair/pupils/black cloth at 0.0 | cartoonish, no detail | sclera ~0.6-0.7 linear, teeth ivory, black cloth 0.02-0.03 |
| 11 | Mirrored face | uncanny symmetry | unique face UVs, asymmetric strokes |
| 12 | Same dirt everywhere | dirty filter | cause-based masks (4.5), 2-3 frequencies |
| 13 | Noise at the wrong scale | "procedural noise" look | every noise has a real-world size in cm/mm |
| 14 | Detail patterns at different scales on different islands | sleeves don't match | consistent texel density on cloth (1.3) |
| 15 | Missing scalp hair colour | scalp shows through | paint hair colour on scalp (5.1) |
| 16 | Eyes without occlusion/catchlight | stuck-on, dead eyes | eye-occlusion shell, wet layer, catchlight (5.2, 7.9) |
| 17 | Bright back teeth / mouth interior | dentures | mouth darkening gradient (5.3) |
| 18 | Character not fogged / tone mapped like the game | pasted-on sticker | match fog + tone map, compare to NPCs (7.12) |
| 19 | Sparkling highlights at distance | shimmer | specular AA + Toksvig roughness mips (7.4) |
| 20 | Alpha-tested hair vanishing at distance | balding LODs | coverage-preserving alpha mips (5.1) |

### 10.2 Checklist before calling a texture set done

UVs
- [ ] No overlaps (`select_overlap`) except documented mirrors; stretch < 5 % face/hands, < 10 % rest.
- [ ] Seams hidden (back of head, under arms, inseams); none across lips, eyelids, nose, the tattoo band.
- [ ] Texel density recorded: face ~45-50 px/cm, head/hands ~32-37, clothes ~14 (at 2048 sets).
- [ ] Padding >= 16 px at 2048; islands straight; cloth islands same scale and grain along V.

Bakes
- [ ] Low triangulated before bake and exported identically; tangents exported with sign.
- [ ] No ray misses, no skew on buttons, no intersections; checked under a raking light.
- [ ] Baked at 2x and downsampled; stored 16-bit; data maps Non-Color.

Skin
- [ ] Average skin colour in range (3.2) and saturation 0.25-0.40.
- [ ] Face thirds visible when squinting; ears/nose redder; beard shadow present (men).
- [ ] Roughness map shows T-zone, lips, eyelids; pores break up highlights (detail map + cavity).
- [ ] Hands: knuckles, nails, veins; chain tattoos soft-edged, blue-black, skin showing through.
- [ ] Asymmetry: at least 5 deliberate asymmetric details.

Cloth / leather
- [ ] Knit sheen visible at grazing angles; ribs straight; stitch scale ~2.4 st/cm.
- [ ] Wear at elbows, cuffs, knees, seat, toe caps; dirt follows gravity and crevices.
- [ ] Black/dark materials not at 0.0; leather has roughness variation (polish vs creases).

Hair / eyes / teeth
- [ ] Hair: root-to-tip variation, two highlights, scalp painted, no holes at distance.
- [ ] Eyes: limbal ring, wet catchlight, eye-occlusion shadow, sclera not white.
- [ ] Teeth ivory, mouth interior darkens.

Engine
- [ ] Correct formats: BC7_SRGB colour, BC5 normal, BC7 linear masks; full mip chains.
- [ ] Shader: AO only on ambient; spec occlusion; specular AA; tangent `w` used.
- [ ] In game, next to a splicer, in 3 lighting situations (dark corridor, warm lamp, teal water light):
      value, saturation and specular match the world; fog and tone map applied; Jack readable.
- [ ] "Grey world" test passes (forms read with 0.18 grey textures).
- [ ] Every external source (CC0 textures, tools) listed in `docs/licenses.md` with URL and licence.

### 10.3 Review method (how to judge your own work)

1. Look at each map **alone** (base colour, roughness, normal, AO) at 100 % and at 25 %. Each should
   be readable and logical by itself: a roughness map should look like a "map of oiliness and wear".
2. Compare side by side with a real photo reference of the same material (taken or CC0) under
   similar light; compare values with an eyedropper, not by eye.
3. Rotate a light around the head in our renderer; watch the terminator (skin must stay soft and
   reddish, not sharp/grey) and the highlights (broken up by pores, strongest on nose/forehead).
4. Check at gameplay distance (2-15 m) and in motion - most fine detail disappears; big forms, values
   and the silhouette must carry the character.
5. One change at a time, re-render the same views, keep before/after images in the asset's folder.

---------------------------------------------------------------------------------------------------

## Appendix A - quick reference numbers

| Item | Value |
|---|---|
| Skin F0 / IOR | 0.028 / 1.4 |
| Dielectric default F0 | 0.04 |
| Cornea F0 / IOR | 0.025 / 1.376 |
| Enamel F0 | ~0.05 |
| Skin roughness | 0.45-0.55 (T-zone 0.35-0.45, lips 0.3-0.45, cheeks 0.5-0.58) |
| Wool roughness / sheen roughness | 0.8-0.95 / 0.35-0.55 |
| Leather roughness | polished 0.2-0.35, creased 0.45-0.6, scuffed 0.75 |
| Black cloth albedo | 0.02-0.03 linear |
| Light skin albedo luminance | 0.32-0.42 linear |
| Sclera albedo | sRGB ~ (200-220, 195-210, 185-200) |
| Knit gauge | ~2.4 st/cm x 3.2 rows/cm (sturdy sweater) |
| Pupil in dim light | 5-7 mm |
| Bake padding | 16 px @ 2048 |
| Bake cage (face) | extrusion 4-8 mm, ray 10-15 mm |
| AO bake distances | whole body 0.1 m, cavity 3-10 mm, thickness (inside) 0.02-0.1 m |
| Texel density | face ~45-50, head/hands ~32-37, clothes ~14 px/cm |
| 2048 BC7 with mips | 5.33 MiB |

## Appendix B - sources (cite, do not copy)

Theory and baking
- Marmoset, Basic Theory of PBR: https://marmoset.co/posts/basic-theory-of-physically-based-rendering/
- Marmoset, Toolbag Baking Tutorial: https://marmoset.co/posts/toolbag-baking-tutorial/
- Polycount wiki: http://wiki.polycount.com/wiki/Normal_map , http://wiki.polycount.com/wiki/Texture_Baking , http://wiki.polycount.com/wiki/Texel_density
- MikkTSpace: http://www.mikktspace.com/
- Adobe Substance Painter skew correction: https://experienceleague.adobe.com/en/docs/substance-3d-painter/using/baking/skew-correction
- Adobe, The PBR Guide: https://www.adobe.com/learn/substance-3d-designer/web/the-pbr-guide-part-1
- Blender manual, Render Baking: https://docs.blender.org/manual/en/latest/render/cycles/baking.html
- Blender Python API: https://docs.blender.org/api/current/

Shading
- Filament: https://google.github.io/filament/Filament.html
- Karis 2013, Real Shading in UE4: https://blog.selfshadow.com/publications/s2013-shading-course/karis/s2013_pbs_epic_notes_v2.pdf
- Karis 2014, PBS on Mobile: https://www.unrealengine.com/en-US/blog/physically-based-shading-on-mobile
- Lagarde & de Rousiers 2014, Moving Frostbite to PBR: https://seblagarde.files.wordpress.com/2015/07/course_notes_moving_frostbite_to_pbr_v32.pdf
- Burley 2012, Disney BRDF: https://media.disneyanimation.com/uploads/production/publication_asset/48/asset/s2012_pbs_disney_brdf_notes_v3.pdf
- Barre-Brisebois & Hill, Blending in Detail (RNM): https://blog.selfshadow.com/publications/blending-in-detail/
- Narkowicz, ACES filmic curve: https://knarkowicz.wordpress.com/2016/01/06/aces-filmic-tone-mapping-curve/

Skin
- Penner, Pre-Integrated Skin Shading (SIGGRAPH 2011 Advances): https://www.slideshare.net/slideshow/penner-preintegrated-skin-rendering-siggraph-2011-advances-in-realtime-rendering-course/13966747 (also GPU Pro 2, Penner & Borshukov)
- Notes on Penner's LUT integration bug: https://jonmoore.squarespace.com/blog/2014/4/19/notes-on-skin-shading.html
- d'Eon & Luebke, GPU Gems 3 ch. 14: https://developer.nvidia.com/gpugems/GPUGems3/gpugems3_ch14.html
- Jimenez et al. 2015, Separable SSS: https://graphics.unizar.es/papers/Separable-Subsurface-Scattering.pdf ; Activision expanded report: https://www.activision.com/cdn/research/Separable_Subsurface_Scattering_Expanded_Technical_Report_NEW.pdf
- Jimenez, Next-Generation Character Rendering (GDC 2013): http://www.iryoku.com/stare-into-the-future
- Epic, Subsurface Profile: https://dev.epicgames.com/documentation/unreal-engine/subsurface-profile-shading-model-in-unreal-engine ; Creating Human Skin: https://dev.epicgames.com/documentation/unreal-engine/creating-human-skin-in-unreal-engine
- Naughty Dog, Character Shading of Uncharted 4: https://history.siggraph.org/wp-content/uploads/2022/06/2016-Realtime-Live-Jiang_-Character-Shading-Of-Uncharted-4.pdf ; Technical Art of Uncharted 4: https://advances.realtimerendering.com/other/2016/naughty_dog/index.html

Cloth, hair
- Estevez & Kulla 2017, sheen: https://blog.selfshadow.com/publications/s2017-shading-course/imageworks/s2017_pbs_imageworks_sheen.pdf
- Neubelt & Pettineo 2013, The Order: 1886: https://blog.selfshadow.com/publications/s2013-shading-course/rad/s2013_pbs_rad_notes.pdf
- Karis 2016, Physically Based Hair Shading in Unreal: https://blog.selfshadow.com/publications/s2016-shading-course/karis/s2016_pbs_epic_hair.pdf
- Scheuermann 2004, Hair Rendering and Shading: https://web.engr.oregonstate.edu/~mjb/cs519/Projects/Papers/HairRendering.pdf
- Castano, Computing Alpha Mipmaps: http://the-witness.net/news/2010/09/computing-alpha-mipmaps/

Art direction
- 80.lv, Asset & Material Production in Dishonored 2: https://80.lv/articles/asset-material-production-in-dishonored-2/
- 80.lv, The Wall Materials of Dishonored 2: https://80.lv/articles/the-wall-materials-of-dishonored-2
- Game Informer, Dishonored 2 art direction: https://gameinformer.com/b/features/archive/2016/05/23/oppression-opulence-and-decay-inside-dishonored-2s-bold-art-direction
- GamesRadar, BioShock post-mortem interview: https://www.gamesradar.com/bioshock-post-mortem-interview/3
- Gurney Journey (portrait colour zones): https://gurneyjourney.blogspot.com/
- Grant Abbitt (Blender UV and texture painting tutorials): YouTube channel "Grant Abbitt (Gabbitt)"

Tools and assets (licences)
- DirectXTex / texconv (MIT): https://github.com/microsoft/DirectXTex
- AMD Compressonator (MIT): https://github.com/GPUOpen-Tools/compressonator
- Poly Haven (CC0): https://polyhaven.com/license ; ambientCG (CC0): https://docs.ambientcg.com/license/
