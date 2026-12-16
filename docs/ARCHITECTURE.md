# How Zero Strike is put together

The game is plain Unreal C++ in `Source/ZeroStrike/`. Each part of the game has its own file pair, so two people (or two AIs, such as Claude and ChatGPT) can each work on a different part without stepping on each other.

## Which file owns what

| Part | Files | Owns |
| --- | --- | --- |
| Player | `ZSRunner.h/.cpp` | Mouse look, movement (physics in `ZSMovement`), walk, crouch, jump, dash, weapon switching, reloading and shooting. Player health. |
| Rifle view model | `ZSViewWeapon.h/.cpp` | AK-9 Vermillion in first person: fits the imported mesh, aim, sway, bob, recoil, reload dip, inspect (Y), muzzle flash. Reads `Slot`, `Cool`, `Loading` only. Import with `Tools/Vermillion`. |
| Weapons | `ZSWeapons.h` | Weapon names, magazine size, damage, fire rate, reload time and range. Balance changes go here. |
| Enemies | `ZSSentinel.h/.cpp` | Sentinel bot behaviour: holding a post, hunting along routes, strafing, shooting back, taking damage, headshots. |
| Runtime models | `ZSModel.h/.cpp`, `Content/ZSModels/*.zsm` | Loads Zero Strike's own model files at runtime (no editor import) as procedural meshes with joint pivots. `Sentinel.zsm` is the armoured human enemy body. Format described in `ZSModel.h`. |
| Match rules | `ZSMode.h/.cpp` | Practice mode, the round clock, win and loss, RP rating, saving RP, resetting rounds. |
| Level | `ZSArena.h/.cpp` | Builds the Stillpoint map: walls, cover, lights, site markings, where everyone spawns, and route finding for bots. See [STILLPOINT.md](STILLPOINT.md). |
| Map data | `ZSStillpointLayout.h` | Stillpoint's layout as pixel positions on the reference image. No Unreal code, so tests can use it. |
| Navigation | `ZSNav.h`, `Tests/NavTest.cpp` | Grid path finding over the layout, with a test that runs without Unreal. |
| Advanced AI | `ZSTactics.h/.cpp`, `ZSNavGrid.h`, `ZSBrain.h`, `Tests/AI/` | Runs the sentinels when `zs.ai.Advanced` is 1 (the default): a navigation and sight grid sampled from the built level, squad callouts, hearing, roles, utility decisions, cover, flanking and aim. `ZSNavGrid.h` and `ZSBrain.h` have no Unreal code and are tested in `Tests/AI`. With `zs.ai.Advanced 0` the sentinel's own hold/hunt code in `ZSSentinel.cpp` runs instead. |
| Lighting events | `ZSLights.h/.cpp` | Alert pulse, breaker blackouts, emergency lamps, and the "is it dark here" check bots use. |
| HUD | `ZSHudPro.h/.cpp` | Everything drawn on screen in play; shows and hides the main menu and switches mouse input. |
| Main menu | `ZSMenu.h/.cpp` | Slate main menu with clickable mode buttons (Competitive, Free Roam, Range), Resume and Quit. |
| Firing range | `ZSRange.h/.cpp` | The Range mode's lanes, targets spots and lights. |
| Rendering | `ZSRender.h/.cpp`, `ZSInstancer.h/.cpp` | Fixture tones, haze, camera look, graphics presets, instancing. See [RENDERING.md](RENDERING.md). |
| Sound | `ZSAudio.h/.cpp`, `ZSAudioSynth.h` | Gun shots, reloads, dry clicks, weapon switch, hit/headshot/kill confirms, enemy shots in 3D. All synthesised in code; `Tools/AudioPreview` writes them to .wav. |
| Module | `ZeroStrike.h/.cpp`, `ZeroStrike.Build.cs` | Engine boilerplate. Only touch this to add an engine module dependency. |

## How the parts talk to each other

- `AZSMode` (match rules) is the hub. It holds the player (`Player`), the sentinels (`Sentinels`) and the match state (`Warmup`, `Clock`, `Left`, `RP`, `Finish`, hit stats).
- When the player spawns, `AZSRunner::BeginPlay` calls `AZSMode::BeginSession`, which builds the level with `ZSArena::Build` and resets the round.
- The player's shot calls `AZSSentinel::TakeShot`. When that returns true, the player calls `AZSMode::OnSentinelDown`.
- `AZSSentinel::Tick` first calls `UZSTactics::Drive`, which returns true when the advanced AI handled the bot. The advanced AI reads `AZSMode` (`Player`, `Sentinels`, `Clock`, `Attempts`, `IsRoundLive`) and never writes it.
- A sentinel's shot calls `AZSRunner::ReceiveHit`. Sentinels walk routes from `ZSArena::FindPath` and ask `AZSLightRig::IsDarkAt` before they can see the player.
- `AZSLightRig` reads `AZSMode::IsRoundLive()` to run the alert pulse when a round goes live. Breakers use the E key, the same key as holding a site; the breakers sit outside the site zones.
- Sentinels only act while `AZSMode::IsRoundLive()` is true. The player is frozen while `IsShowingResult()` is true.
- The HUD only reads. It never changes game state.

`AZSMode` must keep its name: `Config/DefaultEngine.ini` points at `/Script/ZeroStrike.ZSMode`.

## Working in parallel

1. One task, one branch, one pull request. Name the branch after the task, for example `chatgpt/weapon-balance` or `claude/sentinel-ai`.
2. Stay inside the files of the part you're working on. If you need to change a header that other parts call (the functions listed above), say so in the pull request, because it can break the other person's work.
3. Don't reformat or rename things outside your part.
4. Before merging, the game must build in Development Editor / Win64 and pass the playtest checklist in the README.
5. When you add a new part (sound, a new enemy type, a menu), give it its own `ZS<Name>.h/.cpp` pair and add a row to the table above.

## Not done yet

- Input is read key by key in `AZSRunner::Tick`, not through Enhanced Input, so controls can't be rebound.
- The level is generated when you press Play, so it can't be edited in the Unreal editor yet. Edit `ZSStillpointLayout.h` instead.
- Tracers are debug lines, which don't appear in a packaged Shipping build.
