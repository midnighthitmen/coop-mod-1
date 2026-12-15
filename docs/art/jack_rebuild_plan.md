# Jack rebuild plan (v2 model)

Decisions by the user (2026-12-12):
- **Sweater: cream / oatmeal cable-knit Aran roll-neck** (the official look; replaces the dark sweater).
- **Face: BioShock 1 Jack** - broad square jaw, thick dark brows, brown eyes, short dark-brown side-parted hair.
  Our own face (no copying the photo, the Burial at Sea model, or any real person's likeness).

Handbooks this plan follows:
- `jack_reference.md` - what Jack looks like (master reference; images in research/jack_refs, never published)
- `01_art_fundamentals.md` - proportions, face, folds, value/colour, review tests
- `02_modelling_sculpting.md` - topology templates, script "brushes", cloth, hair cards, eyes
- `03_texturing_shading.md` - baking, 3D masks, skin/wool/leather, HLSL shading, budgets
- `04_rigging_animation.md` - one continuous mesh, joint weights, twist/helper bones, foot IK, posture layer

Rule for every stage: save a new numbered .blend; render the fixed comparison sheet (front / side / 3/4,
grey clay + one-light + textured) next to the references; run the silhouette, squint, flip, greyscale and
automated checks; change one thing at a time; show the sheet before moving on.

## Stages

1. **Proportion guide + reference boards** - 1.88 m, 7.5 heads, landmark table as data; reference image planes;
   comparison-sheet renderer and automated checks (landmarks, symmetry, joint loops).
2. **Base body as ONE continuous mesh** - ring-based limbs/torso (3-5 loops at elbows and knees, proper shoulder
   and hip topology), hands with real fingers, fitted to the landmarks. Grey-clay review.
3. **Head** - hand-designed face topology template (eye/mouth/nasolabial loops), fitted to the BS1 face
   description; planes before detail; eyes in layers (sclera, sunken iris, cornea, tear line, shadow shell);
   ears; deliberate small asymmetry. Grey-clay review at large size.
4. **Clothes** - Aran sweater (panels, roll-neck folded 6-8 cm, ribbed hem, turned-back ribbed cuffs so the
   tattoo shows) and charcoal flat-front trousers with a crease, via Cloth modifier (sewing, pins, shrink on
   ribbing) + Solidify; two-tone wingtip shoes (hard-surface). Fold review.
5. **Hair** - painted scalp + close base shell + layered cards, short back and sides, longer combed-back top
   with a slight lift, darker roots, pomade sheen.
6. **Detail and textures** - bake position/normal/AO/curvature; 3D masks in numpy; skin colour zones, mottling,
   roughness map, pores as a tiling detail map; cable-knit + stitch detail; our own chain-tattoo design on a
   seamless wrist island; light grime by cause. 2048 sets, budget ~40 MiB.
7. **Rig and weights** - our 52 bones with checked rest directions (within 3-5 deg of the splicer's), per-joint
   weight profiles, computed twist/helper bones, range-of-motion test poses + automated deformation checks.
8. **Renderer upgrades (body.cpp / render.cpp)** - normal + mask maps, skin wrap/pre-integrated lighting and
   two specular lobes, wool sheen, specular occlusion, match the game's fog and tone mapping; foot IK + pelvis
   height scaling; posture layer; support-hand IK for two-handed guns; corrective shapes later.
   - *Part 1 done (2026-12-13):* model file v3 + our own BC1/3/4/5 DDS encoder (tools/jack2/stage8.py,
     stage8_tex.py, dds.py -> assets/jack/), shader compiled at build time (src/jack.hlsl) with normal + mask maps,
     skin wrap diffuse / blurred red normal / two specular lobes / translucency, wool sheen, twill and leather
     specular, specular occlusion, hair shell + cards with strand highlights, eyes + glassy corneas; the 14 virtual
     bones solved in the mod (src/rigmath.h, checked against rig.py by tools/jackview); pelvis height scaled to our
     legs + two-bone foot IK on the stand-in's footprints; the stand-in's rest pose logged (coop/standin_rest.txt)
     for tools/jack2/rest_compare.py.
   - *Part 2 done (2026-12-13, before the in-game look):* the game's distance fog read where the player is (head
     volume, else zone: DistanceFogColor/Start/End, MaxFogContribution; logged on change) and applied in the
     shader; posture layer (2 deg back per spine bone in the rest frame, neck keeps its world turn so the aim
     holds, head +3 deg when not aiming; rigmath.h RigPosture); the look angle smoothed by a critically damped
     spring (60 ms); left hand on two-handed guns by two-bone IK to a point along the gun's barrel axis (the
     weapon axis nearest the aim), hand and fingers turned with the forearm, off while reloading / casting; a far
     model (flag 2 sections, ~45k triangles, no hair cards / corneas) drawn when the body is under ~260 px tall.
     All checked offline by tools/jackview (POSTURE, SUPPORT, far + fog pictures).
   - *Still waiting on the in-game look:* grip numbers per gun, posture strength, fog colour scale, rest
     directions from coop/standin_rest.txt (tools/jack2/rest_compare.py).
9. **In-game judging** - Jack next to a splicer in three lighting setups; fix; release.
   - *Done 2026-12-14 (v0.16.0):* judged in 1-Medical with !walkerstand next to a splicer stand-in (warm doorway,
     green light beam, dark corridor): lighting matches the room, depth/occlusion right, feet on the floor, far model
     and walking fine. Fixed: posture/head-lift/finger-curl angles were in the game's angle units (kToRad) instead
     of degrees, so they did nothing in game - now kDeg; splicers lean 47 deg forward when aiming -> the chest is
     straightened to at most 10 deg (spread over the 3 spine bones; clavicles keep their world turn so the aim holds,
     the neck follows the chest, the head keeps its look); skin under the clothes poked through the sweater at the
     shoulders -> stage8.py leaves out body skin covered by a garment (ray along the normal within 5 cm, kept 3 rings
     in from every garment edge: 26.7k triangles fewer); left-hand grip moved to 14 along / 5 up and the fingers
     close round the gun; the pistol is held two-handed too (left hand cupped under the right). Splicer rest
     skeleton (coop/standin_rest.txt) compared: the big differences are joint placement (hips, clavicles, neck
     length), not limb directions, and world-delta copying already cancels them - no rest offsets needed.
   - *Known:* the splicers' gun poses hold long guns far from the body, so the left hand reaches the gun under the
     receiver rather than the tommy gun's front grip; Jack's own animations would fix that (not planned).
   - *Done 2026-12-15 (v0.17.0):* Jack's own long-gun animations (src/gunanim.h): shouldered aim with breathing,
     fire kick, reload (stock out, gun tilted, magazine out, hip pouch, new one pushed in, back to the grip). The
     clips move the gun; both arms reach it by IK. Judged in game (1-Medical) with every long gun, from both sides,
     looking up/down, walking. *Known:* one clip set for all long guns (the shotgun and crossbow reload a
     magazine too); the right wrist bends a lot (~85 deg offline) because his pistol-style grip is held close to the
     shoulder.
