# Replay Input Buffer (Geode mod)

Play a level against a Mega Hack replay. Any click within ±100 ms of a replay click is replaced by the replay's own click, so it lands on the exact frame.

Targets **Geode 6.1.0 / Geometry Dash 2.2091** (Windows, macOS, Android, iOS).

## How it works

| Your click | What happens |
|---|---|
| 0–100 ms **before** a replay click | The mod drops your click and fires it on the replay's exact frame. |
| 0–100 ms **after** a replay click | It counts as that click and fires right away. A late click can't be moved back in time. |
| Further away than that | It goes through normally. With **Block Off-Window Clicks** on, it's ignored. |

Releases work the same way, so hold lengths match the replay too. A release only snaps if its press matched a replay click. A hold you played yourself is never stretched or cut. Each replay click can be used once per attempt. Restarts and practice checkpoints reset that.

## Controls

- **`+`**: toggle the buffer on/off (main-row `=`/`+` key or numpad `+`)
- **`-`**: open the in-game menu (main-row or numpad `-`). There's also a green clock button in the bottom-left of the pause menu.
- You can change both keys under *All Settings → Keybinds*.

## The menu

The menu has every option:
- **Load** a replay file (shows its click count, fps and format, or the error if it didn't load)
- Enabled, Buffer Releases, Block Off-Window Clicks, Show Status, Show Click Feedback
- **Early / Late window (ms)**, default 100 / 100, from 0 to 500
- **Game TPS**, default 240. Change it only if you use a TPS bypass.
- **Frame Offset**: shifts the replay by N ticks if snapped clicks are always 1 tick off
- **All Settings** opens the normal Geode settings page, where the keybinds are.

In a level, the top-left label shows whether the buffer is on. Each click briefly shows `23ms early - snapped`, `8ms late`, `perfect` or `off-window`.

## Using it

1. Record your macro with Mega Hack.
2. Export it as JSON (`.mhr.json`), or use the `.mhr` file.
3. In GD, press `-` or open the pause menu, then click **Load** and pick the file.
4. Play the level. Press `+` to turn the buffer on or off.

## Building

The easiest way is GitHub Actions. Push this folder to a GitHub repo and `.github/workflows/multi-platform.yml` builds all platforms. You get a `.geode` file under the run's artifacts. Put it in `<GD folder>/geode/mods`.

To build locally, use the [Geode CLI](https://docs.geode-sdk.org/getting-started/geode-cli) and SDK:

```bash
geode build
```

## Files

- `src/Replay.cpp`: reads `.mhr.json`, `.mhr` (binary) and `.gdr.json`
- `src/Buffer.cpp`: matching, early/late windows and click scheduling
- `src/main.cpp`: hooks (`GJBaseGameLayer::handleButton` / `processCommands`, `PlayLayer`, `PauseLayer`) and the keybinds
- `src/BufferMenu.cpp`: the in-game menu
