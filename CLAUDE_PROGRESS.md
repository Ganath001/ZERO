# Claude progress log

## Advanced visual effects (paused 2026-12-15)

Paused at the person's request before any code was written. Nothing here changes the game.

### What was inspected
- `main` at 9557e81 and `codex/gameplay` at e314d9a.
- Shot visuals today are `DrawDebugLine` calls in `ZSRunner.cpp` (player tracer) and `ZSSentinel.cpp` (sentinel tracer). Debug lines are stripped from Shipping builds, so a packaged game shows no tracers.
- There are no assets in `Content/`; everything is built from `/Engine/BasicShapes`. A packaged build may not cook those engine meshes unless they are listed in `DirectoriesToAlwaysCook`.
- Atmosphere today is one `AExponentialHeightFog` in `ZSArena.cpp`. There is no post-process volume.

### Planned design (for when work resumes)
- New files only: `ZSEffects.h/.cpp`, a `UTickableWorldSubsystem` that creates itself in game and PIE worlds, so nobody has to spawn it.
  - Pooled instanced meshes (one draw call each) for tracers, muzzle flash cores, impact sparks, dust puffs and bullet marks, plus a small pool of point lights for muzzle and impact glow.
  - Floating dust motes around the camera, and an unbound post-process volume (bloom, vignette, light film grain, slight fringe) with a `Hurt(Strength)` pulse.
  - Static calls for gameplay code: `Shot(World, Muzzle, Impact, Normal, bHitWorld)`, `EnemyShot(...)`, `Burst(World, Location)`, `Hurt(World, Strength)`.
  - Console variable `zs.VFX.Quality` (0 to 2) to scale pool sizes.
  - Optional `/Game/VFX/M_ZSGlow` unlit material if present, falling back to `BasicShapeMaterial`.
- `ZSVfxMath.h`: engine-free maths (tracer travel, spark integration, mote wrapping), unit-tested with g++ outside Unreal.
- `Config/DefaultGame.ini`: add `/Engine/BasicShapes` to `DirectoriesToAlwaysCook`.
- Integration needs Pooja: replace the two `DrawDebugLine` calls with `ZSEffects::Shot` / `EnemyShot`, and call `ZSEffects::Hurt` from `AZSRunner::ReceiveHit`. Propose this to her before touching `ZSRunner.cpp` or `ZSSentinel.cpp`.
- Leave lighting, blackout and the fog in `ZSArena.cpp` to the Stillpoint work.
