# Replay Input Buffer

Record a macro with **Mega Hack**, then play the level yourself. If your click lands within **100 ms** of a click in the replay, the mod doesn't use your timing. It fires the click on the replay's exact frame instead.

- **Early clicks** (up to the early window) are held back and fire on the replay frame.
- **Late clicks** (up to the late window) count as that replay click and fire right away.
- **Clicks outside the window** go through normally, or are ignored if *Block Off-Window Clicks* is on.

Turn on **Show Macro Clicks** to see a dot light up whenever the replay clicks.

**Controls**
- **+** turns the buffer on or off while you play
- **-** opens the menu (there's also a button in the pause menu)

Supported replays: `.gdr`, `.gdr2`, `.gdr.json` (GDR, used by Mega Hack on 2.2), `.mhr`, `.mhr.json`.
