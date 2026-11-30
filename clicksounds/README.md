# Click Sounds (Fabric, Minecraft 1.21.11)

For people who record or stream without a mic. You record your real mouse and keyboard **once**
(or use a downloaded clickpack), and from then on the mod plays one of those sounds every time you
click or press a key, so viewers still hear you clicking.

- **Clickpacks:** sounds are organised in packs with their own folders for clicks, releases,
  soft clicks and hard clicks. Downloaded packs (.wav/.ogg, including Geometry Dash clickbot packs)
  can be dropped straight in.
- **Mouse:** record 10 clicks. Every mouse button press plays a random one of the 10. Or give
  Left / Right / Middle / side buttons their **own** sounds, and record **scroll wheel** notches too.
- **Keyboard:** record 10 key presses (W, A, S, D). **Every** key on the keyboard plays a random one
  of those 10. Or record W, A, S, D (or any key) **individually** so each key has its own sound.
- **Spacebar:** Space can have its own sounds, right next to W, A, S, D.
- **Keybind clicks:** if Attack / Use Item / Pick Block is bound to a keyboard key, pressing it in
  game plays the mouse click sound, since that's what it does.
- **Background noise:** a quiet loop of mic / room noise under the clicks (the pack's `noise.wav`, or
  record your own), so they don't sound pasted onto silence.
- **Desk stereo:** like a real desk, the keyboard sounds come from the left (every key from its own
  spot, A further left than L) and the mouse from the right.
- **Press and release:** each take captures both the "down" and the "let go" sound. Pressing plays the
  press sound, and releasing plays the release sound *of the same take*, just like a real switch.
- It never plays the same take twice in a row, and by default ("Extra variation") each play also gets a
  tiny random pitch and volume change, so it doesn't sound like a loop.
- Holding a key plays the press once and the release when you let go. Nothing repeats while held.

Client-side only. Requires Fabric Loader and Fabric API.

## The menu

Open it with **K** in a world, `/clicksounds`, or Mod Menu. The mouse and the keyboard each have a
card with:

- an **on / off switch** and an **activity light** that blinks whenever that device makes a sound
- **Pack:** the clickpack in use (click to switch) and what it holds
- a strip of **sound waves**, one per take: click it to hear a random one, the way it sounds in game
- **Volume** (dragging it plays previews) and **Edit buttons & scroll / Edit keys** for every take

