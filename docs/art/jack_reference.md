# Jack - master visual reference (BioShock, 2007 / BioShock Remastered, 2016)

Written 2026-12-12. Purpose: give the modeller / texture artist everything that the **official** sources say
and show about Jack, and about how BioShock's people are designed, so our own Jack model fits the game.

Rules used for this document

- Only official material counts as a reference for Jack's look: the game's own textures, models, videos and
  screenshots (BioShock 2007, BioShock Remastered / The Collection 2016, Burial at Sea Episode 2 2014),
  2K/Irrational press screenshots, the free 2K art book *BioShock: Breaking the Mold* (2007), the in-game
  Director's Commentary videos, and work published by the game's own artists. Fan wikis were used **only to find
  where official images live**; each such image is marked "located via wiki" with its original source.
- Every picture is saved under `research/jack_refs/` (git-ignored, never published). Nothing here is to be
  copied into our model: we build our own meshes and textures that match the *description*, not the pixels.
- Quotes from copyrighted text are not reproduced; everything is described in my own words.

---

## 0. The short version (read this if nothing else)

**Our current Jack has the wrong colours.** `tools/jack/jack_model.py` and `README.md` give him a *dark navy/grey*
sweater and dark slicked-back hair. Every official source that shows the sweater shows it **light: an undyed
cream / oatmeal Aran (cable-knit) wool sweater**. That single change matters more than any amount of detail.

Jack in one paragraph: a tall (passport: 6 ft 2 in / 1.88 m), fit young white man who looks about 24, with a
plain, broad, "everyman" face, short brown hair cut short at the sides and combed back/side-parted on top, and
fair, slightly ruddy skin. He wears a **bulky cream cable-knit roll-neck (turtleneck) fisherman's sweater** with
thick ribbed cuffs, hem and collar, **charcoal-grey flat-front wool trousers** with a pressed crease, and
**two-tone "spectator" wingtip shoes** (dark toe cap/heel, pale middle). On the inside of each wrist, just above
the wrist crease, is a **small band of dark, faded chain-link tattoo**. No watch, no ring, no jacket, no hat.
He is clean and civilian compared to everyone in Rapture: he is the outsider who fell out of the sky.

---

## 1. Reference images saved

