# Blockhaven — a voxel sandbox for Roblox

An original block-building survival sandbox for Roblox Studio: an endless generated world,
mining, placing, crafting, tools, day/night and night creatures. Everything is
built at runtime from scripts, so there are no models or assets to import.

## Open it in Studio

**Option A: place file (easiest)**
1. Download `Blockhaven.rbxlx` from this folder.
2. Double-click it, or use Studio > File > Open from File.
3. Press **Play**.

**Option B: Rojo**
```bash
rojo serve
```
Then connect from the Rojo plugin in Studio. The layout is in `default.project.json`.

**Option C: by hand**. Create these objects and paste each file's contents:

| Studio location | Object | File |
|---|---|---|
| ReplicatedStorage › Folder `Shared` | ModuleScript `Config` / `Items` / `Recipes` | `src/shared/*.luau` |
| ServerScriptService › Folder `Server` | **Script** `Main` | `src/server/Main.server.luau` |
| ServerScriptService › Folder `Server` | ModuleScript `World` / `WorldGen` / `Inventory` / `Mobs` | `src/server/*.luau` |
| StarterPlayer › StarterPlayerScripts › Folder `Client` | **LocalScript** `Controller` | `src/client/Controller.client.luau` |
| StarterPlayer › StarterPlayerScripts › Folder `Client` | ModuleScript `Hud` | `src/client/Hud.luau` |

On start the server deletes the template's `Baseplate`, `SpawnLocation` and `Atmosphere`
(set `CLEAR_TEMPLATE = false` in `Config` to keep them).

To publish: File > Publish to Roblox. No API services or DataStores are needed.

## Controls

| Input | Action |
|---|---|
| WASD / Space | Move / jump (you can jump one block high) |
| Left Ctrl (hold) | Sprint |
| Left mouse (hold) | Mine the targeted block / hit a creature |
| Right mouse | Place the selected block |
| 1–9 / mouse wheel | Select hotbar slot |
| E | Inventory and crafting (click two slots to swap; shift-click a recipe to craft 8) |
| V | Switch between first and third person |

## What's in it

- **World**: hills, mountains with snow caps, beaches, lakes and oceans (real swimmable
  Terrain water), winding caves, ore veins (coal, iron, gold, gem), trees and a bedrock floor.
  It is generated from a seed in 16×16-block chunks around every player and unloads behind them.
  Only blocks that touch air become Parts, so buried blocks cost nothing.
- **Blocks**: grass, dirt, stone, cobblestone, sand, gravel, snow, logs, leaves, planks, glass,
  stone bricks, bricks, lamps (light sources) and iron/gold/gem blocks.
- **Mining**: break time depends on block hardness and your tool. Ores need a good enough
  pickaxe to drop anything (coal: wooden, iron: stone, gold/gem: iron). Breaking a block next
  to water lets the water in.
- **Crafting**: 32 shapeless recipes, including planks, sticks, four tool tiers (pickaxe, axe,
  shovel, sword), smelting with coal (ingots, glass, stone, bricks) and storage blocks.
- **Survival**: fall damage, a 15-minute day/night cycle with fog. *Gloomlings* (glowing-eyed
  night creatures) hunt players at night and fade away in daylight. Swords hit harder.
- **Server-authoritative**: the server owns the world and inventories and checks reach,
  break speed and placement for every action.

## Tuning

Everything is in `src/shared/Config.luau`: seed, render distance, world height, sea level,
reach, day length, mob count/damage, fall damage and more. Blocks and items are defined in
`src/shared/Items.luau` and recipes in `src/shared/Recipes.luau`. Add a `block(...)` line and
a recipe and it shows up in the game, the inventory icons and the crafting list.

`RENDER_DISTANCE = 3` is a good default. Raising it to 4–5 looks better but creates many more
Parts. Keep `BLOCK_SIZE = 4`, because the water uses the 4-stud Terrain grid.

## Not included (yet)

- Saving: the world and inventories reset when the server restarts. (DataStore saving of edited
  chunks and inventories would be the next step.)
- Touch/console controls: the game is built for keyboard and mouse.
- Water and sand don't flow or fall.

## Development

```bash
python3 tools/check_luau.py
```
Structural syntax check of all Luau files (block/bracket balance, no Lua install needed).

```bash
python3 tools/build_place.py
```
Rebuilds `Blockhaven.rbxlx` from `src/`.
