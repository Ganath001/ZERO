# Rendering and performance

Owned by Claude's rendering thread. Files: `ZSRender.h/.cpp`, `ZSInstancer.h/.cpp`,
`Config/DefaultEngine.ini` (renderer section), `Config/DefaultScalability.ini`.

**Status: written without Unreal, not compiled or run yet.** Every number below is a first
guess to tune by eye in the editor.

## Look: an enclosed retro shelter
No sky, sun or clouds. `ZSRender::SetupEnvironment(World)` runs at the end of `ZSArena::Build`:
- **Fixtures**: every near-white point light becomes a slightly green-white fluorescent tube
  (about 3 in 4) or a warm sodium lamp (1 in 4), chosen from its position. Tube-sized source
  for soft shadows, extra Lumen bounce, glow in the haze. Tagged `ZS.Fixture`. Red alarms and
  amber emergency lamps are left alone.
- **Fill**: a 0.25 lux shadowless directional light so corners are never pitch black when
  Lumen is off. It adds no Lumen bounce.
- **Haze**: thin warm-grey height fog starting at 8 m, volumetric on High/Ultra.
- **Camera** (one unbound post-process volume): histogram auto exposure clamped to EV100 2-5
  (the floor keeps a blackout dark), local exposure to keep enemies in shade readable,
  subtle bloom, light vignette, SSAO. Off: motion blur, chromatic aberration, lens flare,
  film grain. Grade: warm creamy highlights, faintly teal shadows.

Re-run in game with `zs.gfx.Environment`.

## Presets
`UZSGraphics` (game-instance subsystem). Console: `zs.gfx.Preset Low|Medium|High|Ultra`,
`zs.gfx.FrameCap <fps>` (0 = uncapped), `zs.gfx.Benchmark`. A packaged game benchmarks the
PC on first launch and saves the choice to GameUserSettings.ini `[ZeroStrike.Graphics]`. In
the editor nothing is applied until you type a command. The settings menu can call
`ApplyPreset` / `SetFrameCap`.

| Preset | Engine level | Lumen | Shadows | Render scale (TSR) | Shadowed fixtures | GPU budget |
| --- | --- | --- | --- | --- | --- | --- |
| Low | 0 | off (SSAO + fill) | standard | 67% | 2 | 4 ms |
| Medium | 1 | off | standard | 77% | 6 | 6 ms |
| High | 2 | GI + reflections | virtual shadow maps | 100% | 16 | 8.3 ms (120 fps) |
| Ultra | 3 | GI + reflections, higher quality | virtual shadow maps | 100% | all (up to 64) | 11 ms |

Every preset: TSR, VSync off (latency), no motion blur or chromatic aberration, sharpening.
Target: 120 fps or more at High on a mid-range gaming GPU at 1440p; Low for 240 Hz or old GPUs.
Budget split at High: ~2 ms base pass and shadows, ~3 ms Lumen, ~1 ms haze and post, rest
for TSR, UI and headroom. Measure with `stat unit`, `stat gpu` and `ProfileGPU`.

## Instancing
`ZSInstancer::Consolidate(World)` (end of `ZSArena::Build` and `ZSRange::Build`) merges plain
static-mesh actors into one static hierarchical-instanced actor per (mesh, material,
collision, shadow, first tag). Stillpoint's several hundred cubes become a few dozen draws.
Static mobility lets virtual shadow maps and Lumen cache them.

Left alone: subclasses (sentinels), attached actors, hidden actors, multi-material meshes,
and anything tagged `ZS.NoInstance`, any other `ZS.` tag, or `Floor`. Give an actor one of
those tags if gameplay must find or change it on its own. `zs.gfx.Instancing 0` turns the
merge off for debugging (takes effect on the next map build).

## For imported art (environment kit)
- Enable Nanite on environment meshes on import; give non-Nanite props 3 LODs.
- Share one material instance per surface type so instancing groups stay few.
- Textures: 2K max for walls and floors, 1K for props, BC7/BC5 normals, mips on.

## Untested / to check in the editor
1. Compiles (UE 5.9). API names were written from memory of UE 5.x.
2. Brightness of fixtures vs. exposure band; fill too strong or too weak.
3. `stat unit` at each preset in Stillpoint; the output log line
   `ZSInstancer: merged N actors into M instanced groups`.
4. Shots still hit walls and cover (instances keep BlockAll collision); spawn barrier still hides.
