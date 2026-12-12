# 01 — Art fundamentals for script-built human characters

Handbook for the team that builds people (Jack from BioShock, the zombie streaming
avatar, and future heads/bodies) by driving Blender 5.3 from Python.

Our models are technically fine but look like "preschool drawings next to real
artwork": bland, generic, lifeless. This is almost never a technical problem. It is
an art problem: wrong proportions, no big-to-small form hierarchy, symmetric and
evenly-detailed surfaces, flat colour, dead eyes, no gesture. This handbook teaches
those skills from basics to expert level. Each section gives the rule and the reason,
then numbers, a procedure, and do/don't lists.

How to use it:
- Read sections 1-6 once, slowly, with a mirror and a phone camera next to you. Most
  of this is easier to learn on your own face than from text.
- Use section 7 (checklist + iteration loop) on **every** render you show anyone.
- Use section 8 to turn the rules into numbers and automated checks in our scripts.

Units: millimetres (mm) for faces, centimetres (cm) or mm for bodies. Blender scenes
are in metres, so 1 mm = 0.001 Blender units.

A note on the numbers. Body numbers come from the 2012 US Army survey (ANSUR II),
scaled to a 1.78 m man. Face numbers are typical adult-male values from facial
anthropometry (Farkas and later studies). Populations vary a lot: faces vary by
±10-15 % between people, and that variation is what makes someone look like
*somebody*. Treat the numbers as a **starting skeleton**. Then measure your actual
reference (section 6) and move away from the average on purpose.

---

## Contents

1. Human proportions
2. Head and face construction
3. Torso, arms, hands, legs as surface forms; clothing folds; knit sweaters
4. What makes a CG person look alive vs dead/generic; stylisation
5. Colour and value
6. Likeness and character design
7. Self-critique checklist and iteration method
8. Applying this in a script-driven Blender workflow
9. Sources and further study

---

## 1. Human proportions

### 1.1 The head as unit of measure

Artists measure the body in **head heights**: the vertical distance from the top of
the skull (vertex) to the bottom of the chin (menton). Why heads? Because you always
have one in the picture, and the head-to-body ratio carries most of the information
about age, heroism and stylisation.

- Real average adult man: about **7.5 heads** tall. On a 1.78 m man, 1 head is about
  **237 mm**.
- "Academic ideal" (Loomis, most figure-drawing courses): **8 heads**. It looks a bit
  more elegant and gives tidy landmarks on whole head lines. On a 1.78 m figure,
  1 head = 222.5 mm. In practice this means a *slightly smaller head* on the same
  body.
