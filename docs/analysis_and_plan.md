# BioShock Remastered: 4-player co-op mod, analysis and plan

Written 2026-12-11. Game build: Version.ini ChangeNumber=29852, exe timestamp 2026-12-11.
A game update can move things around in the exe. If Steam updates the game, recheck before testing.

## What the game is made of

| Part | What it is | What it means for co-op |
|---|---|---|
| `Build/Final/BioshockHD.exe` | 32-bit, 26 MB, no copy-protection wrapper. Unreal Engine 2.5 ("Vengeance"), Havok physics, FMOD sound, all compiled into one exe | Ghidra can read it directly. Our code has to be a 32-bit DLL |
| `Build/Final/BakedScripts/pc/*.U` | Compiled UnrealScript (gameplay code) | **They still contain the original script source text.** It's extracted to `research/script_source/` (about 1,500 classes) |
| `Default.ini` | Engine settings | Says *"disable IpDrv coz we have no network code"*. The network driver (IpDrv/TcpNetDriver) is not shipped |
| `ContentBaked/` (22 GB) | Maps, meshes, sounds | We don't touch it |

### Networking that's already in the game
- The engine core still has Unreal's network framework compiled in: `UNetDriver`, `UNetConnection`,
  `UActorChannel`, `UControlChannel`, `UPackageMap`, `ServerTravel`, `PlayerReplicationInfo`.
  Only the base Engine scripts (Epic's code) have `replication` blocks.
- **The BioShock gameplay scripts have none.** Out of 541 ShockGame, 500 ShockAI and 91 Scripting classes,
  not one has a replication block or a `NetMode`/`Role` check. The game was never written for multiplayer.
- The scripts call `Level.GetLocalPlayerController()` about 255 times. That's "the one player" everywhere:
  HUD, plasmids, hacking, scripted events, AI awareness.
- Good news: enemy AI picks targets as any `ShockPawn`, not just "the player" (hacked turrets and
  Hypnotized Big Daddies already fight other characters). Extra players that exist as pawns in the
  host's world can be seen, targeted and damaged by enemies.

## Two ways to build it

### A. Turn Unreal's own multiplayer back on: rejected
You'd have to write a new network driver against the engine's private C++ layout. Then you'd have to add
replication to more than 1,000 gameplay classes, and you can't recompile them because the editor/compiler
isn't shipped. Physics is Havok, which Unreal's netcode doesn't cover anyway. Not realistic.

### B. A sync mod (recommended)
This is how most co-op mods for single-player games work (e.g. Skyrim Together-style).
- Every player runs their own normal copy of BioShock. A small 32-bit DLL is loaded into the game.
- One player is the **host**. The host's game is the "real" world: enemies, doors, pickups, story.
- The DLL sends a few numbers many times a second: positions, aim, animation, health, events.
- On the host, each remote player is a real pawn the AI can see and hurt. On clients, enemies are
  puppets driven by the host's numbers, and client shots and plasmids are sent to the host to resolve.
- The DLL uses the engine's own reflection (the object/name tables every Unreal game has) to find
  classes, properties and functions **by name**. That way most of the mod doesn't depend on exact memory addresses.

## Build phases (each one is playable/testable before the next)

0. **Loader + engine access.** A proxy DLL is loaded by the game. It finds the engine's object list, name list and
   `ProcessEvent` (calling script functions) with Ghidra signatures, and writes a class/property dump.
   An in-game overlay shows "mod loaded" and an object count.
   *Test: start the game and see the overlay.*
1. **Networking + lobby.** Steam networking (friends join through the Steam overlay, no port forwarding,
   free), up to 4 players. Direct IP/LAN as a fallback for testing.
   *Test: two PCs (or two Steam accounts) see each other's ping.*
2. **See each other.** The first time, a stand-in body (the player has no third-person body in BioShock, only arms)
   walks, crouches and aims where the other player is.
   *Test: walk around Welcome to Rapture together.*
3. **Same place, same time.** The host picks the save/map, clients load it. Level changes
   (Bathysphere) follow the host. Only the host saves.
4. **Fight together.** Enemies are run by the host, puppets on clients. Damage goes from client to host.
   Enemies target the nearest/most threatening player.
5. **World state.** Doors, pickups, containers, vending machines, hacking, cameras/alarms, turrets,
   bodies, physics props, the scripted-event system (Scripting.U `Action*` classes).
6. **Per-player things.** Own health/EVE/ammo/money/ADAM/plasmids/tonics. Vita-Chambers respawn each
   player. Little Sister choice shared or voted. Audio diaries/cutscenes play for everyone.
7. **Polish.** A real player body model (our own, original), name tags, ping, desync recovery.

**Honest size:** phases 0-3 are weeks. Phases 4-6 are the hard part and take months. Big Daddies,
Little Sisters and scripted sequences will need one-by-one work.

## Feature requirements (decided by the user, 2026-12-11)

- **Steam** for connecting. Loader DLL lives in `Build/Final` (proxy for `dinput8.dll`, which the game imports).
  The game already uses Steam's flat API (`steam_api.dll`, 995 exports, including Matchmaking/Friends/Networking),
  so the mod calls the same `steam_api.dll` the game has already started up. Nothing extra to install.
- **Multiplayer menu**: a "Co-op" choice on the main menu with Host / Invite Steam friends / Join / Leave.
  BioShock's menus are Flash (Scaleform) movies in `ContentBaked/pc/FlashMovies`. First version: our own overlay menu
  drawn on top of the game (a key opens it, and it shows automatically on the main menu). Adding a real
  button inside the Flash menu can come later once we know how the menus are built. Invites use a Steam lobby
  (max 4) + `ActivateGameOverlayInviteDialog`. Accepting from the Steam friends list launches the game and joins.
- **Player bodies**: BioShock 1 has no full-body model for Jack, only first-person arms and photos. Everyone shows
  as the same body (user is fine with all looking alike). See "Player body options" below.
- **Steam name over each player's head**, visible **through walls**, so nobody gets lost. Drawn by the overlay:
  name + distance. Fades when close, and an arrow at the screen edge when the player is behind you.
- **Cutscenes / scripted sequences**: when any player triggers one, it plays for everyone at the same time.
  The host resolves the trigger and every client plays it together.
- **Boss fights**: when one starts, players who aren't in the arena are teleported to it automatically.
- **Pickups are per player ("instanced loot")**: every item in the world can be picked up once by *each* player.
  Quest/key items, upgrades (Power to the People, Gene Tonics slots, Health/EVE upgrades, weapon upgrades),
  audio diaries, Little Sister rewards and Sea Slug / ADAM gifts count for **everyone**, so nobody loses
  progression. Ammo, money and consumables are personal: each player gets their own copy of each pickup.

### Added by the user (2026-12-11, second round)
- **Inside the game's own menu if possible.** BioShock's menus are Flash (Scaleform) files. Next we'll look into
  adding a "Co-op" entry to the real main menu. If that can't be done cleanly, the F10 overlay menu stays (user OK with that).
- **Start together**: with up to 4 players in the lobby, the host picks **New Game** or **Load** in the normal menu
  and everyone's game follows into the same save/map.
- **Everyone keeps the save, anyone can host next time.** Every save and autosave in a co-op campaign is copied to all
  players. Each player's own character (health, upgrades, plasmids, tonics, inventory, money) is stored *inside* that shared save,
  so it doesn't matter who hosts the next session. Co-op campaign saves are kept apart from single-player saves.
  (Saves are files in `Documents\BioshockHD\BioShock\SaveGames`; the exact format gets checked once a save exists.)
- **Lobby finder** ("server browser"): lists public co-op sessions anywhere, plus your friends' sessions.
  Lobby types: Public / Friends only / Invite only, plus an optional **password**. *Done in v0.3.0 (lobby layer).*
  The password is checked by the host's mod (the lobby only stores "has password"; a hash is sent, never the password).
  Not bank-grade security, but it keeps strangers out.
- **Drop-in / drop-out**: players can join a session that's already being played. Plan: when someone joins mid-game, the host
  makes a quick save, sends it to them, and they load straight into the same spot (next to the host). When they leave, the
  game carries on for everyone else.
- If the **host leaves**, the session can't continue without their world. Everyone gets the latest co-op save, so any
  of them can host and continue.

## Player body options
1. **Stand-in from BioShock 1 itself (first version).** Use one of the game's own human NPC bodies (e.g. a plain
   male Rapture citizen or splicer) as the shared player body. Its animations (walk, run, crouch, hit) already work in
   the engine. Loaded from each player's own install, so nothing is copied or shipped.
