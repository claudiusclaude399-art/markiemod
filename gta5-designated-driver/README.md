# Designated Driver

A story-mode autopilot for **GTA V Enhanced**. It drives you to your waypoint, to mission objectives and mission
starts, or to the nearest shop, and **obeys the rules of the road unless you tell it not to**.

> **Status:** 1.1. The first version ran in the real game; the changes in 1.1 have only been tested in a simulated city. See [Testing](#testing).

## Install

1. Install [ScriptHookV](http://www.dev-c.com/gtav/scripthookv/) for Enhanced, with its ASI loader.
2. Copy `dist/DesignatedDriver.asi` next to `GTA5_Enhanced.exe`.
3. Turn BattlEye off for Story Mode, then start **Story Mode**. Turn it back on before playing GTA Online.

To uninstall, delete `DesignatedDriver.asi`, `.ini` and `.log`.

## Use

| | Keyboard | Controller |
|---|---|---|
| Start or stop driving | Tap **J** | Tap LB + d-pad right |
| Choose a destination, or change settings | Hold **J** | Hold LB + d-pad right |
| Take over | Steer, brake or accelerate | The same |

Tapping goes to your waypoint, or to the mission objective, or (outside missions) to the nearest mission start. A
waypoint left over from before a mission gives way to the mission. If you are on foot and your last car is close,
you walk to it first. During missions it waits after each objective and drives on when there is a new one.

Cars and bikes drive all the way. Boats and helicopters go there and stop or land. Planes fly there and circle: the landing is yours.

## Driving

By default it stops for cars, people and red lights, steers round parked cars, slows for bends, signals, and never
goes over the limit. The game has no speed limits, so these are the mod's own: motorway 65, country road 50, town 35,
tracks and alleys 20 mph.

**Driving style** at the top of the settings switches between *By the book* and *Rush*, which turns on all three of these:

| Setting | Off (default) | On |
|---|---|---|
| Speeding | Keeps to the limit | 10 over, 25 over, or flat out |
| Cut in line | Waits its turn | Splits lanes and dives for gaps in traffic |
| Break traffic rules | Obeys them | Runs reds, may use the wrong side |

It tries not to hit people whatever you choose. If someone will not move, it sounds the horn and goes round.
Other options: keep going in missions, unstick the car, turn signals, cinematic camera, display.

### How cutting in works

The game's own driver does not split lanes. When traffic holds you up, the mod takes the steering and pedals itself:
it plays out many paths for the next few seconds against where every car will be, and steers the best one. Turns
and parking go back to the game's driver. With **Break traffic rules** off it also hands back near traffic lights, so
turn both on if you want it to cut all the way.

It checks that the car answers. If the game ignores its steering, it says so in the log and leaves the driving to the game.

## Limits

- Red lights are handled by the game's own driver, because mods cannot see what colour a light is.
- Chases, races and timed missions may need the rule settings switched on, or you at the wheel.
- Rush is reckless. It avoids cars well in testing, but real traffic can do things the tests do not.
- Other drivers in Los Santos can still hit you.
- Story mode only. It does nothing in online sessions.

## Building and testing

`make` needs `g++-mingw-w64-x86-64`; `make test` runs on Linux. The native bridge is shared with `../gta5-combat-overhaul`.

### Testing

The tests run the real plugin code in a small city with lanes, lights, traffic and people crossing. The stand-in driver
there ignores cars and people on purpose, so any safe stopping comes from the plugin. They cannot show how
the game's own driver behaves. If something is off, look in `DesignatedDriver.log`:
it records what the car stopped for, and whether steering by hand works in your game.

Native names come from [alloc8or/gta5-nativedb-data](https://github.com/alloc8or/gta5-nativedb-data).
Unofficial fan project, not affiliated with Rockstar Games.