- "Heroic" (comic heroes, Loomis's heroic figure): 8.5-9 heads, plus wider shoulders
  and longer legs.
- Fashion: 9-10 heads, nearly all of the extra length in the legs.

The 8-head canon is slightly idealised. Most real people are closer to 7.5, and
different sources put the crotch, navel and nipples up to half a head apart
([Wikipedia – Body proportions](https://wikipedia.com/wiki/Body_proportion);
[Making Comics – standard proportions](https://makingcomics.com/2014/01/19/standard-proportions-human-body/)).
Golden-ratio claims about the navel are not supported by measurement (same
Wikipedia article; a body-scan study of Leonardo's Vitruvian proportions,
[PMC7284298](https://pmc.ncbi.nlm.nih.gov/articles/PMC7284298/)). Do not use phi.

**For Jack, start from 7.5-7.75 heads.** BioShock is stylised-*realist*. Its men are
ordinary, slightly heavy-boned 1950s-60s men, not superheroes.

### 1.2 Landmarks in head units (8-head canon, front view)

Counting from the top of the head down. Units are heads.

| Head line | Landmark (8-head canon) | What it really lines up with on a real 7.5-head man |
|---|---|---|
| 0 | Top of skull (vertex) | – |
| 0.5 | Eyes (the head is halved at the eyes) | Same on a real man; see 2.2 |
| 1 | Chin | Chin. The shoulder line (acromion) sits about 1/3 head below it |
| 2 | Nipples | Nipples sit ~2 heads down on real men too (about 1.95-2.05) |
| 3 | Navel; bottom of rib cage just above; elbows | Navel ~3; elbows at the waist/navel band |
| 3.5 | Iliac crest/hip bone "points" (ASIS) | Slightly lower, ~3.3-3.5 |
| 4 | Crotch (= half of body height); wrists | Real crotch ≈ 47 % of stature, i.e. a little **below** half |
| 4.5-4.75 | Fingertips (mid-thigh) | Fingertips at ~37 % of stature from the floor |
| 6 | Just below the knee (bottom of kneecap) | Knee centre ~28-29 % of stature from floor |
| 7 | Calf/shin middle | – |
| 8 | Soles | Soles |

Useful "rules of thumb" that hold on real people:
- Elbows hang at about the **navel/waist**. Wrists hang at about the **crotch**.
  Fingertips reach **mid-thigh**.
- With the arms out sideways, arm span ≈ **height** (real men: about 1.03 × height).
- The **pubic bone/crotch is close to the half-way point**: about half the height is
  torso + head and half is legs. Real men's legs are a touch *shorter* than half.
- Shoulder line: about **1/3 to 1/2 head below the chin**, not level with it. Amateur
  models often put the shoulders too high (a "no-neck" look) or too low (a "giraffe"
  look).

### 1.3 Real measurements for a 1.78 m adult man

The ANSUR II (2012) 50th-percentile man is 1755 mm tall. The table scales his values
by 1780/1755 = 1.014, so every number belongs to the *same* average body
([NCSU Ergonomics Center summary of ANSUR II, PDF](https://ergocenter.ncsu.edu/wp-content/uploads/sites/358/2026/02/01-Anthropometry-Summary-Tables.pdf);
original: Gordon et al. 2014, *2012 Anthropometric Survey of US Army Personnel*).
Rows marked † are not in that summary table. They are derived from the head-unit
canon and typical survey values, accurate to about ±2 cm. Check them against your
reference.

**Heights above the floor (standing, barefoot)**

| Landmark | mm | % of stature | Head units down from top (H = 237 mm) |
|---|---|---|---|
| Top of head | 1780 | 100 % | 0 |
| Eye (inner corner) | 1663 | 93.4 % | 0.49 |
| Chin (menton) † | ~1543 | 86.7 % | 1.0 |
| Neck/shoulder junction, 7th cervical vertebra (back of neck) † | ~1520 | 85 % | 1.1 |
| Shoulder (acromion, bony tip) | 1460 | 82.0 % | 1.35 |
| Nipples † | ~1300 | 73 % | 2.0 |
| Elbow (bottom of the bent elbow) | 1098 | 61.7 % | 2.9 |
| Navel † | ~1065 | 60 % | 3.0 |
| Hip (greater trochanter, the bony bump on the side of the hip) | 912 | 51.2 % | 3.65 |
| Crotch † | ~840 | 47 % | 3.95 |
| Wrist † | ~850 | 48 % | 3.9 |
| Knuckles (arm hanging) | 741 | 41.6 % | 4.4 |
| Fingertips (arm hanging) | 663 | 37.3 % | 4.7 |
| Knee (centre of kneecap) † | ~505 | 28.4 % | 5.4 |
| Widest point of the calf † | ~360 | 20 % | 6.0 |
| Ankle bone (outer malleolus) † | ~70 | 4 % | 7.2 |

**Widths, depths, lengths**

| Measurement | mm | In head heights (237) | Note |
|---|---|---|---|
| Shoulder width over the deltoid muscles (bideltoid) | 516 | 2.2 | The visible silhouette width |
| Shoulder width bone to bone (biacromial) | 421 | 1.8 | Where the shoulder joint/arm pivot sits |
| Hip width (seated survey value, standing is similar) | 349 | 1.5 | Male hips are narrower than shoulders by ~1.5× |
| Chest depth (front to back at nipples) | 257 | 1.1 | – |
| Abdominal depth | 255 | 1.08 | Grows quickly with age and weight |
| Head length (brow to back of skull) | 203 | 0.86 | Front-to-back depth of the head |
| Head breadth (side to side) | 156 | 0.66 | Head is ~3/4 as wide as it is deep |
| Head height (vertex to chin) † | ~230-240 | 1.0 | – |
| Upper arm (shoulder to elbow) | 368 | 1.55 | – |
| Elbow to fingertip | 487 | 2.05 | – |
| Hand length (wrist crease to middle fingertip) | 196 | 0.83 | About chin to hairline: a hand covers most of the face |
| Hand breadth (across the knuckles) | 88 | – | – |
| Foot length | 275 | 1.16 | Roughly the forearm length (elbow to wrist) |
| Foot breadth | 102 | – | – |
| Arm span (fingertip to fingertip) | 1838 | 7.75 | ≈ 1.03 × stature |
| Neck circumference † | ~390 | – | Front-view neck width ~120-130 mm |

How to remember the hand and foot: the **hand is about 3/4 of a head long**, and the
**foot is a little longer than a head**. Amateur CG very often makes hands too small,
which reads as weak or childlike. Stylised games often make them bigger on purpose
(see 4.7).

### 1.4 How proportions change with age, build and stylisation

**Age (head count for the whole figure):**

| Age | Heads tall | Notes |
|---|---|---|
| Newborn | ~4 | Crotch well below the half-way mark; huge cranium, tiny face |
| 1-2 yrs | ~4.5-5 | – |
| 5-6 yrs | ~5.5-6 | Legs lengthen fastest |
| 10 yrs | ~6.5-7 | – |
| 15 yrs | ~7 | Shoulders broaden, jaw and nose grow |
| Adult | 7.5-8 | – |
| Elderly | Lose 2-5 cm of height | Spine curves forward (kyphosis), head pushes forward, knees bend |

Face changes with age:
- Children's eyes sit *below* the halfway line of the head, because the cranium is
  big and the face small. The face drops and lengthens as the jaw, sinuses and nose
  grow.
- Adult men gain a heavier brow ridge, a squarer and wider jaw, and a bigger nose.
- Old age: the nose and ears keep lengthening (cartilage plus gravity). Fat pads drop,
  making the nasolabial fold, jowls and under-eye bags deeper. Upper lids droop.
  Lips thin. The temples hollow. The skin thins, so veins and bone landmarks show.
  The neck shows "turkey" bands (platysma) and a looser Adam's-apple area.

**Build (same height, different body type):**
- *Lean/muscular*: more visible bony landmarks and muscle separations, a V-shaped
  torso, a narrow waist, visible clavicles and sternocleidomastoids.
- *Heavy*: fat collects first at the belly, the love handles (above the iliac
  crest), under the chin and on the back of the neck. The silhouette becomes rounder,
  but **bony landmarks still show**: knuckles, kneecaps, elbows, the clavicle tips
  (often), the 7th cervical vertebra, and the forehead/brow. Never smooth these out.
- *Slight/thin*: narrower shoulders, more neck, more visible collarbones and wrist
  bones.

**Stylisation**: decide **which ratios you push and why** (see 4.7). Typical levers:
- Head size relative to the body.
- Hand and foot size.
- Shoulder-to-hip ratio.
- Leg length.
- Neck thickness.
- How much of the face sits below the eyes (jaw mass).

Choose 2-3 levers, push them consistently across the whole cast, and keep everything
else realistic. That is what "stylised realism" means.

### 1.5 Do / don't (proportions)

Do:
- Block the whole figure (or the whole head) with **primitive volumes** at correct
  proportions *before* modelling any detail.
- Check proportions **from front, side and back**, and from a low angle (a figure
  can look right in front view and be a cardboard cut-out from the side).
- Remember the side view. The ribcage tilts back, the pelvis tilts forward, the
  S-curve of the spine pushes the neck forward, and the calves sit *behind* the
  heel line.

Don't:
- Make the head too large because you modelled it first and alone. This is the most
  common amateur mistake when a head is later put on a body. Always place it on a
  1.78 m proportion guide.
- Make arms too short (fingertips should reach mid-thigh, not the hip).
- Make the neck a cylinder sitting on top of the shoulders. The neck enters the torso
  at an angle, sloping forward, and the trapezius makes a slope from neck to
  shoulder.

---

## 2. Head and face construction

### 2.1 Big structure first: Loomis ball and Asaro planes

**Loomis method** (Andrew Loomis, *Drawing the Head and Hands*, 1956):
1. The cranium is a **ball**.
2. **Slice a flat disc off each side** of the ball. This side plane is roughly
   2/3 of the ball's height. Its centre is roughly where the ear hole and the jaw
   hinge are.
3. Draw a **centre line** down the front and a **brow line** across the ball's
   equator.
4. Drop the face below the ball. Divide it into **three equal parts**: hairline to
   brow, brow to the bottom of the nose, nose bottom to chin.
5. The **jaw line** runs from the front of the side plane (just in front of the
   ear) down to the chin.

([Fine Art Tutorials – Loomis method](https://finearttutorials.com/guide/loomis-method/);
[Proko – How to draw the head from any angle](https://www.proko.com/course-lesson/how-to-draw-the-head-from-any-angle);
[Jeff Searle on the divided-ball method](https://jeffsearle.blogspot.co.za/2015/09/the-divided-ball-and-plane-method.html).)

Why this matters for 3D: it forces you to see the head as a **box-ish ball with flat
sides and a front**, not a sphere or an egg.
- The front of the face is relatively flat.
- The sides turn sharply at the temples, the cheekbones and the jaw corner.
- That turn (the **front-to-side plane change**) is the single most important
  thing for making a face look solid. Smooth "egg" heads look like dolls because the
  turn is missing.

**Asaro planes** (John Asaro's "planes of the head" model): the head simplified into
flat facets, each catching light as one tone. Key planes to learn:
- **Forehead**: a front plane plus two side planes that turn at the temporal
  ridge.
- **Brow ridge**: a horizontal shelf over the eyes. Below it, the **eye sockets**
  are angled down and inward.
- **Nose**: a wedge with a top (bridge), two sides and a bottom plane under the
  nose.
- **Cheek**: a front plane (under the eye) and a **side plane** starting at the
  cheekbone. The cheekbone is the corner between them.
- **Muzzle** (the mouth barrel): a half cylinder around the teeth, from the
  nasolabial fold to the corners of the mouth.
- **Chin**: a small front box, with side planes going back to the jaw.
- **Jaw**: the angle (gonial angle) is a corner. Below it, the underside of the jaw
  is a plane facing **down**.

([Portrait Artist Forum on the Asaro head](https://list.portraitartistforum.com/showthread.php?p=52567).)

**Exercise:** sculpt or model an Asaro-style planar head *without any curves* (flat
facets only). Light it with one key light. If each plane reads as a separate tone,
your structure is right. Then smooth it, but keep the plane changes. Professional
heads are "smoothed planes", not "detailed eggs".

### 2.2 Thirds, fifths and placement

**Vertical thirds** (front view):
1. Hairline (trichion) → brow (glabella/eyebrows).
2. Brow → bottom of the nose (subnasale).
3. Bottom of nose → chin (menton).

In real men the thirds are only roughly equal. The lower third is often a bit longer
than the middle one (bigger jaws). The forehead third varies most, because hairlines
recede. Farkas and others showed that the classical canons hold only for a minority
of real faces ([Turkish 1,050-face study, PubMed 10096619](https://pubmed.ncbi.nlm.nih.gov/10096619/);
[Saudi study, Head & Face Medicine 2015](https://head-face-med.biomedcentral.com/articles/10.1186/s13005-015-0064-y)).
**Use the canons to find errors, not as the target.**

**Lower third subdivided:** the mouth line (stomion, where the lips meet) sits about
**1/3 of the way from the nose bottom to the chin**. The lower lip's bottom edge sits
near the half-way point. The chin crease (mentolabial sulcus) sits between the lower
lip and the chin.

**Eyes on the half line:** with the head measured from vertex to chin, the eyes sit
near **half way**. Most beginners place them too high, which shrinks the cranium and
makes a "baby with a forehead cap" look.

**Horizontal fifths** (front view, at eye level): the head width at the eyes is about
five eye-widths:
side of head – eye – gap between the eyes (≈ one eye) – eye – side of head.

**Other alignments that hold reasonably well:**
- Inner eye corners → vertical lines down → the **outer edges of the nose wings**
  (in men the nose is often a bit wider than the gap between the eyes; in 92 % of
  the Afro-American men Farkas measured it was wider).
- Pupils (or the inner edge of the iris) → vertical lines down → the **mouth
  corners**.
- **Ear top ≈ brow line, ear bottom ≈ nose bottom** (side view). The ear tilts back
  roughly parallel to the jaw ramus/nose bridge (about 15-20° from vertical).
- Side view: the **ear hole sits just behind the half-way line** of the head's depth.
  The front of the ear sits about one ear-length behind the outer eye corner.
- Mouth width ≈ 1.5 × nose width (classical canon; real faces vary a lot).

### 2.3 Typical adult-male face measurements (mm)

These are typical adult values from facial anthropometry (Farkas's norms and later
studies). Use them to sanity-check models, not as a template. Expect about ±10 %
between real people.

| Measurement | Landmarks (anthropometry names) | Typical adult male |
|---|---|---|
| Head height | vertex – menton | 230-240 |
| Face height | nasion (bridge between eyes) – menton | 120-125 |
| Forehead height | hairline – nasion | 55-70 (depends on hairline) |
| Nose height | nasion – subnasale | 52-57 |
| Lower face | subnasale – menton | 68-75 |
| Upper lip height | subnasale – stomion | 20-24 |
| Lip-to-chin | stomion – menton | 45-52 |
| Face width at the cheekbones | zygion – zygion | 135-145 |
| Jaw width | gonion – gonion (jaw corners) | 100-110 |
| Head breadth | eurion – eurion | ~156 (ANSUR II) |
| Head length (front to back) | glabella – opisthocranion | ~203 (ANSUR II) |
| Pupil-to-pupil | – | 62-66 |
| Outer eye corners | exocanthion – exocanthion | 88-95 |
| Inner eye corners | endocanthion – endocanthion | 31-35 |
| Eye opening width | endocanthion – exocanthion | 30-34 |
| Eye opening height | upper lid margin – lower lid margin | 9-11 |
| Eyeball diameter | – | ~24 |
| Visible cornea/iris diameter | – | 11.5-12 |
| Cornea forward of the lateral orbital rim | Hertel exophthalmometry | ~16-17 (normal 12-21) |
| Nose width | alare – alare (wing to wing) | 34-38 |
| Nose tip projection | subnasale – pronasale | 18-22 |
| Mouth width | cheilion – cheilion | 50-55 |
| Upper red lip height (vermilion) | – | 7-9 |
| Lower red lip height | – | 9-11 |
| Philtrum width (top, under the nose) | – | 9-12 |
| Ear length | – | 62-66 |
| Ear width | – | 33-37 |
| Neck front width (front view, mid-neck) | – | 115-130 |

(Sources: intercanthal and eye-opening values from Farkas-citing comparative studies
in [PMC9029890](https://pmc.ncbi.nlm.nih.gov/articles/PMC9029890) and
[PMC8783922](https://pmc.ncbi.nlm.nih.gov/articles/PMC8783922). Globe protrusion
from [AAO EyeWiki – Exophthalmometry](https://eyewiki.aao.org/Exophthalmometry)
(adult male mean ~16.6 mm, males 1-1.5 mm above females). Head breadth and length
from ANSUR II via NCSU. The other values are typical published adult-male ranges.
For exact tables use L. G. Farkas, *Anthropometry of the Head and Face*, 1994.)

### 2.4 The eye: the part that makes or breaks a face

**Construction**
1. Start with a **sphere about 24 mm across**. Model the eye as a ball sitting in a
   socket, not as a shape painted on the face.
2. Add the **cornea**: a clear dome about 11.5-12 mm across that bulges about 2-3 mm
   beyond the eyeball's sphere. Its bulge pushes the eyelid outward as the eye looks
   around. This is why lids are not static.
3. Sink the **iris** slightly *behind* the cornea surface. The iris is nearly flat or
   very slightly cone-shaped; the pupil sits behind the clear cornea.
4. Wrap the **lids** around the ball like a thick skin. They follow the sphere: in
   top view the lid opening is curved (the outer corner is set *back* much further
   than the inner corner, by about 10-15 mm in depth). Front-view-only modelling
   flattens this, giving the "pasted-on sticker eyes" look.

**Lids**
- **Thickness:** the lid margin is a real ledge about 2 mm thick. It has a top plane
  on the lower lid and an underside plane on the upper lid. When these planes are
  modelled, light catches the lower lid's top plane and the upper lid casts a shadow
  on the eye ([Proko – eye anatomy and structure](https://www.proko.com/how-to-draw-eyes-structure/)).
  Lids also protrude slightly beyond the cornea in side view
  ([Wacom – how to draw eyes](https://wacom.com/en-ca/discover/draw/how-to-draw-eyes)).
- **Upper lid shape:** its highest point is **toward the inner (nose) side** of the
  centre. It covers the top 1-2 mm of the iris at rest. The lower lid's lowest point
  is toward the **outer** side, and it touches or just meets the bottom of the iris.
  This diagonal offset (high-inner on top, low-outer below) is what makes eyes look
  human. Symmetrical almond shapes look cartoonish.
- **Upper lid tarsal plate:** a stiff plate 10-12 mm tall inside the upper lid; the
  lower lid's is about 4 mm tall
  ([StatPearls – eyelid anatomy](https://www.ncbi.nlm.nih.gov/books/NBK482304/)).
  This is why the upper lid moves as a fairly rigid curved shell.
- **Lid crease:** the fold above the upper lid, about 6-10 mm above the lash line in
  people of European descent, lower or absent in many East Asian eyes. Above it, the
  skin under the brow (the fold) overhangs. In older men this overhang often hides
  part of the lid.
- **Lower lid:** a soft bulge (the orbicularis band), then the tear-trough groove
  running diagonally down and out, then the cheek.
- **Lashes:** the upper lashes curl up and out and are longer and denser. The lower
  lashes are short and sparse. Both grow from the **front edge** of the lid margin;
  the back edge touches the eyeball.

**Corners**
- **Inner corner:** a small pink fleshy bump, the **caruncle** (about 4-5 mm), plus a
  thin crescent fold beside it (the plica semilunaris). A missing caruncle is an
  instant "CG eye" tell.
- **Outer corner:** the upper lid **overlaps** the lower lid at the outer corner.
  The corner itself is tucked back, not pointed.

**Wetness and contact**
- **Tear line (meniscus):** a thin wet strip, a fraction of a mm thick, along the lower
  lid where it meets the eyeball. It gives a sharp specular line that "glues" the eye
  to the lids. A procedural meniscus has even been patented, which shows how much
  studios care about it
  ([US9269185B2](https://patents.google.com/patent/US9269185)).
- **Eye occlusion:** a soft shadow from the lids and lashes onto the eyeball, darkest
  under the upper lid and in the corners. Real-time character systems implement this
  as a separate "eye occlusion" shell and a separate "tear line" mesh
  ([Reallusion CC – tear line shader docs](https://manual.reallusion.com/Character-Creator-4/Content/ENU/4.0/15_Digital_Human_Shader/Eyes/Digital-Human-Tearline-Shader.htm)).
  For us in Blender: either a thin transparent shell mesh with a darkening material,
  or baked ambient occlusion into the sclera texture.
- **Sclera is not white.** It is slightly yellowish-grey-pink, redder toward the
  corners, with small veins. Shaded as a sphere it is clearly darker on its turning
  edges. Painting it pure white is a classic mistake that makes eyes flat and
  scary ([Proko](https://www.proko.com/how-to-draw-eyes-structure/)).

**Do / don't (eyes)**

| Do | Don't |
|---|---|
| Eyeball sphere ~24 mm; cornea bulge; lids wrap the sphere | A flat iris texture on a sphere with no cornea |
| Model the lid thickness (both planes) | Lids as a knife-thin edge |
| Caruncle + tear line + occlusion shadow | Eye meeting the lid with a hard, dry seam |
| Upper lid shading the top of the iris (~1-2 mm covered) | The whole iris showing (a "startled"/"crazy" look) unless intended |
| Small, sharp, single specular highlight from the key light | Several big highlights, or none |
| Off-white, slightly warm sclera with shading and corner redness | Pure white sclera (RGB 1,1,1) |
| Both eyes converging on a real point 0.5-2 m away | Parallel gaze to infinity (looks "through" you, dead) |

### 2.5 The nose

Construction, big to small (Proko's approach: a box first, then minor planes, then
anatomy; [Proko – nose anatomy and structure](https://www.proko.com/course-lesson/how-to-draw-a-nose-anatomy-and-structure)):

1. **Wedge/box:** a narrow **top plane** (the bridge), two **side planes**, and a
   **bottom plane** (under the nose, facing down and slightly forward).
2. **Bridge:** made of bone (the nasal bones) in its top third, then cartilage. The
   bony part is narrowest between the eyes. There is often a small bump where bone
   meets cartilage (the dorsal hump), clear in many men's profiles. A step down
   sits from the bridge to the nose tip.
3. **Ball (tip/lobule):** made of two cartilage domes, so the tip of a male nose
   often shows two subtle highlights or a slightly squared tip, not one perfect
   sphere.
4. **Wings (alae):** separate **C-shaped bulges** attached to the side of the nose
   and to the cheek. There is a groove between wing and tip, and another groove
   (the alar crease) where the wing meets the cheek. The wings sit *higher and
   further back* than the tip.
5. **Nostrils:** seen from below, a teardrop or bean shape angled toward the tip. The
   **columella** (the strip between the nostrils) is visible in profile below the
   wing line. In profile the nostrils are mostly hidden; only about 2-3 mm of
   columella shows.
6. The wings and septum **hook into** the inside of the nose; they are not stuck-on
   blobs. Getting this wrong makes noses look cartoonish (same Proko lesson).

Nose angles: in profile, the angle between the columella and the upper lip
(nasolabial angle) is about **90-105° in men**. The nose bridge leaves the brow at
roughly 30-35° from the facial plane.

### 2.6 The mouth

1. **Barrel first:** the lips sit on a **half cylinder** (the teeth/dental arch).
   The mouth corners turn back around the barrel, so in a 3/4 view the far half of
   the mouth is **visibly shorter**. A flat mouth is the second most common amateur
   mistake after flat eyes.
2. **Philtrum:** the groove from the nose to the upper lip, about 10 mm wide at the
   top and widening slightly downward. It has two raised ridges (philtral columns).
   Its bottom ends in the **Cupid's bow** (the M-shaped top edge of the upper red
   lip).
3. **Upper lip:** three forms. The central **tubercle** (a small bulge under the
   philtrum) and two side wings that taper to the corners. The upper lip mostly
   faces **down and forward**, so it is usually darker in overhead light.
4. **Lower lip:** two soft rounded pads (left and right), with a small central dip
   below the tubercle. It mostly faces **up and forward**, so it catches light and
   often has a highlight. In men the lower lip is usually **fuller than the upper**
   (about 10 mm vs 8 mm of red lip).
5. **Lip edge (vermilion border):** a slight raised rim on the upper lip, especially
   across the Cupid's bow. It is softer on the lower lip.
6. **Corners (commissures):** not a point. The upper lip overlaps and tucks *into* a
   small dark pocket. A small muscle knot (the **modiolus**) sits just outside each
   corner and gives a subtle bump. Corners are slightly **behind** the lip centre in
   depth.
7. **Nasolabial fold:** from the top of the nose wing diagonally down to just outside
   the mouth corner. It is the boundary between the muzzle and the cheek fat. In
   young men it is a soft plane change; in older men it is a real fold with an
   overhang. **Model it as a plane change first**, not a carved line.
8. **Chin:** a mentolabial groove under the lower lip, then the chin pad (in men often
   squarer, sometimes with a cleft or a central dimple). Underneath, the jaw floor
   faces down.
9. **Closed mouth:** the lips touch along a wavy line, not a straight slit. The line
   dips slightly in the centre under the tubercle and darkens into the corners.

### 2.7 Ears

- **Size:** about 62-66 mm tall; top at about brow level, bottom at about nose-bottom
  level. Tilted back about 15-20°.
- **Forms:** the outer rim (**helix**) rolls over like a tube, starting inside the
  bowl above the ear hole. The inner Y-shaped ridge (**antihelix**) is parallel to the
  helix. The front flap (**tragus**) covers the ear hole. The **antitragus** sits
  opposite it, then the **lobe**.
- **Depth:** the ear stands out from the head by about 15-25 mm at the back. In
  front view you see it as a thin shape angled out, and the bowl (concha) is set
  *into* the skull side. Pasted-flat ears are a common "dead" tell.
- Ears grow with age. Older men have longer, thicker lobes.

### 2.8 Jaw, cheekbones and brow

- **Brow ridge (supraorbital ridge):** in men it is a strong horizontal shelf, often
  with a central dip (the glabella) above the nose. Eyebrows sit **on** the ridge,
  low and fairly straight in men. The forehead slopes back above the ridge. In
  profile, the man's brow sticks out more than the bridge of the nose.
- **Temple:** a hollow behind the outer brow, bordered by the **temporal ridge**
  (the line where the forehead's front plane turns to the side). Missing temples
  equal an egg head.
- **Cheekbone (zygoma):** a solid bony corner below and outside the eye. Its
  **zygomatic arch** runs back toward the ear hole. In lean men it shows as a ridge
  with a hollow beneath (the buccal hollow, between cheekbone and jaw). The widest
  point of the face is at the zygomatic arches (~140 mm), not the jaw.
- **Jaw (mandible):** the back edge (ramus) goes up to just in front of the ear.
  The **jaw angle** (gonion) is a corner, usually a clear one in men at about
  120-125°. The bottom edge runs forward to the chin. The **masseter** muscle fills
  the jaw angle area and bulges when the teeth clench. A strong male jaw is about
  100-110 mm wide at the angles.

### 2.9 Neck

- **Sternocleidomastoid (SCM):** two strap-like muscles running from **behind each
  ear** (mastoid) diagonally down and forward to the **pit of the neck** (top of the
  breastbone) and the inner end of each collarbone. They form a "V" in front view.
  When the head turns, the opposite SCM stands out as a strong cord. This is the
  most important neck form. A cylinder neck without it looks dead.
- **Pit of the neck (jugular notch):** the small hollow between the SCM heads, above
  the breastbone. It is a strong landmark.
- **Adam's apple (thyroid cartilage):** in men, a bump on the front centre line,
  roughly half way between chin and pit, often a bit higher. It is a wedge, not a
  ball, and it slides up/down when swallowing.
- **Trapezius:** from the base of the skull and the neck vertebrae, it spreads to the
  outer third of the collarbones and the shoulder blades. In front view it forms the
  **slope from neck to shoulder** (the "shoulder line" of a sweater sits on it). In
  back view it is a diamond/kite.
- **7th cervical vertebra (C7):** the bony knob at the back of the neck base. It shows
  through skin and often through a tight sweater.
- **Neck angle:** the neck tilts **forward** about 15-20° from vertical, from the
  back of the shoulders to under the jaw. The front of the neck is shorter than the
  back. The underside of the jaw sits in front of and above the throat with a clear
  planar turn.
- **Neck width:** in men, the neck in front view is about as wide as the jaw angle or
  slightly narrower (115-130 mm).

---

## 3. Torso, arms, hands, legs as surface forms

The rule: **know which hard landmarks always show, and which soft masses sit between
them.** Bony landmarks show through skin, fat and most clothing. Muscle masses show
as big soft shapes whose *edges* change with pose. A believable body (even fully
clothed, as Jack is) is a set of hard points with soft volumes stretched between
them.

### 3.1 Torso

**Bony landmarks that show (memorise these):**
- **Clavicles (collarbones):** an S-shaped bar from the neck pit to the shoulder top.
  They rise slightly toward the shoulder, with a visible bump at the inner end and
  another bump at the shoulder end (the acromioclavicular joint).
- **Sternum (breastbone):** a flat groove between the chest muscles, ending at the
  pointed bottom tip (xiphoid process) just above the stomach.
- **Rib cage:** an egg shape, narrow at the top and widest at about the 8th rib. Its
  bottom edge forms an inverted "V" (the **thoracic arch**) at the front. The rib
  cage tilts back. In lean men the lower ribs show at the sides.
- **Pelvis:** the **ASIS** (front hip bone points) at the front, the **iliac crest**
  curving around the side, and two **sacral dimples** at the back.
- **Spine:** a groove in the lower back between the erector muscles, with the C7 knob
  at the top.
- **Shoulder blades (scapulae):** triangles on the upper back. Their inner edges and
  bottom tips show. They slide and rotate with the arm.

**Muscle masses:**
- **Pectorals (chest):** a fan from the sternum and clavicle that *twists* into the
  armpit, inserting under the deltoid. The bottom edge is a strong plane change. In
  men with some fat it is still a shelf.
- **Abdomen:** the rectus abdominis (the "six-pack") has tendon lines at roughly the
  bottom of the ribs, half way, and the navel. Only very lean men show these. For a
  normal 1960s man it is **one soft slightly rounded mass** with a visible navel.
- **External obliques:** the "love-handle" mass above the iliac crest. They are the
  reason the waist has a bulge, then a groove (the inguinal line), then the hip.
- **Serratus:** finger-like bumps under the armpit (lean bodies only).
- **Latissimus dorsi:** the wide back muscle making the V-taper and the back wall of
  the armpit.

### 3.2 Arms

- **Deltoid:** a shield/teardrop shape that caps the shoulder. It makes the widest
  shoulder point (bideltoid ~516 mm) and inserts half way down the outside of the
  upper arm.
- **Biceps (front) and triceps (back):** the triceps is the bigger mass. It is a
  horseshoe shape with a flat tendon plane above the elbow at the back.
- **Elbow:** three bony points show at the back: the olecranon (the point) and the two
  epicondyles (inner/outer knobs). The inner knob is more prominent.
- **Forearm:** the **wrist-side half is boxy and flatter**; the elbow-side half has
  two muscle groups (flexors inside, extensors outside). The *outer* group rises
  higher, toward the upper arm (brachioradialis). The forearm twists: the radius rolls
  over the ulna when the palm turns down.
- **Wrist:** about twice as wide as it is thick, with the **ulna head** knob on the
  pinkie side at the back. The wrist is a box, not a cylinder.

### 3.3 Hands (they carry character, often as much as the face)

- **Proportions:** total length ~196 mm. The palm is about the same length as the
  middle finger (a bit longer). The middle finger is ~ half the hand length. Each
  finger segment shortens toward the tip, roughly in 1 : 0.7 : 0.5 ratios.
- **Knuckle arc:** the knuckles (metacarpal heads) form an **arc**, not a straight
  line. The index and middle are highest; the ring and pinkie drop away. Fingertips
  form a second arc.
- **Back of hand:** slightly domed. Tendons fan from the wrist to each knuckle and show
  when fingers extend. Veins show on men's hands, especially when they hang down.
- **Palm:** pads. The **thenar** (thumb base) is a big mass, the **hypothenar** (pinkie
  side) a long narrower one, and there is a pad under the finger roots. The palm
  creases run between these pads.
- **Thumb:** it attaches far down, near the wrist, and its base bone is part of the
  palm mass. It rotates about 90° relative to the fingers. A thumb modelled as a sixth
  finger on the side is a common mistake.
- **Fingers:** not cylinders. They are boxy, with flat sides, a slightly arched back,
  and padded undersides. Joint wrinkles sit on the back of the joints; creases sit on
  the palm side. Nails take up about 1/2 of the last segment, are curved, and sit
  slightly sunk into the skin.
- **Rest pose:** relaxed fingers curl progressively more from index to pinkie (the
  "cascade"). Straight flat fingers look like a mannequin.
- **For Jack:** his hands are on screen constantly in first person (plasmids, wrench).
  The wrist **chain-link tattoos** are a story detail. Put them on the actual wrist
  forms: they curve around the box shape and slightly distort over the ulna knob.

### 3.4 Legs

- **Thigh:** the front (quadriceps) has a big outer mass (vastus lateralis) and a
  teardrop above the knee on the inside (vastus medialis). The inner thigh has the
  adductors, and the **sartorius** groove runs diagonally from hip to inner knee. In
  side view the thigh **bows forward**.
- **Knee:** a box shape. The kneecap (patella) is a flat plate. Below it the patellar
  tendon goes to the **tibial tuberosity** bump, and there are fat pads on both sides
  of the tendon. Seen from the side, the knee is the place where the forward curve of
  the thigh changes to the backward curve of the calf.
- **Lower leg:** the **shin (tibia) is a sharp bony front edge** running down the
  inner-front. The calf (gastrocnemius) has two heads, and the **inner head sits lower
  than the outer**. The ankle bones show: the **inner ankle is higher, the outer is
  lower and further back**. Amateur ankles are symmetric.
- **Rhythm:** high outside / low inside at the calf, high inside / low outside at the
  ankle. This alternating rhythm runs through all limbs (see 4.2).
- **Feet:** the arch is on the inside only; the outer edge touches the ground. The big
  toe is separate and points slightly inward. Toes step down in height and length.
  The foot is a wedge: high at the instep and low at the toes.

### 3.5 Clothing folds: the seven types

Clothing is fabric hanging between **support points** (shoulders, chest, elbows, hips,
knees) and pulled by **tension**, **gravity** and **compression**. Folds come from
those forces. Learn the seven fold types catalogued by George Bridgman
(*Drawing the Draped Figure*;
[Dover synopsis](https://test.blackwells.co.uk/bookshop/product/Drawing-the-Draped-Figure-by-George-B-Bridgman/9780486418025))
and taught under the same or similar names
([Proko – review of the 7 folds](https://www.proko.com/lesson/a-review-of-the-7-folds);
[Swinton's Art – 7 kinds of folds](https://swintonsart.com/post/7-kinds-of-fabric-folds-that-are-good-for-painting)):

| Fold | What causes it | Where you see it on Jack |
|---|---|---|
| **Pipe** | Fabric hangs from one point or a line of points into tube shapes | Hanging hem of a coat or loose shirt-tail; fabric falling from the shoulder blade |
| **Zigzag** | A pipe fold buckles when it is compressed or bent; the folds interlock | Inside the bent elbow; trousers behind the knee; ankles of trousers pooling on the shoe |
| **Spiral** | Fabric wraps around a cylinder and is pushed along it | Sweater sleeves pushed or bunched up the forearm; trouser legs around the shin |
| **Half-lock** | A tube (sleeve, trouser leg) changes direction sharply; one side compresses into a lock, the other side stretches | Bent elbow; knee bend; the crotch/hip when the leg is lifted |
| **Diaper** | Fabric sags between **two** support points into U-shaped swags | Between the shoulders at the back; between the chest and the arm when the arm is raised; across the stomach when hunched |
| **Drop** | Fabric falls from one support straight down toward the floor | Loose fabric hanging from an outstretched arm |
| **Inert** | Fabric at rest on the floor or a surface, with no tension | A dropped cloth; rarely on a worn garment |

(Proko's newer course uses **compression** and **flag** folds instead of zigzag and
drop: compression = folds where fabric is pushed together; flag = fabric blown by
wind or motion.)

**General rules for folds:**
1. **Find the tension points first.** Folds radiate *from* support points (shoulder
   tip, chest, shoulder blades, elbow, crotch, knee) and run *toward* where the fabric
   is pulled or hangs.
2. **Tension folds are long and straight-ish; compression folds are short and
   zigzag.** Never use only one kind.
3. **Alternate and vary them.** Folds come in different lengths, depths and spacing.
   Even, parallel, equally deep folds are the CG tell, like "corduroy".
4. **Fold shapes echo the silhouette.** Valve's TF2 team chose interior clothing folds
   that echo the outer silhouette shapes, so the folds strengthen the read
   ([Mitchell, Francke & Eng 2007, *Illustrative Rendering in TF2*](https://www.advances.realtimerendering.com/s2007/Mitchell-IllustrativeRenderingInTF2(Siggraph07%20Course%20Notes).pdf)).
5. **Thick fabric makes fewer, rounder, bigger folds; thin fabric makes many sharp
   small ones.** Wool knit makes few, soft, rounded, *wide* folds.
6. **Where fabric touches the body**, it takes the form of the body beneath (chest,
   shoulder blades, deltoids, elbows). That contact area shows the anatomy and has no
   folds. **Where fabric spans a gap** (armpit, small of the back, between chest and
   belly), it makes folds.
7. **Seams and edges** (hem, cuffs, collar, shoulder seam) are where a garment's
   construction shows. Model them as real thickness with a little roll.

### 3.6 Knit sweaters (Jack's main garment)

Knit fabric is not woven cloth. It behaves differently, and that difference is what
makes a sweater read as a sweater:

- **It stretches and recovers.** Knit wraps the body more closely than a woven shirt.
  It hugs the shoulders, deltoids and upper back. It stretches flat (with no folds)
  over the convex forms: shoulder tips, chest top, shoulder blades, elbow points when
  bent.
- **It bunches in soft, rounded, wide folds**, never in sharp creases. Typical places:
  - Inside the elbows (zigzag/half-lock, soft).
  - The forearm, where sleeves are often pushed up (spiral folds compressing into
    rolls).
  - Above the ribbed waistband at the small of the back and sides (horizontal
    compression rolls).
  - Under the armpits (diaper folds from chest to arm).
  - At the neckline where the collar meets the shoulders.
- **Ribbed bands** (cuffs, waistband, collar) are **tighter** than the body. The body
  fabric therefore **blouses** (puffs out slightly) just above a ribbed hem or cuff,
  and the band pulls in. That puff-then-pinch is the single most recognisable sweater
  shape. Ribs run *perpendicular* to the edge (vertical on the waistband) and they
  splay open where stretched over a form (e.g. the wrist).
- **Knit curls.** Knitted fabric tends to curl at free edges. Its stitch structure
  (knit/purl) makes it fold and curl in its own way, which is why sweaters have
  ribbed or turned edges
  ([arXiv – "You have to grow wefts to fold them"](https://arxiv.org/abs/2408.08409)).
- **Thickness:** a wool sweater is 3-6 mm thick, and much thicker at the cable and
  rib bands. Model a real thickness: the cuff edge must show a rounded, thick edge,
  not a zero-thickness shell.
- **Surface pattern:** stitch columns run **vertically** on the body and **along the
  sleeve**. They **bend over forms and through folds**. That bending is the best proof
  of form, because the pattern lines act like contour lines. A pattern projected flat
  from the front is a giveaway.
- **Wear:** pilling (tiny fuzz balls) under the arms and on the sides where the arms
  rub. Stretched-out elbows (bagging). Slightly stretched and wavy cuffs. Fuzz (a
  halo of fibres) catching rim light on the silhouette. Lint and grime at the cuffs.
- **For Jack:** reports of his sweater's colour conflict. Fan analysis describes a
  cream Aran jumper, while first-person arms and the brief call it dark
  ([NeoGAF thread](https://www.neogaf.com/threads/bioshock-much-ado-about-wrenches-or-fun-facts-about-jack.866810/);
  [BioShock Wiki – Jack](https://bioshock.fandom.com/wiki/Jack)). **Collect actual
  in-game screenshots and match those, not descriptions.** Whatever the colour, the
  rules above apply.

---

## 4. What makes a CG person look alive instead of dead/generic

### 4.1 Big shapes first: primary, secondary, tertiary forms

Every professional breakdown says the same thing in different words
([80 Level – Nailing likeness](https://80.lv/articles/nailing-likeness-in-maya-zbrush);
[80 Level – Evelyn Wang likeness](https://80.lv/articles/creating-likeness-in-3d-evelyn-wang-from-everything-everywhere-all-at-once);
[80 Level – Christian Bale portrait](https://80.lv/articles/christian-bale-s-portrait-imagined-in-3d-with-zbrush)):

| Level | What | Examples | Effort |
|---|---|---|---|
| **Primary** | The large masses, proportions and big plane changes | Cranium, jaw mass, brow shelf, cheek planes, nose wedge, muzzle barrel, rib cage, pelvis, limbs | 60-70 % of the time. Likeness and appeal live here |
| **Secondary** | Muscles, fat pads, folds, bony bumps | Nasolabial fold, eye bags, masseter, SCM, deltoid, knuckles, cloth folds | 20-30 % |
| **Tertiary** | Surface texture | Pores, fine wrinkles, stubble, knit stitches, scars | 10 %, mostly in normal/bump maps |

Rules:
1. **Do not move to the next level until the current one works.** One artist held off
   on tertiary detail until the likeness already worked with primary forms only
   ([80 Level – Lupita Nyong'o portrait](https://80.lv/articles/making-a-realistic-looking-portrait-in-zbrush-marmoset-toolbag)).
2. Test: render the model **grey (clay), one light, blurred**. If it doesn't look
   like the character blurred, detail will not save it.
3. **Detail should cluster.** Put the most detail near the **focal points** (eyes,
   mouth, hands) and let other areas stay simpler. TF2's team states it directly:
   high-frequency detail is omitted where possible (Mitchell et al. 2007). Even
   detail everywhere looks noisy and generic.
4. **Secondary forms must follow anatomy.** A wrinkle exists because skin folds
   perpendicular to the muscle under it (forehead lines are horizontal because the
   frontalis muscle pulls vertically). Random wrinkles look pasted on.

### 4.2 Gesture, rhythm and weight, even in a "neutral" pose

Michael Hampton teaches that **asymmetry leads to rhythm**: offsetting the curves and
high points of the body creates movement for the eye. Alternating C-curves lead the
eye through the body, while symmetry stiffens the pose
([Proko – What you need to know about gesture](https://www.proko.com/course-lesson/what-you-need-to-know-about-gesture);
Hampton, *Figure Drawing: Design and Invention*, 2009,
[archive.org text](https://archive.org/download/michael-hampton-figure-drawing-design-an/Michael_Hampton_Figure_Drawing_Design_an_text.pdf)).
He also recommends a balance of **curves and straights**: a straight side against a
curved side (e.g. the straight back of the calf against the curved front of the shin
in some poses, or a straight back against a curved belly).

**Anatomical rhythm (use it everywhere):** muscle high points alternate from side to
side down a limb.
- Calf: outer high, inner low.
- Ankle: inner high, outer low.
- Forearm: outer high near the elbow, inner bulk lower.
- Neck: the SCM, then the trapezius.

A limb modelled with mirrored, symmetric bulges at the same height looks like a
sausage.

**Weight and contrapposto in a neutral pose:**
- Put the weight on **one leg**. The hip on the standing-leg side goes **up**, the
  shoulder on that side tends to go **down** (the shoulder and hip lines tilt toward
  each other). The pit of the neck sits roughly over the standing foot's inner ankle,
  i.e. over the centre of gravity.
- Even an "A-pose" or idle stance should have:
  - slightly bent elbows and knees;
  - hands not flat (a finger cascade);
  - the head turned or tilted 2-5°;
  - a slight forward neck;
  - one foot turned out a little more than the other.
- A mirrored pose is only a minor step up from a T-pose
  ([Creative Bloq – 10 ways to bring 3D character art to life](https://www.creativebloq.com/3d-tips/ten-ways-to-bring-your-3d-character-art-to-life-123821)).
  Mannequin looks come from rigid, symmetric poses with locked joints and lifeless
  hands
  ([Poser – workflow pitfalls](https://api.posersoftware.com/article/1080/polish-your-poser-workflow-pitfalls-to-avoid)).
- **Model in a symmetric pose if needed for rigging, but present renders in a posed,
  asymmetric stance.**

### 4.3 Silhouette and shape language

**Silhouette readability:** a character must be recognisable as a solid black shape.
Valve validated TF2's nine classes by checking they were recognisable as **pure
silhouettes with no interior detail**. Body proportions, weapons, footwear, hats and
clothing folds were designed for distinct silhouettes (Mitchell et al. 2007).
Procedure: render the figure as flat black on white from front, side, 3/4 and back
(section 8.6). Ask:
- Is the pose readable?
- Do the arms separate from the torso (negative space)?
- Is there one interesting contour?
- Could I pick this person out of a line-up of other characters?

**Shape language:**
- **Squares/rectangles:** stability, strength, stubbornness (heavy jaws, square
  shoulders, Big Daddy).
- **Circles/curves:** softness, friendliness, youth, fat.
- **Triangles/diagonals:** danger, energy, cunning, aggression (sharp noses and
  chins, pointed brows, Splicers' angular masks).
- **Straights against curves:** professional anatomy is designed this way. A straight
  line on one side of a form and a curve on the other (the shin: straight front, curved
  calf behind) makes a form look firm and designed. All-curve models look soft and
  "blobby". All-straight models look robotic.
- **Big-medium-small:** vary the sizes of shapes. Three equal shapes are boring; one
  big, one medium, one small is interesting. This applies to face masses, clothing
  pieces and colour areas.

### 4.4 Asymmetry, done right

Real faces are asymmetric. Human faces aren't mirror images, and mirroring causes
problems when the character turns or shifts weight
([Creative Bloq – 18 top tips for character models](https://www.creativebloq.com/how-create-character-models-games-18-top-tips-9113050)).
Typical natural asymmetries in an adult man (all small):
- One eye 1-2 mm higher, or one lid a bit heavier/more closed.
- Nose bridge slightly bent, tip pointing a mm or two off-centre.
- Mouth corners at slightly different heights; one side of the smile stronger.
- One eyebrow higher or more arched.
- Jaw slightly wider on the chewing side.
- One ear sticking out more.
- Hairline asymmetric (cowlick, parting).
- Scars, wear, moles: one-sided by nature.

**Procedure:** model the base symmetric (it makes topology and rigging easier). Then
apply asymmetry as a **separate step**: a "breakup" shape key or a deformation pass
with a fixed random seed, 1-3 mm on the face and more on clothing. Measure it (8.7):
the target is a *small but non-zero* deviation, about 0.5-2 mm average on the face.
Zero = dead; 5+ mm = a deformity (unless it is a scar or zombie damage).

### 4.5 The "CG look": mistakes to hunt for

| Mistake | Why it reads as fake | Fix |
|---|---|---|
| Too smooth (subdivision-smooth everything) | Real skin has plane changes, pores, micro-wrinkles; real objects have bevels and wear | Keep plane changes; add tertiary detail in normal/bump; break up the specular |
| Too symmetric | Nature is never mirrored | See 4.4 |
| Uniform roughness | Real skin is oilier (shinier) on the forehead, nose, lip and chin centre, matte on the cheeks, rough on the ears and lips' edges; cloth is rougher in fuzzy areas | Paint a roughness map: T-zone glossier, pore breakup, lips glossier |
| Pure black or pure white values | Real materials rarely go below ~3-4 % or above ~85-90 % albedo; pure values kill shading | Clamp albedo: darkest fabric ~0.03-0.05 linear, white sclera ~0.6-0.75 |
| No colour variation | Skin is a mix of yellow, red, blue zones and spots (see 5.3); fabric has fibre colour variation, fading, dirt | Layer colour zones + noise + dirt |
| Pasted-on detail | Detail that ignores the forms (wrinkles not following muscle, decals not bending with cloth) | Detail must follow forms; project in 3D, not 2D |
| Dead eyes | Missing wetness, caruncle, occlusion, convergence, highlight | See 2.4; aim the eyes at a real point |
| Missing contact shadows | Objects floating: no occlusion where lip meets lip, under the collar, between fingers, feet on the ground | Ambient occlusion; actual geometry contact; a crease where cloth meets skin |
| Wrong eye wetness | Either dry (no tear line, matte cornea) or plastic (wet everywhere) | Sharp cornea specular, wet tear line, damp inner lid, matte skin |
| Even, parallel cloth folds | Real folds vary in length, depth and spacing | See 3.5 |
| Floating figures with no ground shadow | No grounding | Contact shadow at the feet |
| Over-saturated warm light ("burned" skin) | Overusing strong blend modes / saturated lights | Neutral key light, then grade gently ([GameDev.net critique](https://GameDev.net/tutorials/game-design/game-design-and-theory/how-do-i-make-my-character-more-realistic-r5626)) |
| Hair as a solid helmet | Real hair has a soft, uneven outline, flyaways, a translucent edge | Break up the silhouette with strands/cards; thinner at the hairline |
| No subsurface scattering | Skin without SSS looks like painted plastic | Subsurface weight ~0.1-0.3 (Principled BSDF), radius red > green > blue |
| No ears, back of head, or underside of the jaw | A model built only from the front view | Check side, top and bottom views |

### 4.6 The uncanny valley

Masahiro Mori's 1970 essay (authorised translation: [IEEE Spectrum, 2012](https://spectrum.ieee.org/the-uncanny-valley))
argues that the closer a human-likeness gets to real, the more our affinity rises,
until it is *almost* real. At that point small errors make it eerie (the "valley").
Movement deepens both the peak and the valley: a moving near-human is creepier than a
still one.

Practical lessons:
- **Stylise on purpose** (BioShock, Dishonored, TF2) to climb out of the valley:
  people forgive a designed face more easily than a nearly-real one with errors.
- **Consistency matters more than realism:** a realistic face on a crude body, or
  realistic skin with plastic eyes, is the worst combination. Keep every part at the
  same "realism level".
- The main uncanny triggers: dead eyes (no convergence, no wetness, no saccades),
  mouth interior wrong (teeth too white or too even, tongue missing), skin without
  subsurface scattering, and stiff necks.
- For our live-tracked zombie avatar: movement exaggerates errors (Mori), which is
  why eyelid closure, lip seal and calm idle motion matter so much.

### 4.7 How stylised games push proportions and planes deliberately

- **BioShock (2007):**
  - Art Deco and 1940s-50s Americana.
  - Strong verticals, stepped shapes and geometric symmetry in the *environment*,
    contrasted with organic decay (water, rust, mould).
  - Characters are period-realistic people. Their stylisation is in **readable,
    slightly chunky shapes**, strong silhouettes (masks, Big Daddy diving suits),
    simplified texturing with painterly wear, and theatrical lighting.
  - Splicers push asymmetry and damage: lesions, torn clothes, masks.
  - ([Tech4Gamers – BioShock's Art Deco style](https://tech4gamers.com/bioshock-art-deco);
    [WhatCulture – BioShock & Art Deco](https://whatculture.com/amp/gaming/art-perspective-bioshock-art-deco);
    [GameBanshee – evolution of BioShock's art](https://gamebanshee.com/4d8f);
    concept art galleries at [Creative Uncut](https://www.creativeuncut.com/art_bioshock_c.html).)
  - Character concept art at Irrational was led by artists such as Robb Waters
    ([Kotaku](https://kotaku.com/the-beards-beaus-bad-guys-of-bioshock-infinite-1532103230)).
  - For Jack:
    - a believable 1960 man;
    - period haircut (short back and sides, slightly longer and combed on top);
    - a thick period knit;
    - slightly bigger, more readable hands (first person);
    - no modern-gym anatomy.
- **Dishonored:**
  - Art director Sébastien Mitton and visual design director Viktor Antonov push
    faces into **strong, bony, elongated planes**: big jaws, long faces, sharp
    cheekbones.
  - They use oversized, rough hands for working-class characters, and treat
    "everything as a character".
  - Mitton describes Dishonored 2's people as having hands, arms, legs and faces
    that are rough and have stories to tell
    ([Bethesda – Dishonored 2 character art gallery](https://bethesda.net/en-US/news/dishonored-2-character-art-gallery);
    [GamesBeat on Dishonored's art](https://gamesbeat.com/?p=25336)).
  - Lesson: exaggerate the **bony structure and the hands**; keep surfaces
    painterly.
- **Team Fortress 2** (codified in Mitchell, Francke & Eng 2007):
  - Inspired by Leyendecker, Cornwell and Rockwell.
  - Distinct class silhouettes; folds echo silhouettes.
  - Shading shifts warm to cool, and **shadows go cool, not black**.
  - Saturation rises at the terminator, which is often reddened.
  - High-frequency detail is omitted.
  - Rim highlights instead of outlines.
  - Colours border on realism but with more saturation and value contrast, muted
    colours dominating with small areas of saturation.
  - Proportions are pushed per class (Heavy: tiny head on a huge torso; Scout: lanky
    with big feet).
- **Overwatch** (Blizzard): clear shape language per hero, chunky simplified hands and
  feet, big readable heads, broad planes, bold primary colour blocking per hero, and
  detail clustered at the face and the "hero prop". Every hero must read at a
  distance and in motion.

**Common thread:** professional stylisation is **a few deliberate exaggerations
applied consistently**, built on correct anatomy. It is never "less anatomy".
Stylisation is a design decision; laziness is not stylisation.

---

## 5. Colour and value

### 5.1 Value first

**Value** = lightness, independent of hue. A picture "reads" through its value
structure; colour is secondary. Designers check work in black and white because
removing hue shows whether the value structure is strong enough to read
([Peerlist – the squint test](https://peerlist.io/somyaverma/articles/the-squint-test--how-to-fake-a-design-degree)).

Rules:
1. **Group values into 3-4 big masses** (light, mid, dark, maybe one accent). For
   Jack:
   - dark sweater = dark mass;
   - skin = light mass;
   - hair = dark accent framing the face;
   - background/environment = mid-dark.
   The face, as the focal point, is where the **strongest value contrast** sits.
2. **Local value contrast at the focal point.** Lightest light next to darkest dark
   should occur at the eyes/face, not at a belt buckle.
3. **Separate the character from the background** in value. This is why rim lights
   exist; TF2 builds rim light into its shading for this.
4. **Shadows are not black, highlights are not white.** Shadows in skin go
   cool/desaturated or warm-reddened in the core (subsurface); they never go to
   (0,0,0).
5. **Light-shadow "family":** keep the light side and the shadow side in clearly
   separate value ranges. Light planes must not get as dark as shadow planes or the
   form breaks up.

### 5.2 Colour harmony and palettes

- **Hue, saturation, value:** most of a character should be **low-to-mid saturation**,
  with **small areas of high saturation** as accents (TF2: muted colours dominate,
  small areas of saturation for interest).
- **Harmony schemes:**
  - *Analogous* (neighbouring hues: brown–ochre–olive) for calm, period, grimy worlds
    like Rapture's wood and brass.
  - *Complementary accent* (teal–orange, blue–amber) for focus. BioShock's Rapture
    lives on **cold sea-green/teal ambient against warm amber/gold Art Deco
    lights**. Skin and brass read warm against cold water.
  - *Triadic* rarely suits realist characters.
- **Colour temperature:** warm light gives cool shadows, and cool light gives warm
  shadows. Keep **one dominant temperature** per scene.
- **Choosing a palette for a mood/world (procedure):**
  1. Write the mood in three words (Rapture: "decayed luxury, drowned, lonely").
  2. Collect 10-20 reference images of the world (game screenshots, period photos,
     Art Deco posters).
  3. Colour-pick 5-7 swatches: 1 dominant (60-70 % of the area), 1-2 secondary
     (20-30 %), 1 accent (≤10 %).
  4. Sample the swatches' values in greyscale to make sure they span dark-mid-light.
  5. Put the character's dominant colours **against** the background's dominant
     (value or temperature contrast).
  6. For Jack in Rapture: desaturated dark knit, warm but slightly pale skin (low
     sun exposure is plausible), dark brown hair, and a few small accents (blood,
     plasmid glow, chain tattoos).

### 5.3 Skin colour zones of the face

A widely taught painter's observation, often credited to James Gurney's *Color and
Light* (2010) and his blog, divides the face into three colour bands:

1. **Forehead (top third): more yellow/golden.** Bone lies close under the skin and
   there is less blood flow; it reflects warm light.
2. **Middle third (ears, cheeks, nose): more red/ruddy.** It has more capillaries
   near the surface, so nose, cheeks and ears flush. Thin tissue (ears, nose, lips)
   also lets light pass through and glows red-orange when backlit (subsurface
   scattering).
3. **Lower third (mouth to chin, jaw): cooler, bluish/greenish/greyish**, especially
   in men because of beard stubble under the skin. Women's and children's lower thirds
   are less blue.

(An 1854 painting manual already describes three tonal zones with the forehead more
yellow: [Heidelberg digital library](https://digi.ub.uni-heidelberg.de/diglit/day1854/0032).
On the general warm-to-cool rule and Gurney's caution to observe rather than trust
fixed rules:
[Gurney Journey – relative colour temperature on skin tones](https://gurneyjourney.blogspot.com/2017/07/relative-color-temperature-on-skin-tones.html?m=0).
Light transmission in thin ears/nose:
[Fleshtones and colour temperature](https://artistsnetwork.com/art-techniques/fleshtones-and-color-temperature).
Measured forehead/cheek colour differences in skin research:
[Xiao et al. 2017](https://eprints.whiterose.ac.uk/id/eprint/100718/7/Xiao_et_al-2017-Skin_Research_and_Technology.pdf).)

Other skin colour facts to paint in:
- **Eye area:** darker and slightly purple/blue-grey (thin skin over veins and
  muscle), especially under the eyes and in the inner corners. The upper lid is often
  pinkish.
- **Lips:** desaturated red-mauve in men, not lipstick red. The lip colour blends into
  the skin at the edges, more on the lower lip.
- **Knuckles, elbows, knees:** redder and darker, with more texture.
- **Back of neck and hands:** more sun damage, so more yellow-brown and spotty.
- **Variation patches:** freckles, capillaries on the nose wings and cheeks, razor
  irritation on the neck, darker pores on the nose. Uneven skin colour is part of
  realism, though *more* homogeneous skin colour reads as younger/healthier in
  research on male faces ([PubMed 22044626](https://pubmed.ncbi.nlm.nih.gov/22044626/)).
  Use that to tune age and health, e.g. more blotchiness for an older or sick
  character, or for Jack after Rapture.
- Professional texturers layer **red, blue and yellow colour variation passes** on
  top of a base to make skin natural
  ([80 Level – Evelyn Wang](https://80.lv/articles/creating-likeness-in-3d-evelyn-wang-from-everything-everywhere-all-at-once)).

**Procedure for a skin albedo (script-friendly):**
1. Base colour: a desaturated warm mid tone. For light skin, about sRGB (200,155,130),
   linear ≈ 0.58/0.33/0.22. Adjust to reference.
2. Multiply/overlay zone masks (painted or generated from UV/vertex position):
   - forehead + yellow (shift hue +5°, saturation +5 %);
   - cheeks, nose, ears + red (saturation +10-15 %, value −5 %);
   - jaw/upper lip/chin + blue-grey (saturation −10 %, hue toward blue, value −5 %,
     plus a stubble-dot texture).
3. Eye sockets: darken and cool (value −10 %).
4. Add mottling noise at 2-3 scales (large blotches 2-5 cm, medium 5-10 mm, small
   pores).
5. Check the albedo in greyscale. It should be fairly **flat and mid-valued**, with no
   baked lighting.

---

## 6. Likeness and character design

### 6.1 Capturing a specific character from references

Process used by professional likeness sculptors (synthesised from the 80 Level
breakdowns above, plus standard practice):

1. **Gather references:** many images from many sources (film/game stills,
   photoshoots, turntables). Pick **one primary reference** for pose and expression,
   then add as many **neutral-expression** angles as possible. Organise them in a board
   (PureRef or a folder per angle). For a game character such as Jack: in-game
   model viewer screenshots, first-person arm captures at several FOVs, cutscene
   frames, concept art, the game's art book.
2. **Know your lenses.** Wide lenses (phone/selfie, <35 mm equivalent) enlarge the
   nose and shrink the ears. Telephoto (85-200 mm) flattens the face. Don't mix
   references from different focal lengths without thinking. The Evelyn Wang
   breakdown explicitly warns about being confused by the references' focal length.
   For a game capture, note the FOV the game used.
3. **Block primary forms against the reference** with matched cameras (8.3), front
   and side first.
4. **Measure landmarks** in the reference in **head units or eye widths**, not
   pixels. Examples:
   - eye-to-mouth distance / face width;
   - nose width / eye-gap;
   - jaw width / cheekbone width;
   - chin-to-mouth / nose-to-mouth;
   - ear length / nose length.
   Compare with the model (8.7). Fix the biggest ratio error first.
5. **Overlay comparison:** render the model with the same camera as the reference and
   flip between them (or overlay at 50 % opacity, or as a difference image). The eye
   notices "blinking" changes far better than side-by-side differences.
6. **Find the person's distinctive features and push them a little** (the caricature
   principle). A likeness is in the deviations from the average face, so exaggerate
   the most recognisable feature slightly
   ([80 Level – Nailing likeness](https://80.lv/articles/nailing-likeness-in-maya-zbrush)).
   Average faces look like nobody.
7. **Block in hair and clothing early.** Hairstyle and clothing change how the face
   reads; without them, even a correct head looks wrong (Evelyn Wang breakdown).
8. **Do early lookdev:** put basic materials and a proper light on the head as soon as
   the shapes feel right. Problems show up faster under proper lighting and camera.
9. **Take breaks / use fresh eyes.** After about 30 minutes you stop seeing errors.
   Flip the image (6.3), look away, come back. The model looks "off" for a long
   time; that is normal.
10. **Iterate** in small, measured steps. Change one thing, re-render, compare.

### 6.2 Character design principles

- **Readable silhouette** (4.3).
- **Focal point:** one place the eye goes first, usually the face. Put the highest
  contrast, highest detail and highest saturation accent there. For Jack in first
  person, the **hands and wrists** are the focal point, so put the tattoos, knuckles
  and cuff detail there.
- **Hierarchy of detail:** rest areas (big calm shapes, e.g. the sweater body) vs
  detail areas (face, hands, cuffs). The ratio of rest to detail is roughly 70:30.
- **Storytelling details:** every detail answers a question about the character.
  - Who is he? A 1960 man: period haircut, knit, wristwatch or none.
  - Where has he been? A plane crash and the sea: damp, salt-stained wool and wet
    hair at the start.
  - What has happened since? Rapture grime, blood spatter, burns from plasmids.
  - The chain tattoos are the story: "would you kindly", obedience.
  Avoid details that don't say anything.
- **Wear and history:** worn edges where things rub (cuffs, elbows, knees, seams,
  shoe toes); dirt accumulating in crevices and at the bottom (gravity); fading where
  light hits (shoulders, top surfaces); sweat at the collar and underarms; repaired
  tears. Wear follows **use**, not randomness.
- **Period accuracy:** 1960 menswear: high-rise wool trousers with pleats or flat
  fronts, a belt, leather shoes, a heavier knit, a clean-shaven or lightly stubbled
  face, short hair with a side part.
- **Consistency with the world:** match BioShock's texture density, saturation and
  shape style. A hyper-detailed photoscan Jack in a 2007-style world would look
  pasted in.

### 6.3 Classic visual tests (the "fresh eyes" toolkit)

- **Squint test:** squint (or blur the image) until details disappear. The big masses
  and values should still read and still look like the character.
- **Silhouette test:** fill the shape black. Is it recognisable and interesting?
- **Flip test:** mirror the image horizontally. Your brain gets used to errors; a
  flipped image shows them instantly (tilted eyes, a drifting jaw, a crooked nose).
  Portrait painters have used mirrors for centuries for exactly this.
- **Greyscale test:** remove saturation. Does the value structure work? Is the face
  the strongest contrast?
- **Thumbnail test:** view at 64-128 px tall. Does it still read?
- **Overlay/blink test:** flip between reference and render with matched cameras.
- **Turntable test:** a 360° turn reveals flat backs, missing depth, sticker eyes and
  wrong ear placement.
- **Lighting test:** view under 3-4 different lights (top, side, back, low). Forms that
  only work under one light are wrong.

---

## 7. Self-critique checklist and iteration method

### 7.1 The iteration loop (do this every time)

1. **State the goal of this pass** in one sentence ("make Jack's jaw match ref 03"),
   and change **one thing at a time**.
2. **Render the standard comparison sheet** (8.5): front, side, 3/4, back,
   orthographic, same lights, plus the matching reference crops.
3. **Run the automated checks** (8.7): proportions, symmetry, landmarks.
4. **Run the visual tests** in this order: silhouette → squint → greyscale →
   flip → overlay/blink → close-up details.
5. **Write down the three biggest problems**, biggest first (primary before
   secondary before tertiary). Never fix tertiary problems while a primary one exists.
6. **Fix the biggest one.** Re-render. Compare with the previous render *and* with the
   reference.
7. **Save a numbered version** (never overwrite). Keep the sheet images, so progress
   (or regression) can be seen over time.
8. Every few passes, **show someone else** or look the next day.

### 7.2 Checklist (copy into every review)

**Proportion and structure (primary)**
- [ ] Height in heads within target (7.5-7.75 for Jack). Landmarks within ±1.5 % of
      stature of the table in 1.3 (or deliberately changed and noted).
- [ ] Head correct size on the body; eyes at about half the head height.
- [ ] Face thirds checked; deviations deliberate (match the reference).
- [ ] Front-to-side plane change visible on forehead, cheekbones, jaw.
- [ ] Side view: rib cage tilt, pelvis tilt, forward neck, calves behind the heel
      line.
- [ ] Silhouette readable from front, side, 3/4, back.

**Head and face (secondary)**
- [ ] Eyes: sphere + cornea, lid thickness, high-inner/low-outer lid shape, caruncle,
      tear line, occlusion, off-white sclera, converging gaze.
- [ ] Nose: bridge/ball/wings/nostrils as separate forms; alar crease; columella
      visible in profile.
- [ ] Mouth: on a barrel (3/4 view shortens the far side); philtrum, tubercle, lower
      lip fuller, corners tucked; nasolabial plane.
- [ ] Ears: correct height, tilt and depth; helix rolls; concha sunk.
- [ ] Jaw angle, cheekbones, brow ridge, temples present.
- [ ] Neck: SCM V, pit of neck, Adam's apple, trapezius slope; neck tilts forward.

**Body and clothing**
- [ ] Bony landmarks visible (clavicles, elbows, knuckles, wrist knobs, kneecaps,
      ankles high-inside/low-outside).
- [ ] Hands: knuckle arc, thumb from the wrist, finger cascade, box-shaped fingers.
- [ ] Folds originate at tension points; mix of fold types; varied lengths/depths.
- [ ] Knit: hugs convex forms, soft wide folds, blousing above ribbed bands, stitch
      lines bending over forms, real thickness at cuffs and hem.

**Life**
- [ ] Measurable asymmetry (0.5-2 mm average on face; more on cloth).
- [ ] Pose: weight on one leg, bent joints, head tilt, relaxed hands.
- [ ] Detail clusters at focal points; rest areas calm.
- [ ] Story details present and plausible; wear follows use.

**Surface, colour and value (tertiary)**
- [ ] Albedo within realistic range (no pure black or pure white).
- [ ] Skin colour zones (yellow-red-blue bands), eye-area darkening, mottling.
- [ ] Roughness varies (T-zone shine, matte cheeks, glossy lips/eyes).
- [ ] Subsurface on skin; thin parts glow when backlit.
- [ ] Contact shadows: lips, eyelids, collar, fingers, feet.
- [ ] Greyscale: face is the strongest contrast; character separates from the
      background.
- [ ] Style consistent with BioShock (or the target world).

**Tests passed**
- [ ] Squint, silhouette, flip, greyscale, thumbnail, overlay, turntable, 4-light.

### 7.3 Practice plan (to actually learn the skills)

Skills come from practice, not from reading. A sensible weekly plan for the team:

| Week | Study | Exercise (in Blender, by script or by hand) |
|---|---|---|
| 1 | Proportions (sec. 1) | Build a 7.5-head and an 8-head mannequin from primitives at 1.78 m; label landmarks; render front/side sheets |
| 2 | Loomis/Asaro (2.1) | Build a planar Asaro head (flat facets only). Light with one light; every plane should read as one tone |
| 3 | Eyes (2.4) | Build one eye with lids, caruncle, tear line, occlusion. Render close-ups under 3 lights |
| 4 | Nose, mouth, ears (2.5-2.7) | One feature per day, matched to a photo of a real person's profile |
| 5 | Likeness (6.1) | Copy one public-domain portrait photo (e.g. a 1950s-60s photo on Wikimedia Commons with a clear licence) with matched cameras and an overlay |
| 6 | Torso/arms/hands (3.1-3.3) | Model a hand in 3 poses; match your own hand photographed against a grid |
| 7 | Clothing folds (3.5-3.6) | Simulate or sculpt a sleeve at 0°, 90°, 135° elbow bend; label each fold type |
| 8 | Colour/value (5) | Paint a skin albedo with zones; check in greyscale; light it 4 ways |
| ongoing | Drawing | 10-20 min a day of figure gesture drawing (e.g. 30-second, 1-minute and 2-minute poses on an online timed-reference site). Drawing trains the eye faster than modelling |

Recommended study material (buy or borrow, don't copy):
- Andrew Loomis, *Drawing the Head and Hands* (1956), *Figure Drawing for All It's
  Worth* (1943).
- George Bridgman, *Constructive Anatomy*, *Drawing the Draped Figure*.
- Burne Hogarth, *Dynamic Anatomy*, *Dynamic Wrinkles and Drapery* (folds).
- Michael Hampton, *Figure Drawing: Design and Invention*.
- Uldis Zarins (Anatomy for Sculptors), *Anatomy for Sculptors* and *Form of the Head
  and Neck*. These are the best 3D-oriented books, with photos and simplified forms.
- Proko (Stan Prokopenko) video courses: figure, anatomy, head, drapery.
- Scott Eaton, *Anatomy for Artists* course
  ([scott-eaton.com](https://www.scott-eaton.com/)). Eaton argues that artistic
  vision plus fundamentals of human form separate artists from software operators.
- Marshall Vandruff: anatomy and perspective lectures (especially on simplifying
  forms and gesture).
- James Gurney, *Color and Light* (2010), for colour, skin, light.
- Valve, Mitchell et al. 2007 (TF2 paper, above) for stylised character design and
  shading.

---

## 8. Applying this in a script-driven Blender workflow

This is where we turn art rules into numbers our scripts can build and check. API
names below were checked against the Blender Python API reference bundled with the
Blender MCP server (`tools/blender_mcp/mcp/blmcp/data/api/*.rst` in the twitch project
folder). Blender changes APIs between versions; when something fails, search that
folder first.

### 8.1 Encode proportions and landmarks as data, not as magic numbers

Keep one JSON (or Python dict) per character with **target landmarks**. Store them in
head units or fractions of stature, so the same file scales to any height. Keep
**reference-measured overrides** separate from the canon defaults.

```python
# proportions_jack.py — target landmarks (fractions of stature, from floor)
STATURE_M = 1.78
LANDMARKS_FRAC = {            # from section 1.3 (ANSUR II scaled + canon)
    "vertex":          1.000,
    "eye":             0.934,
    "chin":            0.867,
    "acromion":        0.820,
    "nipple":          0.730,
    "elbow":           0.617,
    "navel":           0.600,
    "trochanter":      0.512,
    "wrist":           0.480,
    "crotch":          0.470,
    "knuckle":         0.416,
    "fingertip":       0.373,
    "knee_mid":        0.284,
    "ankle_lateral":   0.040,
}
WIDTHS_M = {                  # absolute, for a 1.78 m man
    "bideltoid": 0.516, "biacromial": 0.421, "hip": 0.349,
    "head_breadth": 0.156, "head_length": 0.203,
}
FACE_MM = {                   # section 2.3 typical values; override from reference
    "pupil_distance": 64, "eye_width": 32, "intercanthal": 33,
    "nose_width": 36, "mouth_width": 52, "face_height_n_me": 122,
    "bizygomatic": 140, "bigonial": 105, "ear_length": 64,
}
TOLERANCE_FRAC = 0.015        # ±1.5 % of stature before we flag it
```

Where landmarks live on the mesh:
- **Option A (robust):** a **vertex group per landmark** (e.g. `LM_chin`) containing
  one or a few vertices. The script averages their evaluated world positions. It
  survives topology-preserving edits, but you must never change the vertex count once
  shape keys exist (our rule).
- **Option B:** **empties** parented to bones (e.g. an empty `LM_chin` under the
  `head` bone). Good for skeleton-relative points such as joint pivots.
- Never hard-code vertex indices in multiple scripts. Look them up by group name in
  one helper.

### 8.2 Proportion guide object

Generate a guide in the scene: horizontal lines at each landmark height and a head
stack (8 or 7.5 boxes), as a separate collection excluded from final renders.

```python
import bpy

def make_guides(stature=1.78, heads=7.5, coll_name="GUIDES"):
    coll = bpy.data.collections.get(coll_name) or bpy.data.collections.new(coll_name)
    if coll.name not in bpy.context.scene.collection.children:
        bpy.context.scene.collection.children.link(coll)
    head = stature / heads
    mesh = bpy.data.meshes.new("head_stack")
    verts, edges = [], []
    for i in range(int(heads) + 2):
        z = stature - i * head
        if z < 0:
            z = 0.0
        a = len(verts)
        verts += [(-0.4, 0.0, z), (0.4, 0.0, z)]
        edges.append((a, a + 1))
    mesh.from_pydata(verts, edges, [])
    ob = bpy.data.objects.new("GUIDE_heads", mesh)
    coll.objects.link(ob)
    ob.hide_render = True          # show in the viewport, not in final renders
    return ob
```

(For comparison sheets you *do* want guides visible: render them in a second pass,
e.g. as thin emissive tubes/planes, or draw the lines onto the composited sheet with
numpy, see 8.5.)

### 8.3 Reference image planes and camera matching

**Three ways to show reference images:**

| Method | Visible in viewport | Visible in renders | API |
|---|---|---|---|
| Camera background image | Yes, camera view only | **No** | `cam.data.background_images.new()`, `.image`, `.alpha`, `.display_depth`, `.frame_method`, `.offset`, `.scale`, `.rotation`, `.use_flip_x`; `cam.data.show_background_images = True` |
| Image empty ("Reference"/"Background" image) | Yes | **No** | `bpy.ops.object.empty_image_add(filepath=...)`, or data API: `bpy.data.objects.new(name, None)`, `ob.empty_display_type = 'IMAGE'`, `ob.data = image`, `ob.empty_image_depth` (`'DEFAULT'/'FRONT'/'BACK'`), `ob.empty_image_offset`, `ob.use_empty_image_alpha`, `ob.color[3]` for opacity, `ob.show_empty_image_orthographic` / `show_empty_image_perspective` |
| Image as a mesh plane with an emission material | Yes | **Yes** | `bpy.ops.image.import_as_mesh_planes(files=[{"name": ...}], directory=..., shader='EMISSION', ...)` (Blender 4.2+ core operator), or build the plane yourself with the data API |

For scripted, *rendered* comparison sheets, **build the plane with the data API**.
Operators in background mode need the right context, and the data API is
predictable:

```python
import bpy

def reference_plane(img_path, name, height_m, location, rotation_euler):
    """Emissive plane showing a reference image, `height_m` tall in world space."""
    img = bpy.data.images.load(img_path, check_existing=True)
    w, h = img.size
    aspect = w / h
    hw, hh = height_m * aspect / 2, height_m / 2
    me = bpy.data.meshes.new(name)
    me.from_pydata([(-hw, 0, -hh), (hw, 0, -hh), (hw, 0, hh), (-hw, 0, hh)],
                   [], [(0, 1, 2, 3)])
    uv = me.uv_layers.new(name="UVMap")
    for loop, co in zip(uv.data, [(0, 0), (1, 0), (1, 1), (0, 1)]):
        loop.uv = co
    mat = bpy.data.materials.new(name + "_mat")
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    tex = nt.nodes.new("ShaderNodeTexImage"); tex.image = img
    emi = nt.nodes.new("ShaderNodeEmission")
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    nt.links.new(tex.outputs["Color"], emi.inputs["Color"])
    nt.links.new(emi.outputs["Emission"], out.inputs["Surface"])
    me.materials.append(mat)
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    ob.location = location
    ob.rotation_euler = rotation_euler
    return ob
```

Mark reference images as **sRGB** colour data (the default for images loaded this
way) and set the scene's view transform to **Standard** for comparison renders
(`scene.view_settings.view_transform = 'Standard'`). Otherwise AgX/Filmic tone
mapping changes the reference's colours and values. The bundled RST lists only `NONE`
as an enum (it is generated without OCIO); real Blender builds expose `Standard`,
`AgX`, `Filmic`, `Khronos PBR Neutral`, etc. Check
`scene.view_settings.bl_rna.properties['view_transform'].enum_items` at runtime.

**Scale the reference to world units.** Measure two landmarks on the image whose
real distance you know (e.g. vertex to chin = target head height, or stature for a
full-body turnaround). Scale the plane so that distance equals the real one in
metres. Then align one landmark (e.g. the chin or the floor) to its target height.

**Camera matching:**
- For orthographic **model sheets** (blueprints, concept turnarounds, or game model
  viewer shots with a narrow FOV) use an **orthographic** camera:
  `cam.data.type = 'ORTHO'`. `cam.data.ortho_scale` is the visible extent in metres
  along the larger image dimension (with `sensor_fit = 'AUTO'`). For a full 1.78 m
  figure in a portrait frame, use `ortho_scale = 2.0` (10 cm margin top and bottom);
  for a head-only sheet, about `0.32`.
- For **photos or game screenshots** (perspective), match a **perspective** camera:
  set `cam.data.lens` (mm) and `cam.data.sensor_width` (e.g. 36 mm full-frame), or
  convert the game's FOV: `lens = sensor_width / (2 * tan(fov_h / 2))`. Then move and
  rotate the camera until 4+ landmarks line up (eyes, mouth corners, chin, ear tops).
  `cam.data.shift_x`/`shift_y` re-centre without changing perspective.
- **Don't** build likeness from wide-angle photos with an orthographic camera. The
  nose will be modelled too big and the ears too small.
- Standard views (character faces −Y, Blender's front direction; units are metres):

```python
import math
from mathutils import Euler

VIEWS = {
    # name: (location, rotation) ; camera looks down its local -Z
    "front": ((0.0, -10.0, 0.89), Euler((math.radians(90), 0, 0))),
    "back":  ((0.0,  10.0, 0.89), Euler((math.radians(90), 0, math.radians(180)))),
    "left":  ((10.0,  0.0, 0.89), Euler((math.radians(90), 0, math.radians(90)))),   # character's left side
    "right": ((-10.0, 0.0, 0.89), Euler((math.radians(90), 0, math.radians(-90)))),
    "q34":   ((7.07, -7.07, 0.89), Euler((math.radians(90), 0, math.radians(45)))),
}
```

For head sheets, put the camera's Z at eye height (about 1.66 m for Jack) and use a
small `ortho_scale`. For perspective head shots use `lens` 85-100 mm at 1.5-2 m
distance. That flatters faces the way portrait photography does, and it matches how
most character art is presented.

### 8.4 Lighting for evaluation (not for beauty)

Use the same fixed rigs every time so renders are comparable:

1. **Clay/form light:** grey material (albedo 0.18 linear, roughness 0.5), one key
   light 45° up and 45° to the side, a weak fill, no environment colour. This shows
   primary/secondary forms honestly.
2. **Silhouette:** Workbench engine, flat lighting, single black colour, rendered
   with a transparent background and composited onto white (8.6).
3. **Lookdev:** a neutral HDRI or a three-point rig (key, fill, rim) plus one small
   light for eye highlights, as professional presentation does (Evelyn Wang
   breakdown: HDR + eye-sparkle light + rim light).
4. **Torture lights:** top light, under light, backlight. Bad forms and bad SSS show
   immediately.

Relevant API:
- `scene.render.engine` (`'BLENDER_EEVEE'`, `'BLENDER_WORKBENCH'`, `'CYCLES'`;
  engine enum items depend on the build).
- `scene.display.shading.light` (`'STUDIO'/'MATCAP'/'FLAT'`).
- `scene.display.shading.color_type` (`'MATERIAL','OBJECT','SINGLE',...`).
- `scene.display.shading.single_color`, `scene.display.shading.show_cavity`,
  `scene.render.film_transparent`.

### 8.5 Rendering the comparison sheet

The procedure:
1. For each view: set the camera, render (`bpy.ops.render.render(write_still=True)`
   after setting `scene.render.filepath`), save.
2. Render the same view with only the reference plane visible, or load the reference
   image already cropped to the same framing.
3. Composite a sheet with numpy: one row per view (reference | render | 50 % overlay |
   difference). Blender bundles numpy, so no new dependency.

```python
import bpy, numpy as np

def load_rgba(path):
    img = bpy.data.images.load(path, check_existing=False)
    w, h = img.size
    px = np.empty(w * h * 4, dtype=np.float32)
    img.pixels.foreach_get(px)
    bpy.data.images.remove(img)
    return px.reshape(h, w, 4)           # note: row 0 is the BOTTOM of the image

def save_rgba(arr, path):
    h, w, _ = arr.shape
    img = bpy.data.images.new("sheet", w, h, alpha=True)
    img.pixels.foreach_set(arr.astype(np.float32).ravel())
    img.filepath_raw = path
    img.file_format = 'PNG'
    img.save()
    bpy.data.images.remove(img)

def sheet_row(ref, ren):
    """ref and ren must be the same size (render at the reference's resolution)."""
    overlay = 0.5 * ref + 0.5 * ren
    diff = np.abs(ref - ren); diff[..., 3] = 1.0
    return np.concatenate([ref, ren, overlay, diff], axis=1)

def greyscale(a):                       # Rec. 709 luminance
    y = 0.2126 * a[..., 0] + 0.7152 * a[..., 1] + 0.0722 * a[..., 2]
    out = a.copy(); out[..., 0] = out[..., 1] = out[..., 2] = y
    return out

def flip(a):
    return a[:, ::-1, :].copy()

def squint(a, factor=16):               # cheap blur: downsample then upsample
    h, w, _ = a.shape
    hs, ws = h // factor, w // factor
    small = a[:hs * factor, :ws * factor].reshape(hs, factor, ws, factor, 4).mean(axis=(1, 3))
    return np.repeat(np.repeat(small, factor, axis=0), factor, axis=1)
```

Rows of the final sheet:
- (a) front, side, 3/4, back: reference | model | overlay | difference;
- (b) model greyscale;
- (c) model flipped;
- (d) model squinted;
- (e) silhouettes.

Save as `renders/<character>/sheet_v###.png`, never overwriting.

### 8.6 Silhouette render

```python
def silhouette_setup(scene):
    scene.render.engine = 'BLENDER_WORKBENCH'
    sh = scene.display.shading
    sh.light = 'FLAT'
    sh.color_type = 'SINGLE'
    sh.single_color = (0.0, 0.0, 0.0)
    sh.show_cavity = False
    scene.render.film_transparent = True     # composite onto white later
```

Also render a **silhouette overlay** with the reference silhouette (threshold the
reference against its background). The **IoU** (intersection over union) of the two
masks is a single number for "how well does the shape match". Track it over versions;
it should go up. For heads, a front-view IoU above about 0.95 and a side-view IoU
above 0.93 is a good primary-form match. Below about 0.9, keep working on big shapes
and don't touch details.

```python
def mask(a, thresh=0.5):
    return a[..., 3] > thresh               # alpha of a film_transparent render

def iou(m1, m2):
    inter = np.logical_and(m1, m2).sum(); union = np.logical_or(m1, m2).sum()
    return inter / union if union else 0.0
```

### 8.7 Automated checks

Run these in a check script after every build. Print a short report and save it as
JSON next to the render.

**(a) Landmark heights and ratios**

```python
import bpy
from mathutils import Vector

def landmark_world(ob, group_name, depsgraph):
    """Average evaluated world position of the vertices in a vertex group."""
    gi = ob.vertex_groups[group_name].index
    ob_eval = ob.evaluated_get(depsgraph)
    me = ob_eval.to_mesh()
    try:
        # evaluated mesh keeps vertex groups when no topology-changing modifier
        pts = [ob_eval.matrix_world @ v.co for v in me.vertices
               if any(g.group == gi for g in v.groups)]
    finally:
        ob_eval.to_mesh_clear()
    return sum(pts, Vector()) / len(pts)

def check_heights(ob, targets_frac, stature, tol):
    dg = bpy.context.evaluated_depsgraph_get()
    report = {}
    for name, frac in targets_frac.items():
        g = "LM_" + name
        if g not in ob.vertex_groups:
            continue
        z = landmark_world(ob, g, dg).z
        err = z / stature - frac
        report[name] = {"z_m": round(z, 4), "target_m": round(frac * stature, 4),
                        "err_pct": round(err * 100, 2), "ok": abs(err) <= tol}
    return report
```

Note: if a modifier changes topology (e.g. Subdivision Surface), the vertex-group
lookup on the evaluated mesh still works, because Blender interpolates groups onto new
vertices. But averaging then includes extra vertices. For exact results, read
positions from the base mesh with shape keys/armature applied via
`ob.evaluated_get()` with the subdivision modifier temporarily disabled
(`mod.show_viewport = False`), or use landmark empties.

**Ratios to check** (dimensionless, so stylised characters can have their own
target):
- stature / head height (7.5-7.75 for Jack);
- crotch height / stature (≈ 0.47);
- bideltoid / head height (≈ 2.2);
- hip / bideltoid (≈ 0.68);
- hand length / head height (≈ 0.83);
- foot / head height (≈ 1.16);
- arm span / stature (≈ 1.03);
- eye height / head height measured from the chin (≈ 0.5);
- mouth width / nose width (≈ 1.4-1.5);
- intercanthal / eye width (≈ 1.0);
- the face thirds as three numbers.

**(b) Symmetry deviation** (for the base mesh *and* for the final mesh with
asymmetry applied)

```python
from mathutils.bvhtree import BVHTree

def symmetry_report(ob, axis_x=0.0):
    """Mirror each vertex across X and measure distance to the nearest surface (mm)."""
    dg = bpy.context.evaluated_depsgraph_get()
    tree = BVHTree.FromObject(ob, dg)          # object local space, evaluated mesh
    ob_eval = ob.evaluated_get(dg)
    me = ob_eval.to_mesh()
    try:
        d = []
        for v in me.vertices:
            mirrored = v.co.copy(); mirrored.x = 2 * axis_x - mirrored.x
            hit = tree.find_nearest(mirrored)
            if hit[0] is not None:
                d.append(hit[3])
    finally:
        ob_eval.to_mesh_clear()
    d.sort()
    scale = ob.matrix_world.to_scale().x
    mm = [x * scale * 1000 for x in d]
    return {"mean_mm": sum(mm) / len(mm), "p95_mm": mm[int(0.95 * len(mm))],
            "max_mm": mm[-1]}
```

Interpretation:
- Base/neutral mesh: mean < 0.1 mm means it is truly symmetric (good for rigging).
- Final presentation mesh (head): mean ≈ 0.5-2 mm and p95 < 5 mm means natural.
- Mean < 0.2 mm means a dead, mirrored look.
- Mean > 3 mm means check for a mistake, unless it is a deliberate wound or deformity
  (the zombie).

**(c) Other useful automated checks**
- **Shape keys present and named exactly** (our ARKit rule):
  `ob.data.shape_keys.key_blocks` names against the list of 52.
- **Albedo range:** sample the base-colour textures. Flag pixels darker than 0.02 or
  brighter than 0.9 (linear) on skin and cloth (5.1, 4.5).
- **Roughness variation:** the standard deviation of the roughness map on skin should
  be > 0.05. A constant map is the "uniform roughness" tell.
- **Eye checks:**
  - eyeball radius ≈ 12 mm;
  - cornea apex 14-18 mm in front of the lateral orbital rim landmark (if you store
    one);
  - interpupillary distance 62-66 mm;
  - the two gaze vectors converge in front of the face (if they are parallel, they
    look at infinity).
- **Contact:** ray cast (`ob.ray_cast(origin, direction)` in object space, or
  `BVHTree.ray_cast`) from the upper lip downward. The closed-mouth distance to the
  lower lip should be about 0-0.3 mm. Do the same from the upper lid to the lower lid
  for a blink.
- **Floor contact:** the minimum Z of the shoes is 0 ± 2 mm.
- **Silhouette IoU against the reference** (8.6), tracked per version.
- **Head-on-body check:** for heads built alone (like the avatar), the script places
  them on the 1.78 m guide and renders a full-figure thumbnail. This catches oversized
  heads.

### 8.8 Encoding stylisation as numbers

Write the style as explicit multipliers relative to the realistic table, so the
whole cast stays consistent:

```python
STYLE_BIOSHOCK_REALIST = {
    "head_scale": 1.00,      # realistic head size
    "hand_scale": 1.08,      # slightly bigger, more readable hands (first person)
    "jaw_width": 1.05,       # a bit heavier jaw / brow for period masculinity
    "brow_ridge": 1.10,
    "shoulder_width": 1.03,
    "detail_freq_max": "medium",  # tertiary detail kept moderate, painterly
}
STYLE_DISHONORED_LIKE = {"face_length": 1.10, "cheekbone_prominence": 1.25,
                         "hand_scale": 1.20, "jaw_width": 1.10}
```

The check script then compares ratios to *realistic × style*, not to raw realism.

### 8.9 Workflow rules for scripts

- **One script builds, a second script checks, a third renders the sheet.** Never
  mix building and checking: the checker must be independent.
- **Every number in a build script cites its source** in a comment (e.g.
  `# 1.3 table, ANSUR II scaled` or `# measured from ref_front_03.png`).
- **Save numbered versions** before each change (`*_v###.blend`). Keep every sheet
  image in a folder per character, so you can scroll through the history.
- **Change one thing per pass**, and write in the commit/log what you expected to
  improve and what the sheet showed.
- **Reference images:** only use images we are allowed to use as reference, never
  ship them, and **never copy game assets**. Reference is for looking, not for tracing
  meshes or textures into our models.

---

## 9. Sources and further study

Proportions and measurements
- Wikipedia – Body proportions: https://wikipedia.com/wiki/Body_proportion
- Making Comics – standard proportions of the human body: https://makingcomics.com/2014/01/19/standard-proportions-human-body/
- Body-scan study of Vitruvian proportions (PMC7284298): https://pmc.ncbi.nlm.nih.gov/articles/PMC7284298/
- NCSU Ergonomics Center – ANSUR II anthropometry summary tables: https://ergocenter.ncsu.edu/wp-content/uploads/sites/358/2026/02/01-Anthropometry-Summary-Tables.pdf
- DTIC Army anthropometry report (full percentile tables): https://apps.dtic.mil/sti/pdfs/AD0743465.pdf

Head and face
- Fine Art Tutorials – Loomis method: https://finearttutorials.com/guide/loomis-method/
- Proko – How to draw the head from any angle: https://www.proko.com/course-lesson/how-to-draw-the-head-from-any-angle
- Jeff Searle – divided ball and plane method: https://jeffsearle.blogspot.co.za/2015/09/the-divided-ball-and-plane-method.html
- Portrait Artist Forum – Asaro head: https://list.portraitartistforum.com/showthread.php?p=52567
- Proko – Eyes, anatomy and structure: https://www.proko.com/how-to-draw-eyes-structure/
- Wacom – How to draw eyes: https://wacom.com/en-ca/discover/draw/how-to-draw-eyes
- StatPearls – Eyelid anatomy: https://www.ncbi.nlm.nih.gov/books/NBK482304/
- AAO EyeWiki – Exophthalmometry: https://eyewiki.aao.org/Exophthalmometry
- Proko – Nose anatomy and structure: https://www.proko.com/course-lesson/how-to-draw-a-nose-anatomy-and-structure
- NIH Elements of Morphology – anatomy of the nose: https://elementsofmorphology.nih.gov/anatomy-nose.shtml
- Facial-canon validity studies: https://pubmed.ncbi.nlm.nih.gov/10096619/ ; https://head-face-med.biomedcentral.com/articles/10.1186/s13005-015-0064-y
- Comparative facial anthropometry (Farkas-citing): https://pmc.ncbi.nlm.nih.gov/articles/PMC9029890 ; https://pmc.ncbi.nlm.nih.gov/articles/PMC8783922
- Procedural CG eye meniscus patent: https://patents.google.com/patent/US9269185
- Reallusion – tear line shader: https://manual.reallusion.com/Character-Creator-4/Content/ENU/4.0/15_Digital_Human_Shader/Eyes/Digital-Human-Tearline-Shader.htm
- 80 Level – realistic eyes tutorial (caruncle/meniscus chapter): https://80.lv/articles/tutorial-creating-realistic-eyes

Folds and clothing
- Proko – review of the 7 folds: https://www.proko.com/lesson/a-review-of-the-7-folds
- Bridgman, *Drawing the Draped Figure* (Dover synopsis): https://test.blackwells.co.uk/bookshop/product/Drawing-the-Draped-Figure-by-George-B-Bridgman/9780486418025
- Swinton's Art – 7 kinds of folds: https://swintonsart.com/post/7-kinds-of-fabric-folds-that-are-good-for-painting
- Knit folding geometry (arXiv 2408.08409): https://arxiv.org/abs/2408.08409

Life, gesture, stylisation
- Proko / Michael Hampton – gesture: https://www.proko.com/course-lesson/what-you-need-to-know-about-gesture
- Hampton, *Figure Drawing: Design and Invention* (text): https://archive.org/download/michael-hampton-figure-drawing-design-an/Michael_Hampton_Figure_Drawing_Design_an_text.pdf
- Scott Eaton: https://www.scott-eaton.com/
- Mitchell, Francke, Eng – Illustrative Rendering in Team Fortress 2 (SIGGRAPH 2007): https://www.advances.realtimerendering.com/s2007/Mitchell-IllustrativeRenderingInTF2(Siggraph07%20Course%20Notes).pdf
- Valve GDC 2008 – Stylization with a Purpose: https://cdn.steamstatic.com/apps/valve/2008/GDC2008_StylizationWithAPurpose_TF2.pdf
- Mori – The Uncanny Valley (IEEE Spectrum translation): https://spectrum.ieee.org/the-uncanny-valley
- Creative Bloq – 10 ways to bring 3D character art to life: https://www.creativebloq.com/3d-tips/ten-ways-to-bring-your-3d-character-art-to-life-123821
- Creative Bloq – 18 tips for game character models: https://www.creativebloq.com/how-create-character-models-games-18-top-tips-9113050
- Bethesda – Dishonored 2 character art gallery (Mitton): https://bethesda.net/en-US/news/dishonored-2-character-art-gallery
- BioShock art style: https://tech4gamers.com/bioshock-art-deco ; https://whatculture.com/amp/gaming/art-perspective-bioshock-art-deco ; https://www.creativeuncut.com/art_bioshock_c.html ; https://gamebanshee.com/4d8f
- BioShock Wiki – Jack: https://bioshock.fandom.com/wiki/Jack

Likeness breakdowns
- 80 Level – Nailing likeness in Maya/ZBrush: https://80.lv/articles/nailing-likeness-in-maya-zbrush
- 80 Level – Evelyn Wang likeness: https://80.lv/articles/creating-likeness-in-3d-evelyn-wang-from-everything-everywhere-all-at-once
- 80 Level – Christian Bale portrait: https://80.lv/articles/christian-bale-s-portrait-imagined-in-3d-with-zbrush
- 80 Level – Realistic portrait (Lupita Nyong'o): https://80.lv/articles/making-a-realistic-looking-portrait-in-zbrush-marmoset-toolbag

Colour and skin
- Gurney Journey – relative colour temperature on skin tones: https://gurneyjourney.blogspot.com/2017/07/relative-color-temperature-on-skin-tones.html?m=0
- 1854 painting manual (three tonal zones): https://digi.ub.uni-heidelberg.de/diglit/day1854/0032
- Artists Network – fleshtones and colour temperature: https://artistsnetwork.com/art-techniques/fleshtones-and-color-temperature
- Xiao et al. 2017, facial skin colour: https://eprints.whiterose.ac.uk/id/eprint/100718/7/Xiao_et_al-2017-Skin_Research_and_Technology.pdf
- Skin colour homogeneity and perceived age/health in men: https://pubmed.ncbi.nlm.nih.gov/22044626/

Books (not online; buy/borrow): Loomis *Drawing the Head and Hands*, *Figure Drawing
for All It's Worth*; Bridgman *Constructive Anatomy*, *Drawing the Draped Figure*;
Hogarth *Dynamic Anatomy*, *Dynamic Wrinkles and Drapery*; Hampton *Figure Drawing:
Design and Invention*; Zarins *Anatomy for Sculptors*, *Form of the Head and Neck*;
Gurney *Color and Light*; Farkas *Anthropometry of the Head and Face*.

Caveats on sourcing:
- The three-band face colour scheme is widely taught and attributed to Gurney, but
  his original "colour zones" post/page could not be fetched while this was written.
  The principle is backed by older painting manuals and his temperature post. Verify
  against his book.
- Face mm values are typical published ranges, not one single table.
- † rows in 1.3 are derived (±2 cm).
- Overwatch notes are general industry knowledge, without a single cited talk.
