# Blacktop Combat

A story-mode combat overhaul for **GTA V Enhanced**: four fighting styles, re-timed animation, choreographed
finishers, reversals, throws, smarter opponents, onlookers and heavier gunplay.

> **Status:** built and tested against a simulated game, **not yet run in the real one**. See [Testing](#testing).

## Install

1. Install [ScriptHookV](http://www.dev-c.com/gtav/scripthookv/) in a version that supports Enhanced. Copy
   `ScriptHookV.dll` and its ASI loader (`xinput1_4.dll` for Enhanced) next to `GTA5_Enhanced.exe`.
2. Copy `dist/BlacktopCombat.asi` into the same folder.
3. Turn BattlEye off for Story Mode in the Rockstar Games Launcher settings, then start **Story Mode**.
   Turn it back on before playing GTA Online.

To uninstall, delete `BlacktopCombat.asi`, `.ini` and `.log`. Your save is never touched.

## Switching it on and off

| | Keyboard | Controller |
|---|---|---|
| Row on the pause screen (visible in Settings) | Click it, or **F8** | Right stick click |
| Any time | **F8** | |
| All options | **F7** | LB + right stick click |

The row is drawn over the pause screen: the game's own settings list is built into its data files and an ASI
cannot add to it. Choices are saved in `BlacktopCombat.ini`, where the keys can be changed too.

F7 and F8 normally switch character, so the mod blocks that while it uses them. Hold Alt for the character wheel instead.

## Fighting

| Action | Keyboard | Controller |
|---|---|---|
| String | Left mouse / R | RT / B |
| Heavy, or finisher when **FINISH** shows | Q | A |
| Signature move (full meter) | Hold Q | Hold A |
| Dodge | Space + direction | X + direction |
| Reverse (amber cue) | Space | X |
| Grab and throw where you point | E | D-pad right |

Amber cues can be reversed or dodged. **Red ones must be dodged.** A last-moment dodge powers up your next hit.

| Who | Style | Plays like | Signature |
|---|---|---|---|
| Franklin | Southside Flow | Fast hands that speed up while you stay untouched | Flash Flurry |
| Michael | Old Guard | Economical and brutal; reversals disarm; tougher when hurt | Cold Open |
| Trevor | Badlands Rage | Swings through hits, absorbs instead of reversing, stronger near death | Meltdown |
| Everyone else | Crossfire | Mix hands and feet for bonus damage; sweeps and chokes | Clean Sweep |

"Everyone else" covers the online character model, Director Mode and any other ped. Any style can be given to
anyone in the F7 menu.

## How the animation works

No animation files are added. The plugin performs clips the game already ships, many of which players rarely
see, in its own way: each strike coils, whips into contact, stops dead and drags free, and the timing is learned
from where each clip really connects. Finishers mix two-person takedowns with original multi-hit routines.

## Limits

- Story mode only. It switches itself off in online sessions.
- Characters owned by a mission keep their scripted behaviour unless you allow otherwise in the menu.
- Other mods that change melee will conflict.

## Building

`make` needs `g++-mingw-w64-x86-64`. `make test` runs the checks natively on Linux.
`tools/gen_natives.py` regenerates the native bindings.

## Testing

`make test` plays the real plugin code against a stand-in game that rejects unknown natives, wrong arguments,
dead handles, missing clips and unloaded animations, then runs 48 long random brawls. It cannot judge how things
look, so expect to fine-tune: if something is off, `BlacktopCombat.log` and the F7 menu are the places to start.

Native and animation names come from [alloc8or/gta5-nativedb-data](https://github.com/alloc8or/gta5-nativedb-data)
and [DurtyFree/gta-v-data-dumps](https://github.com/DurtyFree/gta-v-data-dumps).
Unofficial fan project, not affiliated with Rockstar Games. All code and sounds are original; no game files are included.