2. **Our own original "Jack" model (later, recommended long-term).** Modelled in Blender to match Jack as seen in
   first person and on the plane photos (sweater, slacks, his arms), rigged to the same skeleton as option 1 so it
   reuses the game's animations. This is the only option we could ship freely.
3. Not recommended: taking BioShock 2/Infinite multiplayer characters. That needs everyone to own the other game,
   asset conversion, and carries the most legal risk.

## Suggestions (proposed, not yet decided)
- **Saves**: the host's save holds the world. Each player also keeps their own "co-op character" file (health,
  upgrades, plasmids, tonics, money, inventory), so they keep their progress in anyone's game.
- **Join in progress**: a friend can join mid-level. They load the host's map and appear at the host or the nearest Vita-Chamber.
- **Difficulty scaling** with player count (enemy health/damage), plus a host setting for **friendly fire** (default off).
- **Little Sister choice**: whoever reaches her decides, with a vote popup option. ADAM is given to everyone.
- **Downed / revive**: optional instead of instant Vita-Chamber (host setting). Vita-Chambers stay the default.
- **Hacking**: only the player hacking sees the minigame. The result (hacked turret/camera/safe) is shared.
- **Research Camera**: each player's research counts for everyone.
- **Version check**: the mod refuses to connect players whose game or mod version differs, to avoid broken syncs.
- **Achievements**: keep them working for every player (each client grants its own).
- **Text chat** in the overlay. Voice can use Steam/Discord.

