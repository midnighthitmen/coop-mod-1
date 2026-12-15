# BioShock Remastered Co-op (work in progress)

A fan-made mod that adds online co-op for up to 4 players to **BioShock Remastered** (Steam).
Players connect through Steam and invite friends from the Steam friends list.

- Every player needs their own copy of BioShock Remastered on Steam.
- This repository contains only the mod's own code. It contains no game files and no code from the game.
- Linux/Steam Deck (Proton): Steam launch option `WINEDLLOVERRIDES="dinput8=n,b" %command%`.

## Install / uninstall
1. Close the game.
2. Copy `dinput8.dll` and the `coop` folder (it holds `jack\`, the player model and its textures) into
   `steamapps\common\BioShock Remastered\Build\Final` (the folder with `BioshockHD.exe`).
3. Start the game. A small "BioShock Co-op" box shows in the top-left corner. Press **F10** for the co-op menu.

Uninstall: delete `dinput8.dll` and the `coop` folder from `Build\Final`.

## How it works
Every player runs their own copy of the game world. The mod keeps the worlds together:
- **Lobbies:** host (public, friends only or password), invite Steam friends, or find a game in the lobby list.
- **Seeing each other:** every other player is shown as Jack - our own model (cream cable-knit roll-neck, charcoal
  trousers, two-tone shoes, chain tattoos on the wrists; textured, with his own skin, wool and hair shading), moved by the game's own walk/run/idle animations, holding the weapon that player has
  out (wrench, pistol, machine gun, shotgun, grenade launcher, chemical thrower or crossbow; empty hands while
  using a plasmid), aiming it where they look (up and down too), with a recoil kick on every shot, the reload
  animation when they reload, wrench swings and a throwing motion when they cast a plasmid - with their Steam name and distance above their head, visible through walls, plus an
  arrow on the screen edge when they are off screen.
- **Starting together:** when the host starts a new game, everyone starts it (the intro plays for everyone).
  When the host loads a save or someone joins later, the host's game is saved, sent to them and loaded.
- **Spawn spots:** after the intro, a level change or a cutscene, players are placed around the host.
- **Levels:** when anyone goes to another level, everyone goes (everyone keeps their own weapons and items).
- **Scripted sequences / cutscenes / boss intros:** when anyone sets one off, it plays for everyone; players
  far away are brought along for cutscenes and boss intros.
- **Pickups:** everyone can pick up every item for themselves. Quest items (keys etc.) and audio diaries that
  one player picks up are given to everyone.
- **Enemies (new, not yet tested with two PCs):** the host's game decides which enemies exist. Your game
  copies enemies the host has, removes random extras it spawned itself (only out of sight), and keeps health
  and deaths the same: damage you deal counts in everyone's game, and an enemy killed by anyone dies for
  everyone. Enemies go after every player, and everyone sees an enemy fight the same player (you only take
  damage from enemies attacking you). Calm enemies that wandered off are put back where the host's one is,
  only while you can't see them.
- **Saves:** every save the host makes is copied to every player, so anyone can host next time. Before a
  copied save replaces one of your own files, your file is kept in `Build\Final\coop\save_backups`.

## Known limits (for now)
- Each game still runs its own enemy brains: during a fight an enemy can be in a slightly different spot in
  each player's game. Turrets, cameras and alarm robots aren't shared yet (each player's own turrets shoot
  only at them).
- Jack walks with the splicers' animations and uses their pistol, wrench and plasmid moves, standing a little
  straighter than a splicer; his feet are fitted to the floor. Long guns (tommy gun, shotgun, chemical thrower,
  grenade launcher, crossbow) have Jack's own animations, as splicers have none: the stock at his right shoulder,
  left hand on the front of the gun, a kick when he fires, and a reload (gun tilted down, old magazine out, a new
  one from his hip, pushed in). They are the same for every long gun, so the magazine reload shows for the shotgun
  and crossbow too. The pistol is held with both hands. Far away he is drawn with a lighter model, and he takes on the game's fog. Plasmid effects don't show on his hands. Without `coop\jack\` the old stand-in splicer body is shown instead.
- The co-op menu is an overlay (F10), not part of the game's own menu yet.

See `docs/analysis_and_plan.md` for the design and the roadmap.

Not affiliated with or endorsed by 2K, Irrational Games or Take-Two Interactive. BioShock is a trademark of Take-Two Interactive.