All paths are relative to `D:\Steam\steamapps\common\BioShock Remastered\co-op mod\research\jack_refs\`.
Reliability scale: **A** = the game's own asset / official 2K release, unaltered; **B** = official asset shown
through someone else's render or capture (content official, lighting/pose not); **C** = official but early,
cut, or contradicted elsewhere; **D** = not official (none saved).

### 1.1 Jack himself

| File | Source URL | What it shows | Reliability |
|---|---|---|---|
| `located_via_wiki/Jack_Hands.jpg` | https://static.wikia.nocookie.net/bioshock/images/7/7d/Jack_Hands.jpg (wiki credits The Rapture Archives render of the BioShock 2007 first-person arm model) | **BioShock 1 first-person arms**, both hands, palm-up and palm-down. Cream/oatmeal cable-knit sleeves, turned-back ribbed cuffs, chain tattoo on the inner (palm-side) wrist, hairy back of hand. The single best reference for sleeves, cuffs, tattoo and hands. | B (official model + texture, third-party render) |
| `located_via_wiki/BioShock-R-hands-normal.jpg` (+ `-enrage`, `-beez`) | https://www.artstation.com/artwork/nBgZE (Scott Army, artist on BioShock: The Collection; 2K + Blind Squirrel logos on the image) | **Remastered first-person arms** by the remaster's own artist: same cable-knit sleeve with a deep turned-back rib cuff, more detailed skin (veins, tendons, arm hair), small dark chain tattoo on the wrist. Enrage/Insect Swarm variants show plasmid skin. | A (artist's own portfolio render of the shipped asset) |
| `located_via_wiki/Jack_s_Hands_Prototype.jpg` | wiki credits http://www.shawnrobertson.com/ (Shawn Robertson, BioShock animation/art lead) | **Prototype** first-person hands with texture sheet: cable-knit and rib-knit sleeve swatches in oatmeal, hands with no tattoo yet. Shows the sweater was cream/oatmeal from the start. | C (early, unused) |
| `located_via_wiki/Jack_1.jpg` | https://static.wikia.nocookie.net/bioshock/images/0/0e/Jack_1.jpg (wiki category "Burial at Sea Model Renders"; model from BaS Episode 2 game files) | **The only full-body official Jack model** (Burial at Sea Ep. 2, Irrational 2014), A-pose: cream Aran roll-neck, charcoal slacks, two-tone wingtips. | B (official model, third-party render) |
| `located_via_wiki/Jack_2.jpg` | https://static.wikia.nocookie.net/bioshock/images/0/0a/Jack_2.jpg | Close-up of the BaS Jack head: light-brown side-parted hair, green-grey eyes, soft round face, roll-neck collar. Face is never seen clearly in-game. | B, and C for the face (unseen in play; differs from BioShock 1's photo) |
| `located_via_wiki/Jackhijack.PNG` | https://static.wikia.nocookie.net/bioshock/images/8/88/Jackhijack.PNG (BaS Ep. 2 screenshot) | Jack from behind walking down the plane aisle: chunky cable-knit cream sweater, rolled collar, short dark-brown hair, grey trousers. | A (official game, in-engine) |
| `located_via_wiki/Jackrescue.PNG` | https://static.wikia.nocookie.net/bioshock/images/9/94/Jackrescue.PNG (BaS Ep. 2 ending vision) | Jack from behind at the lighthouse: cream roll-neck cable sweater, short brown hair, tapered neck. Best back view of shoulders/neck. | A |
| `located_via_wiki/Passport_diffuse.png`, `Jack_Passport.jpg` | wiki: BioShock 2007 texture (unused in play) | Passport page: name **Jack Wynand**, born **Sept. 1, 1936**, **Overlook, Kansas**, height **6 ft 2 in**, hair **brown**, eyes **brown**, photo. | A (game texture) |
| `located_via_wiki/Jack_Ryan_Portrait.png` | wiki: BioShock 2007 texture (passport / "Would you kindly" board photo) | Black-and-white ID photo of Jack: short dark hair with a little wave on top, thick dark brows, broad face, strong jaw, full lower lip, slight chin dimple; shaggy collar (sweater). | A (game texture) |
| `located_via_wiki/Jack_s_Family_Photo.png`, `Jack_Wallet.jpg` | wiki: BioShock 2007 textures (wallet seen in the plane intro) | Wallet and the "family" photo: "Jack" in the middle between an older woman and an older man in braces/suspenders. The wiki notes the middle man is Irrational lead designer Bill Gardner, and his wife has said he was the basis for Jack's look. | A (texture), likeness note C (second-hand) |
| `located_via_wiki/Jack_security.png`, `Security_Jack_1.jpg` | wiki: BioShock 2007 textures (security-camera photos on Ryan's board) | Grainy security-camera stills of Jack in the Kashmir Restaurant and the Medical Pavilion: **light, bulky knit roll/high-neck sweater**, short dark hair. | A |
| `located_via_wiki/Would_You_Kindly.png`, `Jack_Surveillance.png` | wiki: BioShock 2007 screenshots | Ryan's office board with Jack's photos. | A |
| `located_via_wiki/PlaneGiftTag_Diff.png` | wiki: BaS Ep. 2 texture | The gift tag "To Jack, with love, from Mom & Dad... Would you kindly not open until 63°2'N 29°55'W". Story prop. | A |
| `located_via_wiki/Baby_Jack.JPG`, `CognitiveConversion.png`, `Lab_Photo.png`, `Jack_s_Home_Photo.jpg` | wiki: BioShock 2007 / BaS textures | Story photos (baby Jack with Tenenbaum/Suchong, conditioning blackboard, lab, fake farm house). Mood only. | A |
| `located_via_wiki/Bio2_Siren_Alley_Pumping_Station_5_Jack_Paintings.png` | wiki: BioShock 2 screenshot | BioShock 2 paintings of Jack's deeds, incl. a wrist about to be injected. Mood only. | A (different game) |
| `located_via_wiki/Howniceofthem.JPG` | wiki: *BioShock 2D* mobile game | Tiny sprite: Jack with dark hair and a beige vest over the sweater. Low value. | C |
| `official_steam_store_screenshots/steam_app7670_0000002515...jpg` | https://store.steampowered.com/app/7670 (official store screenshots) | **In-game BioShock 1 first-person**: left forearm holding the grenade launcher; vertical rib/cable knit sleeve, turned-back cuff, chain tattoo visible on the wrist above the cuff. | A |
| `official_steam_store_screenshots/steam_app7670_0000002511...jpg` | same | Right hand holding the wrench: tattoo links visible on the side of the wrist; skin tone in Rapture lighting. | A |
| `official_steam_store_screenshots/steam_app7670_0000002513...jpg` | same | Jack's own sleeve (cuff + forearm) and hand in the foreground at floor level in teal light. | A |
| `official_steam_store_screenshots/steam_app7670_0000002517...jpg` | same | Electro Bolt hand (plasmid glow covers the skin). | A |
| `crops/steam7670_2515_wrist_chain_tattoo_and_sleeve_crop.png` | made from the screenshot above | 2x crop of wrist, tattoo and cuff. | A (crop) |
| `crops/steam7670_2511_wrench_hand_wrist_tattoo_crop.png` | made from the screenshot above | 2x crop of the wrench hand and wrist tattoo. | A (crop) |
| `game_video_stills/WouldYouKindly_f000024.jpg`, `_f000040.jpg` | game file `ContentBaked/pc/BinkMovies/WouldYouKindly.bik` | Sepia montage: Jack's two first-person hands crackling with Electro Bolt in front of a Gatherer's Garden. Hand/finger proportions. | A |
| `game_video_stills/WouldYouKindly_f000106/166/256/276.jpg` | same | Montage frames (bathysphere, Ryan's board). Mood. | A |

### 1.2 BioShock's art direction (style references)

| File | Source URL | What it shows | Reliability |
|---|---|---|---|
| `artbook_BreakingTheMold_2K_free_2007.pdf` | https://archive.org/details/bio-shock-breaking-the-mold (re-host of the free 2K PDF released Aug 2007; announced e.g. at https://www.destructoid.com/free-downloadable-bioshock-artbook-breaking-the-mold/ ) | The whole free art book (foreword by Ken Levine, Logo, Enemies, Big Daddies, Little Sisters, Machines, Weapons, Environments). **Jack does not appear in it.** | A |
| `artbook_BreakingTheMold_ocr_text.txt` | same item, OCR text | Machine-read text of the book (noisy). | A (text) |
| `artbook_pages/obj00101_2408x3008.jpg` | page images pulled out of the PDF | Splicer concepts: tuxedo splicer, surgeon with goggles, "Atlas Astros" football player, emaciated woman in green tea dress, hook-handed dancer. | A |
| `artbook_pages/obj00106_2408x3008.jpg` | same | Splicer concepts: green-dress hook woman with stitched face, waders fisherman, pinstripe-suit man, nurse in pale dress, widow in fur-collar coat and veil. | A |
| `artbook_pages/obj00171_2408x3008.jpg` | same | **Sander Cohen character sheet** with the artist's notes (makeup, wet greasy face, waxed moustache, silk shirt, cravat, two-tone shoes, rips). The clearest example of how Irrational briefed a human character. | A |
| `artbook_pages/obj00166..., obj00176...` | same | Fat splicer / Houdini-type body studies; Big Daddy, Little Sister pages follow (obj00199-00287). | A |
| `artbook_pages/obj00391...obj00446` | same | Environment paintings: underwater city, flooded corridors, neon, Art Deco interiors - the lighting palette. | A |
| `official_2k_site_screenshots/2kgames_bioshock_screenshot_01..22_xl.jpg` | archived http://www.2kgames.com/bioshock/html/screenshots/screenshot_NN_xl.jpg (via web.archive.org) | 2007 press screenshots: splicers (surgeon in mask, leather-helmet football splicer with shoulder pads), Big Daddies, Little Sisters, Fort Frolic, Arcadia, "Happy New Year 1959" party. Some show Jack's hand/sleeve. | A |
| `official_steam_store_screenshots/steam_app409710_*.jpg` | https://store.steampowered.com/app/409710 | Remastered screenshots (Fort Frolic theatre, Welcome Center, Big Daddy cinematic, lighthouse, Gatherer's Garden). | A |

### 1.3 Game videos checked

Folder `ContentBaked/pc/BinkMovies/` (read-only). Blender's built-in FFmpeg reads the old Bink 1 files (`BIKi`)
but **not Bink 2** (`KB2j`); no other video tool is installed, so the Bink 2 files could not be opened.

| File | Format | Jack visible? |
|---|---|---|
| `PlaneSequence.bik` (+ `_deu/_esp/_fra/_ita`) | Bink 2, could not open | **Yes** - the opening plane scene, first person: Jack's hands, the cigarette, the wallet with the family photo and the gift. The subtitle file `Planesequence_CHN.srt` puts the spoken lines at 0:03.5-0:27.4, so the hand shots are in roughly the first 30 seconds. **Highest-value unchecked source**: take stills in-game or from a Bink 2 capable tool. |
| `SavedGatherers.bik` | Bink 2, could not open | **Yes** - "good" ending: old Jack's hand held by his grown daughters. The wiki notes the chain tattoo is drawn about half as big here as on the first-person arms. |
| `HarvestedGatherers.bik` | Bink 2, could not open | "Bad" ending: Jack is not clearly seen. |
| `WouldYouKindly.bik` | Bink 1, stills saved | First-person hands with Electro Bolt, sepia. |
| `attractMovie.bik` | Bink 1, sampled every 2 s | The CG attract trailer (ocean, Rapture skyline, a woman, a Little Sister, a Big Daddy). No Jack. Good mood reference. |
| `AddContent1-4.bik` | Bink 1, sampled | Trailer/extra montages. No Jack seen. |
| `DC_*.bik` (Director's Commentary, Remastered) | Bink 2 video; subtitles read | Ken Levine and Shawn Robertson talk about the art; see section 3. |
| `CombatComic`, `DecoyComic`, `ElectricComic`, `Plasmid*Training` | Bink 2 / not checked | Plasmid training cartoons show a stylised 1950s cartoon man, not Jack. |

---

## 2. Jack himself

### 2.1 Who he is (for intent, not for looks)

- In the fiction he is Andrew Ryan's son, grown fast in a lab (by age one he had "the musculature of a fit
  nineteen-year-old", per Suchong's audio diary) and sent to the surface with false memories. He *believes* he is
  Jack Wynand, a 24-year-old Kansas farm boy, born 1 Sept 1936. In 1960 he looks like a young man of
  **about 22-26**.
- The design idea is an **everyman**: the player looks through his eyes, so he must be plain, likeable,
  unremarkable. His only "story" marks are the chain tattoos (obedience - "would you kindly") and his very
  ordinary, home-knitted sweater (a boy whose mother sent him off with a present).
- Ken Levine has said (per the wiki, citing a since-unavailable tweet) that the sweater came from a jumper worn
  by a team member, Dorian Hart. The wiki also says (citing Amanda Gardner) that designer Bill Gardner's looks
  were used for Jack, and the family photo uses his likeness.
- Nate Wells (art director/lead artist) recorded Jack's opening line, per Levine in the Director's Commentary.

### 2.2 Body

| Item | Best estimate | Source / reasoning |
|---|---|---|
| Height | **1.88 m (6 ft 2 in)** | Passport texture |
| Build | Fit, athletic but not a bodybuilder; "fit nineteen-year-old" musculature; broad shoulders, flat stomach | Suchong diary; BaS model; first-person arms are thick-wristed |
| Head heights | **7.5 heads** (head about 25 cm crown-to-chin) | Realistic adult male; BaS model measures about 7.3-7.6 in the A-pose render |
| Shoulder width (outside of deltoids) | about **2 head-widths**, ~46-50 cm, plus 1-2 cm sweater bulk each side | BaS render |
| Neck | Fairly thick and short; hidden by the roll-neck | BaS render, ID photo |
| Hands | Large, broad palms, long fingers, square short nails, pink-peach skin, visible hair on the back of the hand and forearm, knuckle redness, prominent tendons/veins in the Remastered version | BS1 arms, Remastered arms |
| Wrists | Thick, squared; the tattoo wraps the wrist 2-4 cm above the crease | BS1 arms |

### 2.3 Head and face

There are **two official faces**, and they disagree:

| Feature | BioShock 1 photo texture (passport / board / security cam) | Burial at Sea model (2014, never clearly shown in play) |
|---|---|---|
| Hair colour | **Dark brown** (passport says brown) | **Light / ash brown** |
| Eyes | **Brown** (passport) | **Green-grey** |
| Face shape | Broad, square-ish, strong jaw, slight chin dimple | Rounder, softer, fuller cheeks, small chin |
| Brows | Thick, dark, fairly straight, low over deep-set eyes | Medium, slightly arched, light brown |
| Nose | Straight, medium, slightly broad tip | Straight, medium-broad, rounded tip |
| Mouth | Full lower lip, neutral | Full lips, slightly downturned |
| Ears | Medium, close to head | Medium, slightly sticking out |
| Hair style | Short back and sides, a little longer on top with a slight wave, pushed up/back | Short back and sides, longer top combed back and **side-parted on his left**, light pomade sheen |
| Skin | Fair | Fair with ruddy cheeks/nose, light freckling/pore texture |

**Recommendation:** use the BioShock 1 facts (we are modding BioShock 1): **brown hair, brown eyes**, a broad
pleasant "1950s Kansas farm boy / college athlete" face, square jaw, thick brows, short side-parted hair
combed back with a little lift at the front (a 1958-1960 "Ivy League" / short pomp cut: 1-2 cm at the sides,
5-7 cm on top). Keep it **our own face** (no copying the photo or the BaS mesh), plain and handsome-ish, not a
movie-star face, not a cartoon. Clean shaven. Skin: fair Northern-European with warm, slightly ruddy undertone.

### 2.4 The chain tattoos

What the official arm models show:

- **Where:** on **both wrists**, wrapping the wrist like a bracelet, **2-4 cm above the wrist crease**, i.e. on
  the bare skin between the hand and the sweater cuff. In BioShock 1 it is clearest on the **inner (palm) side**;
  in the Remastered screenshots links are also visible on the outer/side of the wrist. The back of the hand has
  no tattoo.
- **Design:** a single row of **interlocking chain links**, alternating face-on links (an outlined rounded
  rectangle / oval with an open centre) and edge-on links (a short thick bar), like a real steel chain drawn
  flat. Around 4 links are visible across the inner wrist (so roughly 8-10 links all the way round).
- **Size:** each face-on link about **12-15 mm long and 7-8 mm wide**, outline thickness about **2 mm**.
  The band is about 1.2-1.5 cm tall (measured across the arm). (Wiki: the ending video draws them about half
  this size; follow the first-person size.)
- **Colour/age:** BioShock 1: an old, slightly blurred **dark blue-green / teal ink** (like aged India ink,
  roughly sRGB #2F5A50 on skin), soft edges, sitting *in* the skin (skin texture shows through). Remastered: almost
  **black with a blue-green tint**, sharper but still slightly faded.
- **Story use:** the first plasmid injection goes into this tattoo; it is the obedience symbol. It must be
  readable at a glance in first person and at close range in third person.
- For our model: design our own chain motif with these proportions; put the tattoo on a straight UV island
  around the wrist that does not cross a seam (see `03_texturing_shading.md`).

### 2.5 Clothing

**Sweater (the key garment)**

- **Type:** a heavy hand-knit **Aran / fisherman's sweater** in **undyed cream/oatmeal wool**.
- **Pattern** (BaS model, BS1 sleeve texture): vertical panels. Down the front: a centre panel of large braided
  cables, flanked by twisted rope cables and narrow moss/seed-stitch columns; on the sleeves: rope cables and
  vertical rib columns running wrist-to-shoulder. Cable relief is deep (3-6 mm), so it shows in silhouette and
  in normal maps.
- **Colour:** cream to oatmeal, warm. Lit samples from the official images: BioShock 1 sleeve about
  **#B69F7B** (warm oatmeal in the render light); BaS body about **#ADA591** in grey studio light. A sensible
  albedo is **about #CFC3A6 (light oatmeal)** with darker grime in the recesses. Remastered renders under dim
  light read as greyer oatmeal. **Not navy, not dark grey, not brown.**
- **Neckline:** a **roll-neck / turtleneck**, folded over once, about **6-8 cm tall** when folded, loose, ribbed
  (BaS model, ending screenshot, security photos all show a high, thick neck).
- **Fit:** loose, boxy, comfortable; drops slightly off the shoulder line; length to the **top of the hips**,
  covering the belt; body slightly blouses above a ribbed hem band (~6-8 cm deep) that pulls in.
- **Sleeves/cuffs:** long sleeves; **deep ribbed cuff turned back once** (about 6-8 cm visible fold) so the
  sleeve ends at or a little above the wrist bone and **the tattoo is always uncovered**. The first-person
  sleeve bunches into soft folds at the forearm.
- **Wear:** in first person it is clean, lightly pilled wool with some grime in the knit; no rips or blood baked
  in. Wool fuzz should catch rim light.
- **Shirt underneath:** none visible in any source (the roll-neck goes straight to the skin).

**Trousers**

- **Charcoal grey wool flat-front slacks** (BaS model ~#292C2A in studio light; use albedo ~#3A3C3B), straight
  leg, **pressed centre crease**, slight break on the shoe, plain hem (no turn-up visible). Classic 1950s cut:
  higher waist than modern, roomy thigh.
- (The wiki text says "jeans" for BaS; the model and screenshots show grey slacks. Use slacks.)
- **Belt:** not visible (the sweater covers it). If modelled, a plain narrow dark-brown leather belt with a small
  brass buckle.

**Shoes**

- **Two-tone "spectator" brogue / wingtip oxfords** (BaS model): dark grey-black wingtip toe cap, heel counter and
  lace area; pale grey-white vamp/quarters; brogue perforations along the seams; low heel, thin sole.
  (Spectators were dated by 1960 - a deliberate slightly old-fashioned, small-town touch.)

**Accessories:** none. No watch, no ring, no hat, no jacket, no gloves in any official image. The plane intro
shows a cigarette, a wallet with the family photo and a wrapped present; none are worn items.

### 2.6 How each source differs

| Source | What it adds or changes |
|---|---|
| BioShock 1 first-person arms (2007) | Warm oatmeal cable-knit sleeves, rib cuff turned back, teal-green chain tattoo on the inner wrist, simple low-poly hands. Hands look slightly large for the view (normal for first-person rigs). |
| BioShock Remastered arms (2016) | Same design, much more detail: knit stitches in the normal map, deeper cuff, darker/sharper tattoo, veined skin with arm hair. Colour reads greyer in the renders. |
| BioShock 1 photos (passport, board, security cam) | Dark-brown hair, brown eyes, rugged broad face; light bulky high-neck knit sweater. |
| Plane intro / endings (BioShock 1, Bink 2 - not checked by eye) | Hands, cigarette, wallet; old Jack's hand in the good ending with smaller tattoos. |
| Burial at Sea Ep. 2 (2014) | The only full body: cream Aran roll-neck, charcoal slacks, two-tone wingtips; light-brown hair, green-grey eyes, softer face. Seen in game only from behind or in silhouette. |
| Prototype hands (Shawn Robertson) | Oatmeal cable/rib sleeves already, no tattoo yet. |
| BioShock 2D (mobile) / early trailers | Dark hair and a beige vest over the sweater. Not canon for 2007; ignore. |

---

## 3. BioShock's character art style

### 3.1 What the developers said (Director's Commentary, in the Remastered game files; in my own words)

- The game had no visual style until Ken Levine saw a famous all-Art-Deco building complex while on holiday,
  shot doorknobs and light fixtures with disposable cameras, and gave the stack of photos to the art team.
  Art Deco was chosen partly because it is **bold, simple and geometric**, which is also cheap to build.
- Early Rapture looked like a spaceship; the team set a rule to **keep reminding the player they are under
  water** (windows onto the sea, leaks, seaweed, fish).
- The first room that "felt like BioShock" was the Kashmir Restaurant with Scott Sinclair's Atlas statue, from a
  Mauricio Tejerina concept; they spent about a month on that one room, cutting things back (it originally had
  a tram) until only the essence was left.
- **They had very few character models.** Tenenbaum and Atlas were "just splicer models"; Tenenbaum is
  shown in silhouette behind glass because they could not afford another model - and players read it as noir.
  The voice acting carried the characters; animation was done by a tiny team (one animator rigged everything).
- Characters are "a reflection of their environment": every splicer has a story told by costume.

### 3.2 What the art book shows (in my own words)

- **Splicers began as monsters and were pulled back to people.** The Enemies chapter shows early fantastical
  creatures (flayed red beasts, tentacles) evolving into **recognisable 1940s-50s citizens whose lives went
  wrong**. The final rule: a splicer must clearly have been somebody - a fisherman in waders, a surgeon, a nurse,
  a football player, a society widow, a dancer, a businessman in pinstripes.
- **Concepts are realistic figure paintings**, front-on, full-length, with notes. Proportions are normal human
  (7-7.5 heads); exaggeration goes into **damage and character**, not anatomy: stitched or burned faces,
  bandaged knees, hook hands, eye patches, plastic-surgery masks.
- **The Cohen sheet** shows the level of briefing: specific period garments (silk shirt with big collar, satin
  cravat, black dress trousers, tux with tails, satin lapels), specific materials (satin, silk, leather), specific
  surface notes ("face should be very wet and greasy", white pancake makeup, smeared lipstick, lesions on hands),
  rips at exact places, and "shape only, not texture" for a fabric rose. Lesson: **name the real garment, the
  real fabric and exactly where it is worn or damaged.**
- Little Sisters and Big Daddies went through many versions (sea slugs, chipmunk-like creatures) before the
  simple, iconic final read; Big Daddies are vintage diving suits.
- Weapons are **everyday objects modified** by desperate citizens (tape, wire, tin cans) - the same make-do
  logic applies to wear on clothes.

### 3.3 How BioShock's people look in the game (from the screenshots)

- **Stylised realism.** Realistic proportions and real-world clothes, but shapes are slightly simplified and
  pushed: big readable folds, chunky hands, heads and features a little heavy, faces with strong planes. Think
  "a painted 1950s magazine illustration made 3D", not photogrammetry and not a cartoon.
- **Textures are painted over photo sources**: clear material reads (wool, satin, leather, rubber, brass),
  baked dirt in recesses, painted highlights. Skin is often **wet and glossy**; cloth is matte with a soft sheen.
- **Palette:** mostly desaturated mid-to-dark values (teal-greens, browns, ochres, greys), with
  **saturated accents**: blood red, neon pink/green signs, warm tungsten amber, plasmid blue/orange.
- **Lighting:** dark rooms lit by **pools of warm practical light** (lamps, neon, fire) against **cold teal light
  from windows and water**; heavy bloom, haze and wet reflections. Characters are often half in shadow, so
  **silhouette and value pattern** matter more than fine detail.
- **Wear and grime:** everyone in Rapture is filthy, wet, torn and bloodied (1959 New Year's riot). Hems ragged,
  stains, bandages, masks from the masquerade party.
- **Costume design language:** 1940s-1950s fashion (Rapture was founded in 1946, so it is dressed slightly older
  than 1960): padded shoulders, double-breasted pinstripe suits, wide trousers, tea dresses with belts, fur
  collars, veiled hats, aprons and waders, leather football helmets, surgical gowns. **Each costume is an
  occupation readable in silhouette.**
- **Art Deco** shapes in everything man-made: vertical stepped forms, sunbursts, chevrons, brass trim.

### 3.4 What makes a character "fit", and what looks wrong

Fits the vibe:
- Real period garment, real fabric, believable 1950s cut (higher waists, roomier trousers, short hair).
- A big, simple silhouette with one or two strong identifying shapes (for Jack: the chunky cream roll-neck
  and pale sweater against dark trousers).
- Painterly but believable materials; visible knit/weave; dirt in the recesses; soft specular on skin.
- Values that hold up in dark, teal-and-amber lighting (a light sweater is a gift here: Jack will read as a
  bright shape against Rapture's dark rooms, exactly like Little Sisters' pale dresses).

Looks wrong:
- Modern clothes or cuts (slim jeans, hoodies, trainers, cargo pants, zips, tactical gear, logos).
- Modern hair (skin fades, undercuts, beards, man-buns).
- Smooth plastic "CG" skin, flat single-colour cloth with no weave, or perfectly clean plastic-looking fabric.
- Cartoon or chibi proportions, huge eyes, anime faces; or the opposite: noisy photoscan realism that clashes
  with the painted world.
- Over-saturated, primary colours on clothing; pure black or pure white.
- Gore on Jack himself (he is the clean outsider; damage only as a temporary effect).

---

## 4. Concept-art lessons (in my own words)

1. **Start from a real person and a real job.** Irrational stopped designing monsters and started designing
   citizens; the horror comes from the ordinary person underneath. For Jack: a real 1960 young man in his
   mother's hand-knit sweater.
2. **Simplify until it reads.** The Kashmir room, the Big Daddy and the Little Sister all got better by cutting
   back to one strong idea. Jack's idea: pale knitted sweater + dark trousers + chain on the wrists.
3. **Brief with specifics.** Name the garment, the fabric, the colour, the shine, and where it is worn.
4. **Silhouette and voice over polygons.** With few models, the team relied on silhouette, lighting and
   performance. A clear silhouette beats fine detail.
5. **Everything man-made is Deco and everything old is used.** Wear tells history; but each item's wear must
   make sense for that person.
6. **Underwater always.** Wet sheen, teal light, leaks - the world, not Jack, carries that, but his model must
   look right in it (test renders under teal + amber light).

---

## 5. Checklist

### Jack must have
- [ ] Height about 1.88 m, 7.5 heads, fit young adult build, broad shoulders.
- [ ] **Cream/oatmeal undyed wool Aran cable-knit sweater**: cable panels on body and sleeves, ribbed hem.
- [ ] **Roll-neck / turtleneck collar**, folded, 6-8 cm tall, thick.
- [ ] **Deep ribbed cuffs turned back**, sleeve ending at the wrist so the tattoo shows.
- [ ] **Chain-link tattoo band on both wrists**, 2-4 cm above the crease, alternating face-on/edge-on links,
      links 12-15 mm, dark blue-green faded ink.
- [ ] **Charcoal grey flat-front wool slacks** with a pressed crease, 1950s cut.
- [ ] **Two-tone spectator wingtips** (dark toe/heel, pale middle).
- [ ] Short **brown** hair, short sides, combed-back side-parted top; brown eyes; clean shaven; fair, slightly
      ruddy skin; plain, pleasant, square-jawed everyman face (our own design).
- [ ] Large believable hands with knuckle/tendon detail and fine arm hair.
- [ ] Visible knit texture (normal map) and wool fuzz; light grime in the knit only.
- [ ] Tested under BioShock-like lighting (dark room, teal window light, warm lamp, bloom).

### Jack must not have
- [ ] A dark navy/grey/black sweater (the current mod model - wrong).
- [ ] A crew-neck or V-neck sweater, a shirt collar, a vest, a jacket or a coat.
- [ ] A watch, rings, hat, gloves, glasses.
- [ ] Jeans, modern trainers/boots, belts with big buckles, anything with logos or zips.
- [ ] Modern haircut, beard or stubble, slicked-wet black hair.
- [ ] Tattoos anywhere else; a tattoo hidden under the cuff.
- [ ] Blood, rips or splicer damage baked into the base textures.
- [ ] Cartoon proportions or flat single-colour materials.
- [ ] Anything copied from the game's or BaS's meshes/textures (we match the description, not the asset).

---

## 6. Open questions

1. **Plane intro and ending stills.** `PlaneSequence.bik` and `SavedGatherers.bik` are Bink 2 and could not be
   opened with the tools on this PC. They are the best official views of Jack's hands, the cigarette hand
   (left in BioShock 1, right in BaS), the wallet and old Jack's tattoo. Options: capture them in-game (a
   human playing, Print Screen), or approve a Bink 2 capable tool.
2. **Exact sweater albedo in BioShock 1 and Remastered.** Renders and screenshots are all lit; the true
   texture colour is somewhere between warm cream and grey oatmeal. Reading the arm texture from the game
   files (study only, never shipped) would settle it.
3. **Tattoo all the way round or inner side only?** BioShock 1 clearly shows the palm side; Remastered
   screenshots suggest the links continue round the side. Check in-game by rotating the hands (e.g. inspecting
   with the wrench idle animation).
4. **Which face to use.** BioShock 1 (dark brown hair, brown eyes, rugged) vs BaS (light brown hair, green
   eyes, soft). Recommended: BioShock 1 facts. Needs the user's decision.
5. **Trousers:** BaS shows charcoal slacks; one wiki line says jeans. Slacks recommended.
6. **Not found:** any official Jack concept art (the free art book has none; the 174-page *Developer's Edition*
   of the art book was not available to check), any official turnaround, and any official statement of his
   build/weight beyond the passport height.
7. **Early trailers with a beige vest** (mentioned by the wiki for BioShock 2D and "the trailers"): not found in
   the trailers on disk; treat as non-canon.

---

## 7. Sources (web)

- Free art book re-host: https://archive.org/details/bio-shock-breaking-the-mold
- Art book release news: https://www.destructoid.com/free-downloadable-bioshock-artbook-breaking-the-mold/ ,
  https://kotaku.com/bioshock-breaking-the-mold-art-book-gets-reduxed-delu-5172563
- Archived 2K BioShock site screenshots: http://web.archive.org/web/2008/http://www.2kgames.com/bioshock/
- Steam store screenshots: https://store.steampowered.com/app/7670 , https://store.steampowered.com/app/409710
- Remastered hands by Scott Army: https://www.artstation.com/artwork/nBgZE
- Prototype hands (Shawn Robertson): http://www.shawnrobertson.com/
- Used only to locate official images and facts: https://bioshock.fandom.com/wiki/Jack (wiki notes on
  Bill Gardner likeness, Dorian Hart sweater, ending tattoo size)
- Fan discussion of the sweater colour (not a reference, context only):
  https://www.neogaf.com/threads/bioshock-much-ado-about-wrenches-or-fun-facts-about-jack.866810/
- Game files read (read-only): `ContentBaked/pc/BinkMovies/WouldYouKindly.bik`, `attractMovie.bik`,
  `AddContent1-4.bik`, `DC_*_INT.srt` (Director's Commentary subtitles), `Planesequence_CHN.srt`.
