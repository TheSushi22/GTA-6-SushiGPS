# Sushi GPS

Based on [x3GPS](https://github.com/Alexr03/x3GPS) by Alexr03. For game build 1.0.2.1.

Sushi GPS makes the map's GPS take a sensible way to your waypoint, lays arrows on the road along
the route, and lets you set the minimap's zoom. It is one DLL with its own in-game menu: no script extender, nothing else to install.

## Install

1. Take the old `x3GPS.dll` out of the mods folder if it is there: only one of the two can work. Leave its
   `x3gps.ini`, and Sushi GPS takes your settings over.
2. Drag `SushiGPS.dll` into your runner's mods folder (make the folder if it is not there):
   - Vodka 0.7.0 and later: `mods` beside `vodka.exe`.
   - larp, and Vodka before 0.7.0: `%LOCALAPPDATA%\larp\mods`.
3. Start the game and press **Home**.

To update, drag the new `SushiGPS.dll` over the old one; your settings in `sushigps.ini` stay. To remove
Sushi GPS, delete `SushiGPS.dll`, and `sushigps.ini` and `sushigps.log` beside it.

Sushi GPS is for game build 1.0.2.1. On any other build it does nothing and says so in `sushigps.log`.

## In the game

| | |
| --- | --- |
| <img src="docs/sushigps-turn-arrows.webp" alt="Three floating arrows point right over a junction, with route arrows on the road" width="425"><br>**Your speed is right.** More floating arrows mean a sharper turn. | <img src="docs/sushigps-slow-down.webp" alt="The arrows on a highway go from orange to red before an exit" width="425"><br>**Slow down.** The arrows change colour before the exit. |
| <img src="docs/sushigps-brake.webp" alt="Red arrows on the road and floating over a left turn" width="425"><br>**Brake!** Too fast for this left turn. | <img src="docs/sushigps-uturn-sign.webp" alt="A small U-turn sign at the top of the screen while the route runs behind the car" width="425"><br>**Turn round.** Your route is behind you. |

## The menu's tabs

<p align="center">
  <img src="docs/sushigps-menu-Routes.png" alt="The menu's Routes tab" width="425">
  <img src="docs/sushigps-menu-Arrows.png" alt="The menu's Arrows tab" width="425">
  <img src="docs/sushigps-menu-Turns.png" alt="The menu's Turns tab" width="425">
  <img src="docs/sushigps-menu-Stops.png" alt="The menu's Stops tab" width="425">
  <img src="docs/sushigps-menu-Style.png" alt="The menu's Style tab" width="425">
  <img src="docs/sushigps-menu-Minimap.png" alt="The menu's Minimap tab" width="425">
</p>

## What it does

The game's GPS plans only legal routes, to the lane nearest your pin. Put the pin on the wrong side of a
street and it sends you round the block: two pins 12 m apart gave routes of 1321 m and 2637 m. Sushi GPS fixes that, and adds:

- **Better routes**: use one-way streets both ways, aim for the better side of the pin, plan by distance or time,
  and avoid highways or the police.
- **Stops**: up to eight on the way, and a finder for the nearest gun store, gas station, garage and more.
- **Arrows on the road**: they turn yellow (lift off) or red (brake) when you are too fast for the bend ahead.
- **Turn help**: floating arrows over turns, a U-turn sign, spoken directions and automatic turn signals.
- **Minimap**: set its zoom, place and size, or keep north up.
- **Auto drive** with the normal camera. Steer, use the handbrake or hold the brake to take over.

## Examples

The same pin and the same car in each picture: the game's own route in red, Sushi GPS on the Shortest
preset in cyan.

<p align="center"><img src="docs/sushigps-example-1.png" alt="The game routes round the block to reach the pin; Sushi GPS goes straight to it" width="720"></p>

<p align="center"><img src="docs/sushigps-example-2.png" alt="The game routes down the motorway and back; Sushi GPS takes the slip road" width="720"></p>

The minimap at the game's own zoom and at 30%, which shows more than three times as far. The game
pulls back further still as you pick up speed.

<p align="center"><img src="docs/sushigps-minimap.png" alt="The minimap at 100%, at 30% while stopped, and at 30% while driving at speed" width="860"></p>

## The menu

| Key | Does |
| --- | --- |
| Home | Opens and closes the menu |
| Q, E | Change the tab |
| Up, Down | Move between rows |
| Left, Right, Enter | Change the row, or do what it says |
| Backspace, Escape | Close |

The line under the rows explains the chosen one. A change to the routing plans your route again at once.

The first row of the Routes tab picks a preset:

| Preset | Wrong-way roads | Better side of the pin | Plans by |
| --- | --- | --- | --- |
| **Default** | off | off | time: the game's own routing |
| **Smart** (a fresh install) | on | on | time |
| **Shortest** | on | on | distance |
| **Legal** | off | on | time |

The menu saves to `sushigps.ini`, beside the DLL. You can edit it by hand too;
[config/sushigps.ini](config/sushigps.ini) explains every setting.

## Stops

Set **Clicks add stops** in the Stops tab to Every click (it starts off). With a waypoint set, then:

| On the map | Does |
| --- | --- |
| Click a place | Makes it the new end of the route; the old end becomes a stop |
| Hold the mouse button on a place | Adds it where it makes the least detour |
| Click a stop or the end | Takes it off the route |

Set it to With T held and a plain click starts a new route, as in the game. Stops are not available during missions.

## Good to know

- Routes and arrows work only while you drive, not on foot or as a passenger.
- The game's own route shows first, and changes after a few seconds if a better one is found.
- Corner speeds go by the type of vehicle, not by the road surface or the weather.
- The menu and the U-turn sign are laid over the game's window, so a recording of the game alone does not show them.
- It works beside a script extender. With [GPS-Tools](https://github.com/Broekmans/GPS-Tools) loaded first, Sushi GPS
  leaves its own stops and police avoidance off.
- Something wrong? Look in `sushigps.log`, beside the DLL.

## Build it yourself

You need Visual Studio's C++ tools and CMake.

```
cmake -S . -B build -A x64
cmake --build build --config Release
```

The DLL is `build\Release\SushiGPS.dll`. [docs/gps-notes.md](docs/gps-notes.md) explains how Sushi GPS
works and what is known of the game's GPS.

## Releases

Set the version in `CMakeLists.txt`, add its section to [CHANGELOG.md](CHANGELOG.md), then push a
branch named `release/<version>`. The workflow builds the DLL and publishes
`SushiGPS-v<version>.zip` as release `v<version>`, with that section as the release's notes.

## Licence and credits

MIT, see [LICENSE](LICENSE). **Sushi GPS is based on [x3GPS](https://github.com/Alexr03/x3GPS) by Alexr03**, who wrote
most of it; the racing arrows, the new floating arrows and the menu's look are Sushi GPS's. How the game's road chevrons work (its icon slots and functions, the
chevron's colour names, where the route's points are) was learnt from
[Route Arrows](https://github.com/SpysyWeeb/route-arrows) by SpysyWeeb, also MIT; where
the game keeps its directions for a route was learnt from
[GPS HUD](https://github.com/garuspl/gta6-gps-hud) by garuspl. The arrows' code
is x3GPS's own.

Stops, going round the police, the finder, auto drive with the normal camera and the solid line are
built on [GPS-Tools](https://github.com/Broekmans/GPS-Tools) by Broekmans (MIT,
[its licence](vendor/gps-tools/LICENSE)): its route search is used as it is, the rest is adapted from it.

The voices were
made with [Kokoro](https://huggingface.co/hexgrad/Kokoro-82M) (Apache 2.0), by
[scripts/make-voices.py](scripts/make-voices.py).
