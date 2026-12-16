# Rendering and performance

Owned by Claude's rendering thread. Files: `ZSRender.h/.cpp`, `ZSInstancer.h/.cpp`,
`Config/DefaultEngine.ini` (renderer section), `Config/DefaultScalability.ini`.

**Status: written without Unreal, not compiled or run yet.** Every number below is a first
guess to tune by eye in the editor.

## Look: an underground research bunker
No sky, sun or clouds. `ZSRender::SetupEnvironment(World)` runs at the end of `ZSArena::Build`:
- **Fixtures**: every near-white point light becomes a neutral 5000 K panel (about 3 in 4) or
  a warmer 3800 K one (1 in 4), chosen from its position. Panel-sized source for soft
  shadows, screen-space contact shadows, extra Lumen bounce, glow in the haze. Tagged
  `ZS.Fixture`. Red alarms and amber emergency lamps are left alone.
- **Cove LEDs** (so ceilings are never black): along every closed Stillpoint wall polygon, on
  the room side, a warm LED strip on a graphite bracket at 550 cm (just under the kit's wall
  cove lip) with a shadowless rect light per strip of up to 8 m, aimed up and out to wash the
  ceiling; plus a thin teal guide strip at 34 cm. Emissive looks `MI_Kit_LedWarm`,
  `MI_Kit_LedTeal`, `MI_Kit_Graphite` from the environment kit when imported, flat colours
  otherwise. Rect lights tagged `ZS.Cove`. Tune `CoveCandelaPerM` in `ZSRender.cpp`.
- **Fill**: a 0.25 lux shadowless directional light so corners are never pitch black when
  Lumen is off. It adds no Lumen bounce.
- **Haze**: thin warm-grey height fog starting at 8 m, volumetric on High/Ultra.
- **Camera** (one unbound post-process volume): histogram auto exposure clamped to EV100 2-5
  (the floor keeps a blackout dark), local exposure to keep enemies in shade readable,
  subtle bloom, light vignette, SSAO. Off: motion blur, chromatic aberration, lens flare,
  film grain. Grade: warm creamy highlights, faintly teal shadows.

Re-run in game with `zs.gfx.Environment`.

## Presets and the settings page
`UZSGraphics` (game-instance subsystem). Main menu > SETTINGS (`ZSSettings.h/.cpp`) is the
player-facing page: window mode, resolution (every mode the monitor reports, up to 4K and
above), frame rate limit (30-360 or unlimited), VSync, FPS counter, quality preset, render scale
(Auto or 50-100%), and each engine scalability group. Changing one group makes the preset
Custom; the Zero Strike extras below then follow the Shadows and Post-processing groups.
Changes wait for APPLY, then save to GameUserSettings.ini (engine keys plus
`[ZeroStrike.Graphics]` and `[ZeroStrike.Controls]`). Presets no longer touch VSync or the
frame limit. `bSmoothFrameRate` is off in DefaultEngine.ini so unlimited is really unlimited.
Console: `zs.gfx.Preset Low|Medium|High|Ultra`, `zs.gfx.FrameCap <fps>` (0 = unlimited),
`zs.gfx.Benchmark`, `zs.input.Sensitivity`, `zs.input.InvertY`. A packaged game benchmarks the
PC on first launch. In the editor nothing is applied at startup; the page still applies when
used (window mode and resolution only change in Standalone or a packaged build).

| Preset | Engine level | Lumen | Shadows | Render scale (TSR) | Shadowed fixtures | GPU budget |
| --- | --- | --- | --- | --- | --- | --- |
| Low | 0 | off (SSAO + fill) | standard | 67% | 2 | 4 ms |
| Medium | 1 | off | standard | 77% | 6 | 6 ms |
| High | 2 | GI + reflections | virtual shadow maps | 100% | 16 | 8.3 ms (120 fps) |
| Ultra | 3 | GI + reflections, higher quality | virtual shadow maps | 100% | all (up to 64) | 11 ms |

Ultra also sharpens virtual shadow maps one level, halves the volumetric haze grid size
(crisper light shafts), doubles TSR history resolution (less shimmer on thin edges) and
traces Lumen reflections on rougher metal. Every preset: TSR, no motion blur or chromatic aberration, sharpening.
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
- Nanite: the kit's import sets it on the baked Stillpoint meshes. For anything else under
  `/Game/Environment`, run `Tools/Render/enable_nanite.py` in the editor (on above 2,000
  triangles). Give non-Nanite props 3 LODs.
- Pipeline-state precaching is on, so first use of a material shouldn't hitch mid-round.
- Share one material instance per surface type so instancing groups stay few.
- Textures: 2K max for walls and floors, 1K for props, BC7/BC5 normals, mips on.

## Untested / to check in the editor
1. Compiles (UE 5.9). API names were written from memory of UE 5.x.
2. Brightness of fixtures vs. exposure band; fill too strong or too weak.
3. `stat unit` at each preset in Stillpoint; the output log line
   `ZSInstancer: merged N actors into M instanced groups`.
4. Shots still hit walls and cover (instances keep BlockAll collision); spawn barrier still hides.
