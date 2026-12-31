# The items

How the goggles and the scope modules are bought, kept, dropped and listed. The rules are in `src/ledger.h`, the engine's side in
`src/gear.cpp`, the game data in `tools/make_layer.py`, the prices in [devices.md](devices.md).

## The shop

The arms dealer's list is `<WeaponBazaar>` in `gamemodesconfig.xml`. JackAll merges it item by item against the game's own, and takes an
item that is not there as taken out, so `WeaponBazaar.xml` holds the whole stock list with ours after it. Weapon Customization
ships the same file; both mods' items come through in either order.

The modules and sights are of no use without Aiming Overhaul and Weapon Customization, and the shop cannot ask what is installed. So they are a
package of their own, `layer-modules/`, to be installed with those two.

A picture is a material in the game's ten `ui/hud.mgb` files, over a 128 x 32 texture. `assets/icons/<device number>.png` becomes one, or
`<model>.png` for a module or sight; an item without one shows none, like the stock equipment. A sight's `dependencyItem` is
Weapon Customization's holographic sight for the same guns.

## The shop's computer

`CBazaarComputerUI::PopBazaarAd` shows one of nine messages, `MESSAGEBOX_BAZAAR_AD1` to `9`, each a page of the ten `ui/weapon_bazaar.mgb`.
Ours are the first of them over again as `MESSAGEBOX_BAZAAR_NV1` to `7`, with our words (`tools/adverts.py`) and pictures; 5 to 7, on
modules and sights, are in `layer-modules/`. Each has a button of its own too, as the game's nine have: the button names the page it
closes, and one that names another leaves the player in a box that cannot be closed. What the button says and does is not in the page but
beside it, in `weapon_bazaar.mgb.desc`: a page that file does not name gets a Continue that closes the box and gives nothing back to the
computer. The pictures have to be named in `_depload.xml` as well, or one that nothing else has loaded yet shows blank. `pages.cpp` hooks what makes a message box of a page's name and draws one of the nine or
of ours, each as likely, leaving out ours that are not there and the one it showed last. `pages:` in the log says which.

## Kept

The shop writes a bought name into the player's `CEconomyComponent`, which the save holds, and does not sell it again while it is there.
What is carried is our own count, in `NightVision.Gear` on the player's entity: for each device, how many are carried, how many
Inventory Overhaul's list last showed, and what became of the bought name: 0 none, 1 handed over, 2 waiting. FCSE saves it with the game.

- A bought name is counted once. A missing name never takes a pair away.
- What is bought waits in the armoury until it is picked up there. Pairs from a save before that are carried as they were.
- When the last of a pair goes, its name is taken out of the shop's record, so it can be bought again.
- The modules are not dropped; the bought name is all there is to them.
- **Unlock all** only changes the answers given to the rest of the plugin: nothing of ours is written, and an unlocked pair cannot be dropped.
  Sights and modules are among it where both mods and the layer with their models are there (`Scope::Ready`).
- They go on Weapon Customization's optics, which it looks for in the wallet by itself. So unlocked, the four that are missing are added to the
  wallet's names, by the engine's own two calls for that, and `NightVision.Lent` on the player's entity has a bit for each. A save keeps both, so
  whenever the setting is off those are taken out again and none that was bought. Until then the shop has them as bought.

## In the armoury

`src/crate.cpp` puts an open weapon crate, the game's own model, on the floor of the armoury the player is within 60 m of, with each
waiting pair in it. All ten armouries are one room, so one spot, given from the AK-47 on the wall, does for all. It goes when the
player is 80 m away, and comes back if something still waits.

The crate has no persist component and the pairs in it have persist level 0, so no save keeps them; they are made again from the
ledger. A pair in it has `NightVision.Bought`, by which picking it up is told from picking up a dropped one. Where the game's build
does not allow any of this, what is bought is handed over at once. While the game's hand is over a pair, there or on the ground, its name
is under the hand: the pawn's `CPawnInteractionMonitor` says what that is. The scope modules never wait: they are not objects.

## Dropped

A dropped pair is a pickup of its own, `OA_MissionPickups.MissionPickups.NightVision_<model>`, made from the Predecessor's tape: a mission
pickup the engine keeps in the save, with the tape's solid. It goes a step ahead of the player on the ground, or at his feet
when a wall or a drop is there. It cannot be dropped from a vehicle.

`CPickup::Pick` is hooked to count one picked up. Inventory Overhaul looks for the bytes of `CPickupMissionItem::Pick`, so that one is left
alone. A pickup taken is marked `NightVision.Taken`, and counts once even if a save brings it back.

## Inventory Overhaul

Its Items are lines in `InventoryOverhaul.Items` on the player's entity: `item <id> <count> <sound>`. Each frame ours are compared
with what they last were. A row gone or one fewer is a pair dropped there, and goes on the ground; one more is a pair given; then the row is set to what is
carried. If the pair cannot be put down, the row comes back. Other rows are left as they are. The rows are written with or without Inventory
Overhaul, so it can be added to a running game.

Its note has a square mosquito for whatever is no gun. When it shows that and the note's name is one of ours, `pages.cpp` shows the
wide picture that is the machete's instead, with the material of the pair's shop picture, and gives the machete its own back.

## Ids

Entity ids 81420 to 81426 are the pickups and 81427 and 81428 the modules on the gun, and 81429 to 81442 the goggles worn, harness and housing, 81443 the crate and 81444 to 81450 the pairs in it, 81451 and 81452 the thermal sights, 81453 to 81458 the thermal goggles' button or knob and the housing about it, 81459 to 81462 the button or knob of what is on the gun, 81463 to 81470 the tubes' knob and housing, 81471 to 81474 the brightness's on the goggles with thermal, and 81477 to 81482 its keys on the gun, 81483 the Renegade-320's second, 81484 and 81485 its and the X200xp's button for the mode before, and 81486 to 81489 the night vision sights and their knobs. A mod that uses the same ones clashes.

## The layer

    tools/make_layer.py --game "<Far Cry 2>" --jackall "<command that runs jackall-cli>"

It needs the models in `layer/mods/graphics`, and Pillow when there are pictures. On Linux `jackall-cli mod build` cannot merge the shop or the
texts of any mod (`ContainerFormats.For` cuts a backslashed path with `Path.GetFileName`); JackAll on Windows can.