Below: **Auto record**, **Sound options** (tabs: Clicks, Sound with a live desk diagram, Noise
with the noise loop's wave and playhead), and the mic / output devices. The recording screens show
a pulsing **REC** light while the mic is on.

## How to use

1. Open the menu: press **K** in a world (rebindable under Controls > Click Sounds), type
   `/clicksounds`, or use the Configure button in **Mod Menu** (works from the title screen).
2. Easiest: **Auto record...** (see below) and just play for a bit. Or record each category by hand:
   open **Mouse clickpack...**, stay on the **Clicks** tab and hit **Record 10**. Click your mouse 10
   times, one click at a time (press and let go normally).
3. Do the same in **Keyboard clickpack...** pressing W, A, S, D.
4. Optional: record the **Soft clicks** and **Hard clicks** tabs too (see below).

When a recording is done you land on its tab: every take is shown as a **sound wave** (click in
blue, release in orange). Click a wave to hear it (a playhead runs across it), **Play all** plays
them back to back, and **Redo** re-records just that one.

While recording you see a **live sound wave** from your mic. Each press and release is marked, every
click it captured is highlighted green, and each finished take appears as a mini wave. Esc cancels
and keeps your old sounds. You only need a microphone for those few seconds of recording.

### Auto record (easiest)

**Auto record...** in the menu: just click, scroll and type normally, like you play. Every press and
release is caught and **sorted by itself**:

- **into the right input:** each mouse button (Left, Right, Middle, side buttons), the scroll wheel,
  and W, A, S, D and Space (other keys go into the shared "all keys" sounds). Change it with the
  buttons at the top: mouse buttons separate / together, keys each own / WASD+Space own / together.
- **into soft / normal / hard** by how fast you were going: spamming the same key or button
  (pressed again within 120 ms) gives soft clicks, the first press after a pause over 800 ms is a
  hard click, everything else a normal click. That's the same rule playback uses (both times are set in Sound options). Turn
  **Speed sort** off to put everything in normal clicks.

A table shows every category filling up to 10 takes. Hit **Save** when you're happy: only the
categories you recorded are replaced, in the mouse and keyboard packs you're using.

Start with a few slow, separate clicks: Auto record uses them to measure your mic's delay. After that
it knows where each sound lands, so even spam clicks milliseconds apart are cut out cleanly. Clicks
on the screen's own buttons are not recorded, and Esc cancels.

**Previews:** the ▶ button next to "clickpack..." plays a random click exactly as it sounds in game.
Dragging a volume slider plays previews too, and a redone take plays straight away.

### How recordings are cut

Each click keeps its full natural ring-out: it's only trimmed once the sound has died away into
your mic's own background hiss (up to 400 ms for a press, 350 ms for a release). When a press has
to stop early because its release started while it was still ringing, the rest of its ring-out is
continued from its own sound, so holding a key longer in game than while recording doesn't chop it
off. Takes recorded with versions before 1.9.1 were cut shorter: re-record them (Auto record is the
quickest) to get the longer, more natural tails.

## Clickpacks

Every set of sounds is a **clickpack**: a folder in `config/clicksounds/packs/`. Your recordings go
in the pack called `My clicks`. The mouse and the keyboard each use their own pack, so you can e.g.
use a downloaded pack for the mouse and your own recording for the keyboard.

### Switching clickpacks

Mouse and keyboard work the same way, and each can be switched on its own:

- **Pack picker:** click **Mouse pack: ...** or **Keys pack: ...** in the menu. It lists every pack with
  what it holds for that device (e.g. "12 clicks, 4 soft, 3 hard"); press ▶ to hear a pack without
  switching, click its name to use it. Mouse / Keyboard tabs at the top, plus **Use for keyboard too**
  (or mouse) to give both the same pack.
- **Hotkeys:** **Next mouse clickpack** and **Next keyboard clickpack** (Controls > Click Sounds,
  unbound by default) switch to the next pack mid-game and show its name on screen.
- **Command:** `/clicksounds pack mouse <name>` or `/clicksounds pack keyboard <name>` (Tab completes
  pack names). `/clicksounds pack mouse` on its own shows the current pack and all packs.

```
packs/<Pack name>/
  mouse/
    clicks/         normal clicks            (needed)
    releases/       normal releases
    softclicks/     soft clicks              (optional)
    softreleases/   soft releases            (optional)
    hardclicks/     hard clicks              (optional)
    hardreleases/   hard releases            (optional)
  keyboard/
    clicks/  releases/  softclicks/  softreleases/  hardclicks/  hardreleases/
```

- A release goes with the click of the **same file name** (`clicks/03.wav` and `releases/03.wav`).
  Clicks without a matching release get a random release from that genre's folder (or from
  `releases/` if the genre has none).
- **.wav** and **.ogg** files are both fine, with any name, sample rate, mono or stereo.
- Packs made for Geometry Dash clickbots (the genre folders directly in the pack folder, or in
  `player1/`) work as **mouse** packs as they are. Just drop the folder into `packs/` and hit
  **Reload packs**.
- **Downloaded a .zip?** Drop it into `packs/` as it is. It's unpacked into a pack of the same
  name the next time the pack picker opens (or on **Reload packs** / restart), and the zip is moved to
  `packs/.imported/`. Only the .wav / .ogg files are taken, and a wrapping folder inside the zip is
  skipped.
- **New pack**, **Rename...** and **Share as .zip** are in the pack picker. Sharing saves
  `config/clicksounds/exported/<pack>.zip`, which anyone can drop into their own packs folder.

### Recording keys individually (W, A, S, D or any key)

In **Keyboard clickpack...** the row at the top picks whose sounds you're looking at / recording:
**All keys | W | A | S | D | Space | Other...** (Other: press any key, e.g. Shift or E).

- Pick **W** and hit **Record 10**: only W presses are recorded (other keys are ignored), and from
  then on W plays its own sounds. Each key has its own Clicks / Soft / Hard tabs and waves.
- Keys without their own sounds play the **All keys** sounds.
- If you only recorded keys individually (no All keys sounds), every other key plays a random
  take from all of them, so recording W, A, S and D is enough for the whole keyboard.

Each key's sounds go in its own folder inside the pack, laid out like the rest:

```
keyboard/
  clicks/  releases/ ...        All keys (shared)
  keys/
    w/      clicks/  releases/  softclicks/  softreleases/  hardclicks/  hardreleases/
    a/      ...
    space/  ...
```

