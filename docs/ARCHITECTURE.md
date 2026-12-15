# How Zero Strike is put together

The game is plain Unreal C++ in `Source/ZeroStrike/`. Each part of the game has its own file pair, so two people (or two AIs, such as Claude and ChatGPT) can each work on a different part without stepping on each other.

## Which file owns what

| Part | Files | Owns |
| --- | --- | --- |
| Player | `ZSRunner.h/.cpp` | Mouse look, movement, sprint, jump, dash, weapon switching, reloading and shooting. Player health. |
| Weapons | `ZSWeapons.h` | Weapon names, magazine size, damage, fire rate, reload time and range. Balance changes go here. |
| Enemies | `ZSSentinel.h/.cpp` | Sentinel bot behaviour: chasing, strafing, shooting back, taking damage, headshots. |
| Match rules | `ZSMode.h/.cpp` | Practice mode, the round clock, win and loss, RP rating, saving RP, resetting rounds. |
| Level | `ZSArena.h/.cpp` | The Stillpoint map: walls, cover, lights, site markings and where everyone spawns. See [STILLPOINT.md](STILLPOINT.md). |
| HUD | `ZSHud.h/.cpp` | Everything drawn on screen. |
| Character models | `ZSBody.h/.cpp` | The base humanoid model (joints and body pieces) and the subsystem that gives sentinels and the player a body as they spawn. Hitboxes stay on the owners. |
| Module | `ZeroStrike.h/.cpp`, `ZeroStrike.Build.cs` | Engine boilerplate. Only touch this to add an engine module dependency. |

## How the parts talk to each other

- `AZSMode` (match rules) is the hub. It holds the player (`Player`), the sentinels (`Sentinels`) and the match state (`Warmup`, `Clock`, `Left`, `RP`, `Finish`, hit stats).
- When the player spawns, `AZSRunner::BeginPlay` calls `AZSMode::BeginSession`, which builds the level with `ZSArena::Build` and resets the round.
- The player's shot calls `AZSSentinel::TakeShot`. When that returns true, the player calls `AZSMode::OnSentinelDown`.
- A sentinel's shot calls `AZSRunner::ReceiveHit`.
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
- The level is generated when you press Play, so it can't be edited in the Unreal editor yet.
- Tracers are debug lines, which don't appear in a packaged Shipping build.
