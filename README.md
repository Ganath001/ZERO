# ZERO / Zero Strike

Unreal Engine 5.8 C++ prototype on the Stillpoint underground map (see [docs/STILLPOINT.md](docs/STILLPOINT.md)). The level is generated at runtime using engine shapes. The empty Entry map before Play is expected.

## Windows playtest

1. Extract the repository ZIP. Install Unreal Engine 5.8 and Visual Studio 2026 with Game development with C++ and the Windows SDK.
2. Right-click ZeroStrike.uproject and choose Generate Visual Studio project files. In the solution, build ZeroStrike in Development Editor / Win64.
3. Open ZeroStrike.uproject, press Play and click inside the viewport. Practice against stationary targets, then press Enter to reset and start a two-minute match.

Clear five sentinels before time or health runs out. Cover blocks sight. A win earns 25 RP and a loss costs up to 15 RP. The next round starts automatically.

| Input | Action |
| --- | --- |
| WASD / Shift / Ctrl or C / Space | Move (run) / walk quietly / crouch / jump |
| Q | Dash in your movement direction, three-second cooldown |
| Mouse / left / right | Look / fire / zoom |
| 1, 2, 3 / R | Switch slot / reload |
| Shift + F1 / Escape | Release mouse / stop editor play |

## Playtest checklist

- Verify the player starts in attacker spawn (01) facing the blue barrier, the clock stays at 2 minutes in practice and targets stay active.
- Walk the map: both spawns, both sites, mid and the south corridor. Note any wall you can walk through or spot that's too dark.
- At a breaker panel (green lamp), press E: nearby lights pulse, go dark for 2 s with amber emergency lamps, then come back. The lamp turns red for 25 s.
- In a round, check bots leave their posts and find their way around walls to you instead of getting stuck.
- Bot AI: in a round, type `zs.ai.Debug 1` in the console (`~`) to see each bot's plan, route and facing. Check anchors hold their site, the lurker flanks, the rotator runs to the site you were spotted near, hurt bots break off into cover, and firing a shot draws nearby bots. `zs.ai.Skill 0..1` sets difficulty from the next round; `zs.ai.Advanced 0` switches back to the simpler bots.
- Press Enter. Check five moving sentinels, health, ammo and a running clock.
- Check that cover blocks hits, Q displays a cooldown and the summary reports accuracy.
- Check that the next round resets health and ammo and preserves RP.

Source prototype only. Build and runtime validation are pending.

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for which file owns which part of the game.
