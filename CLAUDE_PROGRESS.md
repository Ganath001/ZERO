# Claude progress: environmental and spatial audio

Status: **paused** (2026-12-15, at the person's request; lower-priority workstream). No PR yet.

## Done
- `Source/ZeroStrike/ZSAudioSynth.h`: engine-free procedural sound generators (room tone, light buzz,
  vent, water drips, alarm klaxon, emergency generator, power-down/power-up one-shots, gunshot).
  No audio assets, so nothing to license. Compiles with g++ -std=c++17 -Wall (native smoke test only);
  never built in Unreal, never listened to in game.
- Not yet included by any game file, so it cannot affect the build or Pooja's work.

## Planned next (when resumed)
- `ZSAudio.h/.cpp`: a `UWorldSubsystem` that starts itself (no edits to ZSMode/ZSRunner/ZSArena), wraps each
  generator in a `USoundWaveProcedural`, and places 3D emitters at actors tagged `CeilingLight` and
  `AlarmLight`, keeping only the nearest few playing to save voices.
- Runtime `USoundAttenuation` (natural falloff, line-trace occlusion, air absorption, reverb send).
- Reverb zones via `UGameplayStatics::ActivateReverbEffect` chosen from the player's position
  (spawn rooms small, sites large, corridors tunnel-like).
- Hooks `ZSAudio::SetBlackout(World,bool)`, `ZSAudio::SetAlarm(World,bool)`, `ZSAudio::PlayShot(World,Loc)`
  for the lighting and gameplay code; blackout also auto-detected from ceiling light intensity.
- Native preview tool that writes each sound to .wav for listening outside Unreal.