## Progress
- 2026-12-11: Ghidra analysis done; engine class anchors in docs/engine_anchors.md.
- 2026-12-11: GitHub repo set up (public: research/ is git-ignored and must never be pushed). User decided features above.
- 2026-12-11: Step 1 built: dinput8.dll proxy + D3D11 overlay ("mod loaded", Steam name, fps, F8 hide). Log: Build/Final/coop/coop.log. install.bat / uninstall.bat.
- 2026-12-11: Step 1 confirmed working by user (D3D11, 2560x1440). Step 2 built (v0.2.0): F10 co-op menu, friends-only Steam lobby (max 4), invites via Steam overlay + "+connect_lobby", rich-presence Join Game, mod-version check, P2P ping. Menu key moved off F8 (BioShock QuickSave).
- 2026-12-12: v0.3-v0.9 (see git log for detail): lobby finder/passwords; engine access (GObjects/GNames/ProcessEvent
  hook, game-thread pump also from the DirectInput hooks); animated stand-in bodies (Engine.SkeletalDecoration + a
  level's splicer mesh, ~75 Unreal units per metre); "has control" = not bKillMove/bFrozen and Physics not 0/9 (the
  plane-crash intro is PHYS_None); level follow via LevelInfo.ServerTravel / NextURL; join = host SAVEGAMESCRIPTED
  CoopSync -> sent over Steam -> client LOADGAME; host saves copied to everyone (backups first); Scripting.Script
  sequences shared by label (ExecuteScript BeginState, executeFromExec, repeats blocked); quest items / audio diaries
  shared via a borrowed ActionGiveItemsToPlayer.
- 2026-12-12: v0.10.0 enemy sync (src/enemies.cpp). Findings: BioShock spawns most enemies through
  ShockAI.SpawningManager (ecology: SpawnInitialAIs + random repopulation), as generated archetype classes in package
  ShockAIClasses (e.g. SpawnedRangedAggressorPistol, super ShockAI.RangedAggressorPistol). A fresh level start is
  deterministic (same AIs, same object slots, same spots); later repopulation is random -> host authority.
  Health: ShockPawn.GetHealth(); TakeScriptedDamage(DamageType 36 STIMULUS_Scripted, amount) works (other types via
  that function do nothing); OnDamaged/OnKilled are events (seen in ProcessEvent; match by function name, subclasses
  override them). Copying an enemy: SpawningManager.SpawnScriptedAI(class, SpawnLocationLabel = my pawn's label,
  ..., bForceSpawn) then SetLocation. Targets: ShockAI.IsEnemy (native) says no for a splicer with its AI off, but
  ScriptedAttackTarget(pawn) works on it; the order can lapse after ~20 s when far away (host repeats it).
  Stand-in targets = invisible, invincible splicers with DisableAI() and no blocking, following each other player;
  destroyed on their own PreLevelSave event (called per actor before every save) so they never end up in a save
  (tested: save + load -> no stray splicer). Messages: ENEMY_INFO (reliable), ENEMY_STATE (5 Hz, unreliable,
  <=40 per packet), ENEMY_HIT (client -> host: hurt / killed / noticed me). Tested on one PC with dev record/playback
  (!enemyrec on|off, !enemyplay, !fakeplayer, !hurt, !watch): linking, copying, health/death sync, hit report,
  host ordering a splicer at a stand-in, client copy attacking its own player. Not shared yet: turrets, cameras,
  alarm bots; enemy brains still run in each game. Next: test with two PCs; then consider host-driven movement
  during fights if positions drift too much.

