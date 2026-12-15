# Claude progress: performance (paused)

Paused on 2026-12-15 at ganath's request: only the Stillpoint map and enemy AI continue for now.
No code was written on this branch. This is the plan to pick up later.

## Findings (main at 9557e81)
- ZSArena::Build spawns every wall, kick strip, pillar, seam, paint stroke, crate and barrier bar
  as its own AStaticMeshActor (several hundred actors, one draw call or more each).
- 28 ceiling + 10 alarm point lights are Movable; only 2 cast shadows.
- No scalability presets, frame cap or frame-time tracking exist yet.

## Plan
1. `ZSInstancer.h/.cpp`: `ZSInstancer::Consolidate(UWorld*)` merges plain AStaticMeshActors
   (no parent/children, not a subclass, no `ZS.` marker tag, no `ZS.NoInstance` tag) into one
   static HISM actor per (mesh, material, collision, shadow, first tag). The group keeps the tag,
   so codex/gameplay's `SpawnBarrier` hiding still works. Hook: one call at the end of ZSArena::Build.
2. `ZSPerformance` game-instance subsystem: Competitive/Low/Medium/High/Ultra presets over the
   engine scalability groups, saved in GameUserSettings; `zs.Quality` console command; uncapped
   or capped `t.MaxFPS`, VSync off; optional dynamic resolution. Settings UI stays Pooja's; she
   calls the API.
3. Frame budget: 144 fps competitive target (6.9 ms), 60 fps minimum spec; a `zs.PerfStats`
   overlay with rolling average and 1% lows, using on-screen debug messages (no ZSHud change).
