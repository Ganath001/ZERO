# ZERO / Zero Strike

Unreal Engine 5.8 C++ prototype of the v04 courtyard. The level is generated at runtime using engine shapes. The empty Entry map before Play is expected.

## Windows playtest

1. Extract the repository ZIP. Install Unreal Engine 5.8 and Visual Studio 2026 with Game development with C++ and the Windows SDK.
2. Right-click ZeroStrike.uproject and choose Generate Visual Studio project files. In the solution, build ZeroStrike in Development Editor / Win64.
3. Open ZeroStrike.uproject, press Play and click inside the viewport. Practice against stationary targets, then press Enter to reset and start a two-minute match.

Clear five sentinels before time or health runs out. Cover blocks sight. A win earns 25 RP and a loss costs up to 15 RP. The next round starts automatically.

| Input | Action |
| --- | --- |
| WASD / Shift / Space | Move / sprint / jump |
| Q | Dash in your movement direction, three-second cooldown |
| Mouse / left / right | Look / fire / zoom |
| 1, 2, 3 / R | Switch slot / reload |
| Shift + F1 / Escape | Release mouse / stop editor play |

## Playtest checklist

- Verify the player starts facing the central gate, the clock stays at 2 minutes in practice and targets stay active.
- Press Enter. Check five moving sentinels, health, ammo and a running clock.
- Check that cover blocks hits, Q displays a cooldown and the summary reports accuracy.
- Check that the next round resets health and ammo and preserves RP.

Source prototype only. Build and runtime validation are pending.

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for which file owns which part of the game.