- 2026-12-12: Jack body groundwork (commit 0db8acf, no release yet). Method: we draw our own model ourselves in
  Direct3D 11 (render.cpp) inside the game's 3D scene - full-size R11G11B10 HDR target + D32S8 depth, drawn just before
  the first quarter-size HDR target (glow step) - so walls hide it and glow/grading/HUD go on top. Camera = parameters
  of PlayerCalcView after it runs; lens = UserSettings.HorizontalFOV (+ bHorizontalFOVLock) x zoom
  (tan(Controller.FovAngle/2)/tan(PlayerController.DefaultFOV/2)); near 10, far 65536 (from the game's VS cb0 c9-c12,
  c13 = camera). Animation: the hidden stand-in splicer (SetHidden still animates); 73-bone Biped skeleton read with
  GetHighBoneNameFromIndex/Parent + GetBoneCoords (FNames carry a number: Bip01_Spine#2 etc - pass the full FName).
  Rest pose = before any animation plays (A-pose, arms ~23 deg down). Plan: our own Jack mesh with its own skeleton
  (same bone names), retargeted at run time by world-space rotation deltas from the game's rest pose -> no game data
  shipped. Stick-figure test lines up exactly with the splicer.
- 2026-12-12: v0.11.0 Jack body. tools/jack (Blender 5.3, background) builds our own model from code: lofted
  cross-sections, 52 bones named like the game's Biped, our own proportions near the game's, A-pose palms down;
  face painted into a 1024x512 picture (lat-long head UVs), hair = a shell that sinks inside the head where there
  is no hair (clean hairline). File assets/jack.jbm (v2: bones, 44-byte vertices, triangles, RGBA face picture),
  installed to coop\jack.jbm. Runtime: a hidden probe copy of the stand-in measures its resting pose (per model);
  each frame our bones turn by the stand-in bones' world-space change from rest, positions follow our skeleton
  from the pelvis; GPU skinning; light = the scene picture around the body (512x512 copy + mips, average +
  per-direction), knit pattern on the sweater. The stand-in is hidden only while Jack is drawn (fallback: stand-in).
  User chose the dark sweater (like Jack's arms in BioShock 1).
- 2026-12-12: v0.12.0 weapon in Jack's hand. The player's weapon: PlayerHands in weapon mode -> pawn ActiveHoldable
  (set when the equip animation ends), else PendingHoldable. Its class name (Wrench, Pistol, MachineGun, Shotgun,
  GrenadeLauncher, ChemicalThrower, Crossbow) goes in the player state (protocol 5); a fixed table maps it to a
  model: splicers' WP_AI_Pistol / WP_AI_Wrench static meshes on their "Pistol" / "MeleePipe" sockets, the player's
  skeletal weapon meshes (Weapon.WeaponModel) on the "Pistol" socket turned half round (they face the other way).
  Splicer meshes here (Agg_Toasty) have only Rgrip / Pistol / MeleePipe sockets. GetBoneCoords(name, true) gives
  socket coords. Shown as a SkeletalDecoration moved each frame to socket + (our hand - stand-in hand); attaching
  to the hidden stand-in hides it too. Our helper actors (stand-ins, weapons, probe) are destroyed on
  PreLevelSave so saves stay clean (checked: save + load, no strays).
- 2026-12-12: v0.13.0 aiming / firing / reloading. FINDING: the engine only updates a skeleton while it draws the
  model - a hidden (bHidden) stand-in freezes, so Jack's walk had been stuck in one pose. Stand-ins are now shrunk
  (SetDrawScale 0.05, inside Jack) instead of hidden; bone positions are scaled back (StandInCoords). (The rest
  probe stays hidden on purpose: never drawn = reference pose.) Upper body: a second shrunk stand-in per player
  plays splicer anims (PI_aimposes held at 0 s = aim straight ahead; PI_Fire on channel 1 over it = recoil;
  PI_Reload_A; ME_Fidget_A_agg + ME_attackMelee_*; GR_AttackThrowShort_A for plasmid casts). PI_Fire alone puts the
  arms straight up (partial tracks) - only use it on top. Jack's bones from Spine1 up take that stand-in's turns
  (quaternion blend in/out), then bend by the view pitch (spine 30/60 %, neck and arms 100 %; head only without a
  weapon). Weapon kept in the hand's own frame. Network (protocol 6): shot counter (clip losing rounds, or entering
  Hands state WeaponFiring for the wrench), cast counter (AbilityFiring), reloading flag (WeaponReloading).
  Dev: !walkerdo fire|cast|reload|pitch N, !upperanim idle|fire|reload|swing|cast|pause|show|log ..., !upperanim
  feet 0|1, posture DEG (per spine bone, 2), maxlean DEG (10), headup DEG (3), support 0|1, grip ALONG UP LEFT
  (14 5 3), grippistol ALONG UP LEFT (-2 -4 5), curl DEG (50), fog N (1), far -1|0|1 (auto / never / always the far
  model); !walkerstand DIST AZ TURN (a standing test Jack DIST units away, AZ deg off my view, my view turned to
  him, facing me + TURN; with !upperanim show 1 a splicer stands beside him for comparison), GiveWeapon /
  GiveItem / LeftMousePressed / HandleReloadAndBioAmmo console commands for real-input tests.
  Long guns (v0.17.0): Jack's own clips, src/gunanim.h (aim with breathing, fire kick, 2 s reload) move the GUN
  in the body frame (grip offset from the neck, pitch/yaw/roll, left hand on grip / magazine / hip pouch, chest
  turn, head drop); both arms reach it by an elbow-hinge two-bone IK (GunArm) and the right hand is turned so the
  weapon's barrel/top axes (found once on the upper stand-in aiming straight: barrel axis 1, top 3 for every long
  gun) point where the clip says. Chest, neck, head and clavicles stand upright (splicer's upper body ignored),
  the look pitch turns the gun about the neck. Network unchanged (shots, reloading flag, weapon, pitch).
  Dev: !upperanim gunanim 0|1, gungrip F U L (the gun last held), gunclip aim|fire|reload, gunloop 0|1,
  gunhold T (hold the clip at T s, -1 = play). Offline: jackview prints GUN ... OK (6 poses) and gun_*.bmp.
  Feet fix: a player's centre is 68 above the floor (CollisionHeight) but the splicer skeleton hangs its toes ~82
  below its centre -> bodies sank ~14 units. Stand-ins are now raised by (rest-pose lowest bone - my half-height +
  1.5 sole); the rest pose is now measured even without jack.jbm. The !walker test circle ignores walls (test only;
  real players are drawn where they really are).

## Linux (Bazzite)
The game runs through Proton. A proxy DLL works there too with the Steam launch option
`WINEDLLOVERRIDES="dinput8=n,b" %command%` (or whichever DLL name we proxy).

## Rules for this mod
- Ship only our own code (the DLL and its config). Never ship or upload game files, the extracted script
  source or the Ghidra database. Those stay in `research/` for study only.
- Everyone who plays needs their own copy of the game.
- Never modify the game's own files. The only thing put in `Build/Final` is our loader DLL, and
  removing it restores the vanilla game. Keep a backup note of exactly what was added.
- No cheating/anti-cheat questions apply: single-player game, no online services touched.

## Save files (checked 2026-12-11 with the user's first save)
- One file per save: `Documents\BioshockHD\BioShock\SaveGames\<MM_DD_YYYY_HH_MM_SS>.bsb` (~330 KB), Steam Cloud synced
  (`steam_autocloud.vdf`).
- Header magic `RGMH`, then readable UTF-16 text: game name, the **save title with the level** (`0-Lighthouse - 12/11/2026 23:18:28`),
  the file name and an inner entry name `mainSave.bsg`. It also holds a PNG thumbnail. The rest is compressed/packed
  (entropy 7.95 bits/byte, not plain zlib).
- What this means for co-op: we **don't need to understand the save contents** to share it. The mod copies the whole
  `.bsb` file to every player, and reads the level name from the header for the lobby finder ("Playing: Lighthouse").
  Each player's own character data lives in **our own small companion file** next to it (numbers only:
  health, EVE, money, ADAM, plasmids, tonics, inventory, per Steam ID), not inside the game's file.