Folder names are Minecraft's key names: letters and digits as themselves, plus `space`,
`left.shift`, `enter`, `tab`, `left.control` and so on (they don't depend on your keyboard layout).

### Mouse buttons and the scroll wheel

**Mouse clickpack...** has the same kind of row: **All | Left | Right | Middle | Back | Fwd | Scroll**.

- Pick **Right** and **Record 10** to give right-clicks their own sound (only right clicks are
  recorded there). Buttons without their own sounds use the **All** sounds.
- **Scroll**: record 10 wheel notches (scroll one notch at a time). In game every notch plays one of
  them (touchpad scrolling is added up into notches). Packs without scroll sounds stay silent when
  you scroll; it never plays click sounds for the wheel.

```
mouse/
  clicks/ releases/ ...          All buttons (shared)
  buttons/
    left/  right/  middle/  back/  forward/     clicks/ releases/ softclicks/ ...
  scroll/
    clicks/  softclicks/  hardclicks/           (no releases: a notch has none)
```

### Desk stereo

With **Desk stereo** on (Sound options), sounds are placed like on a real desk: the keyboard spreads
from the far left (Esc, Q, A, Shift) to just left of the middle (Enter, arrow keys), and the mouse is
on the right. **Desk width** sets how wide that is; dragging it plays a key and then a click so you
can hear it. Turn it off for everything in the centre.

### Keybind clicks

If you've bound **Attack**, **Use Item** or **Pick Block** to a keyboard key (Options > Controls),
pressing that key in game plays the mouse click sound instead of a key sound: Attack sounds like a
left click, Use Item like a right click, Pick Block like a middle click (using those buttons' own
sounds if they have them), release included. In menus and chat the key types normally and sounds
like a key. Turn it off with **Keybind clicks** in Sound options.

### Background noise

A real mic always picks up a bit of room / mic hiss, so clicks on dead silence can sound pasted on.
With **Background noise** on, a quiet loop of that noise plays under everything:

- It comes from the **mouse pack**: a `noise.wav` (or `whitenoise.wav`, `.ogg` works too) in the pack
  folder, its `mouse/` folder or `player1/`. Geometry Dash clickpacks that ship one work as they are.
- **Record noise...** (Sound options) records 6 seconds of your own room with the mic and saves it as
  the mouse pack's `noise.wav`. Stay quiet while it records.
- It loops seamlessly (crossfaded, no click at the loop point), at the same loudness as the pack's
  clicks; **Noise volume** adjusts it. It's muted while recording and when click sounds are off.

### Soft and hard clicks (optional)

How fast you click decides which genre plays:

| When | Plays |
| --- | --- |
| the **same** key or button was pressed less than 120 ms ago (spamming it) | **soft clicks** |
| nothing on that mouse / keyboard was pressed for over 800 ms (first press after a pause) | **hard clicks** |
| anything else | normal **clicks** |

Soft clicks only come from spamming one input: typing fast across different keys, or pressing W
then D, stays normal.

Both thresholds can be changed, and soft and hard clicks can each be switched off, in
**Sound options...**. A pack without soft or hard clicks just uses its normal clicks. When recording
them, click lightly for soft clicks and firmly for hard clicks.

## Settings

| Setting | What it does |
| --- | --- |
| Mouse pack / Keys pack | Opens the pack picker for that device. |
| Mouse / Keyboard sounds | On/off per type. There's also an unbound **Toggle click sounds** hotkey in Controls. |
| Mouse / Keyboard volume | 0-200%. One loudness level per pack, so soft clicks stay softer than hard ones. |
| Sound options: Release sounds | Play the release sound when you let go. |
| Sound options: Extra variation | Tiny random pitch/volume change on every play. |
| Sound options: Soft / Hard clicks | On/off, and their timing. |
| Sound options: Desk stereo / Desk width | Keyboard on the left, mouse on the right, and how far apart. |
| Sound options: Scroll sounds | A sound per scroll wheel notch (if the pack has scroll sounds). |
| Sound options: Sounds in menus | Also play sounds while a menu or the chat is open. |
| Sound options: Keybind clicks | Attack / Use Item / Pick Block keys sound like mouse clicks. |
| Sound options: Background noise / Noise volume | The pack's noise loop under the clicks. |
| Sound options: Record noise... | Record your own room noise for the mouse pack. |
| Mic | Which microphone records (click to cycle through devices). |
| Output | Where the sounds play. Default is your normal speakers/headphones, which OBS / Discord desktop audio already captures. Pick a virtual audio cable to send the clicks *only* to your stream/recording. |

The sounds are played by the mod itself, not by Minecraft's sound engine, so Minecraft's volume
sliders don't affect them.

Recordings from older versions (`config/clicksounds/mouse/`, `keyboard/`) are moved into the
`My clicks` pack automatically on first start. Settings are in `config/clicksounds.properties`.

## Notes

- macOS: the launcher (Java) needs Microphone permission (System Settings > Privacy & Security >
  Microphone) for recording.

## Build

Push to GitHub. The "build clicksounds" Action builds the jar (artifact `clicksounds-jar`; use the
one without `-sources`). Locally: `gradle build` with Gradle 9.2+ and Java 21, inside `clicksounds/`.
