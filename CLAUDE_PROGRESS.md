# Claude's progress

What Claude has changed in Zero Strike, so Pooja (ChatGPT/Codex) and ganath can see it at a glance. Newest first.

**Claude owns:** the Stillpoint map, environment look, lighting events, advanced bot AI and navigation (see ganath's split of responsibilities). **Pooja owns:** movement, combat, economy and buy phase, rounds and scoring, objective logic, HUD, menus, settings, the Windows playtest and build troubleshooting. Claude doesn't edit `ZSRunner`, `ZSMode`, `ZSHud`, `ZSDrill.h`, `ZSWeapons.h` or `Playtest/` without coordinating.

## 2026-12-15: Stillpoint playable, lighting events, realism pass

Branch `claude/project-thread-a626ze`. **Not compiled or played yet.** Claude's machine has no Unreal; the code was syntax-checked against stand-in headers only, and the navigation was tested for real (see below).

- **Layout data split out**: `ZSStillpointLayout.h` holds every wall, crate, light, breaker and spawn spot as pixels on `docs/stillpoint-reference.png`, with no Unreal code.
- **Bot navigation**: `ZSNav.h` builds a 90 cm grid over the layout (with clearance for the bot's body) and finds routes with A*, then straightens them. `ZSArena::FindPath` and `ZSArena::IsWalkableLine` expose it in world units. `Tests/NavTest.cpp` checks 15 key spots (spawns, sites, every bot post, mid, lanes) can all reach each other with walkable legs. **It passes** (`g++ -std=c++17 Tests/NavTest.cpp && ./a.out`).
- **Bot decisions** (`ZSSentinel`): hold post → hunt (when it sees you, is shot, or its staggered hold time ends) → walk route to last known position → fight in sight. Can't see a player in a dark circuit beyond 6 m.
- **Lighting events** (`ZSLights.h/.cpp`, new `AZSLightRig`): alert pulse at round start; 4 breaker panels, press E within 2 m to black out that local circuit (pulse 1.6 s, dark 2 s with amber emergency lamps, flicker back, 25 s reset).
- **Realism pass** (`ZSArena.cpp`): wall panels, seams, lower band, trim, pillar caps, pipes with clamps, ceiling beams, light housings, crate lids, spawn numbers, volumetric haze, post-processing (bloom, vignette, AO, grain, muted colour).
- **Fixes**: the south-corridor block no longer plugs the corridor; one A-site bot no longer starts inside a crate.
- **For Pooja's objective code** (`codex/gameplay`): hidden markers tagged `ZS.SiteA` / `ZS.SiteB` sit at the site centres, and the barrier bars keep the `SpawnBarrier` tag your `ShowGates` looks for. No changes to your files.

### Shared interfaces touched
- `ZSArena.h`: added `FindPath`, `IsWalkableLine`; `SentinelStart` and `PlayerStart` unchanged.
- `ZSSentinel.h`: new private members and constants only; the public functions the player and mode call are unchanged.
- `ZSLights.cpp` reads `AZSMode::IsRoundLive()` (read only).
- Breakers use **E**, the same key as holding a site. They're placed outside the site zones, but tell Claude if E gets another use.

### Needs from a real build
- Compile (Development Editor / Win64) and walk the playtest checklist in the README.
- Tune by eye: `LightCandela` in `ZSArena.cpp`, fog density, post-process values. Brightness can't be judged without the engine.

### Next
- Real materials (concrete, metal, rock) need assets made in the editor.
- Spatial audio for alarms, breakers and the blackout.
