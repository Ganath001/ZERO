# Stillpoint (underground)

The first Zero Strike map, built from `docs/stillpoint-reference.png`. The layout data is in `Source/ZeroStrike/ZSStillpointLayout.h`, and `ZSArena.cpp` builds it.

![Overview](stillpoint-preview/overview.png)

## What's in it

- **Attacker spawn (01)**, bottom left. The player starts here facing the blue spawn barrier. A side door leads right into the south corridor.
- **Defender spawn (02)**, top right. Its barrier opens south toward A; a side door opens west toward the long top corridor.
- **Site B**, top left, and **site A**, bottom right, each with an orange painted boundary, a big floor letter and concrete cover.
- **Mid**: the open area in the middle with low cover, the two chevron lanes heading south, and the big wall block in the south corridor.
- Five walled-in **rock masses** that shape the lanes, all walls 6 m high under a ceiling.
- 28 ceiling strip lights, 10 red alarm lamps with amber emergency lamps under them, and 4 breaker panels (green lamp = ready).
- Detail: wall panels with seams, a darker lower band and trim, corner pillars with caps, pipes with clamps along the outer wall and the big east rock, ceiling beams, light housings, crate lids, spawn numbers on the floor.
- Camera look: bloom, vignette, ambient occlusion, light film grain, muted colour, and volumetric haze that catches the light.

## Shelter look

Stillpoint is dressed as an original retro fallout-shelter: painted concrete with a teal lower band, cinder-block rock walls, riveted steel ribs, hazard-striped pillar bumpers, rusty and copper pipes, vinyl tile in the spawn rooms and sites, wooden crates / steel supply lockers / concrete barriers as cover (same footprints), a round vault door in each spawn room, and lockers, consoles, barrels and shelves along the walls. The materials come from the shelter kit and import by themselves on the first editor start; see `Tools/EnvKit/README.md`.

## Lighting events

- **Alert pulse**: when the round goes live (barriers drop), every alarm pulses red and the ceiling lights stutter for 1.6 s.
- **Blackout**: stand at a breaker panel and press E. Lights in that breaker's local circuit (about 23 m around it) pulse, then go dark for 2 s while the amber emergency lamps come on, then flicker back by themselves. The breaker turns red and needs 25 s to reset.
- Bots can't see you if you're standing in a dark circuit, unless they're within 6 m. Use it to cross a sightline.

## Bots

Each bot holds its post (two at defender spawn, two at A, one at B). It starts hunting when it sees you, when you shoot it, or when its hold time runs out (18 s for the first bot, 7 s more for each next one). It walks a route around walls and cover, heads to where it last saw you, and fights when it has sight. Routes come from a grid over the layout (`ZSNav.h`); `Tests/NavTest.cpp` checks every key spot can reach every other.

Scale: 1 pixel on the reference image = 9 cm, so the map is about 94 m by 73 m. Corridors are 5 to 7 m wide.

## How to change the layout

Every wall, crate, light and spawn point in `ZSArena.cpp` is written as a **pixel position on the reference image**. To move something, open the image in any editor that shows pixel coordinates, find the new spot and change the numbers. Pixel up is the game's +X and pixel right is +Y.

All of these are in `ZSStillpointLayout.h`:

- `Outer`: the facility's outer wall, one closed loop.
- `RockBLink`, `RockBTop`, `RockEast`, `RockSouthW`, `RockSouthE`: walled rock masses.
- `Run...` arrays: short open walls (spawn rooms, doorways, mid dividers, A door posts). Add a new one to `Walls` too.
- `Blocks`: cover, as left, top, right, bottom pixel and height in metres.
- `Lights`, `Alarms`, `Breakers`, `SentinelSpots`, `SiteA`, `SiteB`.
- `PxToCm`, `WallHeight`: overall scale and height. Brightness is `LightCandela` in `ZSArena.cpp`.

After moving walls, run the navigation test (`g++ -std=c++17 Tests/NavTest.cpp -o navtest && ./navtest`, or `cl /std:c++17 /EHsc Tests\NavTest.cpp` on Windows). It fails if a spot became unreachable.

## Not done yet

- The spawn barriers are visual; the game mode freezes the player during the buy phase instead.
- Nothing here has been compiled or played yet.
- It's still generated when you press Play, so you can't edit it in the Unreal editor's viewport yet.
