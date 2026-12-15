# Stillpoint (underground)

The first Zero Strike map, built from `docs/stillpoint-reference.png`. All of it lives in `Source/ZeroStrike/ZSArena.cpp`.

![Overview](stillpoint-preview/overview.png)

## What's in it

- **Attacker spawn (01)**, bottom left. The player starts here facing the blue spawn barrier. A side door leads right into the south corridor.
- **Defender spawn (02)**, top right. Its barrier opens south toward A; a side door opens west toward the long top corridor.
- **Site B**, top left, and **site A**, bottom right, each with an orange painted boundary, a big floor letter and concrete cover.
- **Mid**: the open area in the middle with low cover, the two chevron lanes heading south, and the big wall block in the south corridor.
- Five walled-in **rock masses** that shape the lanes, all walls 6 m high under a ceiling.
- 28 white ceiling strip lights and 10 red alarm lamps, all tagged (`CeilingLight`, `AlarmLight`) so a later feature can flicker or kill them.

Scale: 1 pixel on the reference image = 9 cm, so the map is about 94 m by 73 m. Corridors are 5 to 7 m wide.

## How to change the layout

Every wall, crate, light and spawn point in `ZSArena.cpp` is written as a **pixel position on the reference image**. To move something, open the image in any editor that shows pixel coordinates, find the new spot and change the numbers. Pixel up is the game's +X and pixel right is +Y.

- `Outer`: the facility's outer wall, one closed loop.
- `RockBLink`, `RockBTop`, `RockEast`, `RockSouthW`, `RockSouthE`: walled rock masses.
- `WallRuns`: short open walls (spawn rooms, doorways, mid dividers, A door posts).
- `Blocks`: cover, as left, top, right, bottom pixel and height in metres.
- `Lights`, `Alarms`, `SentinelSpots`, `SiteA`, `SiteB`.
- `PxToCm`, `WallHeight`, `LightCandela`: overall scale, height and brightness.

## Not done yet

- The spawn barriers are visual only. They don't block anyone, and nothing lowers them when the round starts.
- The right-hand panels of the reference image (alert pulse, 2-second blackout) are lighting events, not built yet. The lights are tagged so they can be added.
- Sentinels walk straight at the player, so in this maze they get stuck on walls. They need navigation (a NavMesh) next.
- It's still generated when you press Play, so you can't edit it in the Unreal editor's viewport yet.
