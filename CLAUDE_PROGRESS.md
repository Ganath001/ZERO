# Claude progress log

## Multiplayer architecture (paused 2026-12-15)

Paused at the person's request before any code was written. Nothing here changes the game.

### What was inspected
- `main` at 9557e81 (split modules + Stillpoint map) and `codex/gameplay` at e314d9a (Pooja's objective drill, buy phase, crouch, Playtest/ Win32 preview, UE 5.9).
- The game is single-player only today: `AZSMode` holds one `Player` pointer, input is polled in `AZSRunner::Tick`, combat calls functions directly, and nothing is replicated.

### Planned design (for when work resumes)
- Dedicated-server authoritative model; add `ZeroStrikeServer.Target.cs` (needs a source-built engine).
- New files only, so Pooja's files stay untouched:
  - `ZSNetCore.h`: engine-independent lag-compensation history buffer, ray-vs-capsule test and fire-rate gate, unit-tested with g++ outside Unreal.
  - `AZSGameState`: replicated phase, round, team scores, phase end time (server world time instead of a ticking float).
  - `AZSPlayerState`: replicated team, kills, deaths, credits, armor, alive.
  - `UZSHitHistoryComponent` + `UZSNetCombatComponent`: server-side rewind hit validation via Server RPC, damage through `ApplyPointDamage`, cosmetic tracer multicast.
- Arena should be built deterministically on every machine rather than replicated.
- Integration needs changes in Pooja's files (`ZSMode` GameState/PlayerState classes and multi-player handling, `ZSRunner` fire path and `TakeDamage`). These must be proposed to the person before touching them.
