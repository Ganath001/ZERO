# Free ready-made assets

Nothing to do by hand: open the project in Unreal and wait for the first start to finish
(the Output Log says "Zero Strike: adding free characters, weapons and props" and "importing
the shelter kit materials"). Then press Play.

What happens on that first start (`Content/Python/init_unreal.py`):
1. `Tools/EnvKit/import_envkit.py` rebuilds the wall, floor and metal materials from the
   Poly Haven photo textures in `Content/Environment/Kit/Source/Textures`.
2. `import_free_assets.py` copies Unreal's own template mannequin, first-person arms, rifle
   and animations from your engine's `Templates` folder into `Content/`, and imports the
   Poly Haven props from `Content/Environment/Props/Source`.

In game (all fall back to the old code-built versions if something is missing):
- Enemies: animated soldier with a rifle; idle, walk, run (speed-matched, no sliding),
  fire, hit and death.
- You: first-person arms holding the rifle, with idle, fire and reload animations.
- Map: cover crates are stacks of real military crates (same collision), real barrels,
  steel shelves, ceiling fluorescent fixtures, fire extinguishers by the breakers.

## If something looks off
| Problem | Console fix (backtick key) |
|---|---|
| Enemies walk sideways or backwards | `zs.enemy.Yaw -90` (or `0`, `180`), then restart Play |
| Enemies too big or small | `zs.enemy.Height 180` |
| Arms point the wrong way | `zs.arms.Yaw 90` (or `0`, `180`) |
| Arms too high / low / close | `zs.arms.Offset 0 0 -5` (forward right up, cm) |
| Want the old floating Vermillion back | `zs.vm.Arms 0`, restart Play |
| Want the old code-built enemies | `zs.enemy.Real 0`, restart Play |

Tell Claude the values that worked so they can become the defaults. If characters or the
rifle don't show at all, send Claude `Saved/ZeroStrike/free_assets_report.txt` and the
`ZSAssets:` lines from the Output Log.

## Your own models
Import any mesh and animations into `/Game/ZSAssets/Enemy`, `/Game/ZSAssets/Arms` or
`/Game/ZSAssets/Weapons` (for example a Mixamo soldier with its rifle animations, named so
they contain Idle / Walk / Run / Fire / Hit / Death / Reload) and they win over the template
ones.

## Refreshing the Poly Haven files
`python Tools/FreeAssets/fetch_polyhaven.py` (plain Python 3 plus numpy). Asset choices are at
the top of that script; credits in `docs/CREDITS.md`.
