# ZERO / Zero Strike

Unreal Engine 5.9 C++ prototype on the Stillpoint underground map (see [docs/STILLPOINT.md](docs/STILLPOINT.md)). The level is generated at runtime using engine shapes. The empty Entry map before Play is expected.

## Windows playtest

1. Clone the main branch with Git LFS installed. Run `git lfs pull` in the checkout. Use Unreal Engine 5.9, Visual Studio 2026 with Game development with C++, and the Windows SDK.
2. Right-click ZeroStrike.uproject and generate Visual Studio project files. Build ZeroStrikeEditor for Development Editor / Win64.
3. Open ZeroStrike.uproject in the full editor first. Wait for the first-run asset imports and shader compilation to finish before pressing Play. Standalone game sessions skip editor-only imports.
4. Choose Free Roam. Press B to select each item, 1 or 2 to swap slots, and Y to inspect after the draw finishes. Check the glove curl, idle movement, return pose and neon strips. The Output Log should say `Field art ready: 7 first-person models`.

### Veil in each mode

Veil occupies enemy slot zero. Competitive keeps all five opponents. In Free Roam she is the only opponent and returns after four seconds. A player defeat resets the encounter after two seconds. The Range keeps her on the first lane as a stationary practice target.

The full editor imports the template skeleton and Veil from the tracked FBX on first launch. Check the Output Log for `Veil Azure rig active`. If the compatible skeleton or material is missing, the game uses fallback art.

### Field art handoff

- The seven first-person meshes are committed in `Content/RosterArt/Field`. They load through `ZSFieldModels.cpp` and use `Content/ZSModels/Field/M_FieldNeon.uasset`. The material was saved in 5.9. Blender is unnecessary for playing.
- To regenerate the mesh data from the repository root, run `blender --background Art/Field/Neon.blend --python Art/Field/export.py` with Blender 5.3. Keep the seven root names and inventory order intact. Reopen Play after changing the data.
- Finger pivots live in `ZSGloves.cpp`. The draw, idle and inspection curves run in `AZSRunner::UpdateCamera`. Each digit rotates from its base. Individual knuckles are not rigged.
- The runtime shader uses vertex color for tint, alpha for glow, and UV0 for metallic and roughness. Blender procedural shading and studio lighting are preview-only. Third-person characters and body swaps use their existing presentation.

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
