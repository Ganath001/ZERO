# Claude's progress

What Claude has changed in Zero Strike, so Pooja (ChatGPT/Codex) and ganath can see it at a glance. Newest first.

**Claude owns:** the Stillpoint map, environment look, lighting events, advanced bot AI and navigation (see ganath's split of responsibilities). **Pooja owns:** movement, combat, economy and buy phase, rounds and scoring, objective logic, settings, the Windows playtest and build troubleshooting. Claude doesn't edit `ZSRunner`, `ZSMode`, `ZSHud`, `ZSDrill.h`, `ZSWeapons.h` or `Playtest/` without coordinating.

## 2026-12-17: Performance pass (lights, background cap, frame timings)

Branch `claude/project-thread-as1vdi`. **Not compiled or played yet.**

- Map light budget per preset (`UZSGraphics::ApplyFixtureShadows`, `ZSRender.cpp`): every map light (point/rect/spot light actors) fades out past a draw distance: Low 40 m, Medium 50 m, High 70 m, Ultra never. Haze (volumetric) shadows from lights only on Ultra. Gun flashes, bomb lamp and body-swap glows are untouched.
- Background frame cap (`zs.gfx.BackgroundFps`, default 30, 0 = off): when the window loses focus (alt-tab) the game drops to 30 fps, and back to your own cap when it returns. Hosting an online game keeps at least 60 so friends aren't affected.
- FPS counter (settings page) now has a second line: CPU / DRAW / GPU milliseconds, the slowest in amber when under ~140 fps. Tells us which part to optimise next.
- Bots: enemy skeletal meshes use the engine's update rate optimisation (far bots animate less often); downed bots skip the procedural body animation.
- HUD size: `zs.ui.HudScale` (0.6-1.4, default 1) on top of resolution scaling.
- Touched shared files: `ZSHudPro.cpp/.h` (DrawFps, HUD scale only), `ZSSentinel.cpp` (two lines), `ZeroStrike.Build.cs` (RHI module).

## 2026-12-17: Smarter, deadlier bots and AI teammates

Branch `claude/project-thread-joqp1h`. **Not compiled or played yet.** Aim and burst rules checked with g++ (`Tests/AI`).

- Bot guns: bullets did 5 damage, one shot a second. Now rifle bursts (0.11 s apart, 1-6 rounds by range, short pause), 27 body / 81 head (`zs.ai.Damage`, `zs.ai.HeadMul`), skill 0.65 (`zs.ai.Skill`).
- Aim error model (`ZSBrain.h` `ShotOdds`): aim starts wide and settles in ~0.3 s, lags moving targets, worse while moving, recoil climbs in a burst, flinch when hit; head or chest aim; odds from the spread at that range. Bots only fire once turned to face the target and stop dead for each burst.
- Awareness: sight 60 m (was 30), 70 degree half cone with slower reaction at the edges, chest checked when the head is hidden, gunshots heard 60 m, running 20 m, callouts after 0.15 s, snap turn toward where a hit came from.
- Attackers stuck in spawn (after halftime): escorts now push the site with the carrier, bots never block each other, a bot with no path heads straight for its goal, and a jammed bot steps through what it's caught on. Bot run speed 500 (was 330).
- Teammates: 4 bots on your side (`zs.ai.Allies` 0-4), Competitive only, in your spawn room. Attacking they follow you and cover the angles beside you; defending two hold each site; they guard your plant and retake/defuse theirs. Sentinels see and shoot them; no friendly fire. Teal diamond over their heads and teal minimap dots. Round still ends when you die.

## 2026-12-16: High-end VFX and physics

Branch `claude/project-thread-4ton51`. **Not compiled or played yet.** Rules checked with g++ (`Tests/Vfx`).

- `ZSVfx.h/.cpp` (new): the game's particle system, all from code. CPU-simulated particles drawn as GPU instances (one draw per layer: sparks, glows, muzzle flashes, smoke), per-instance flipbook frame, colour and opacity. Debris (chips, splinters, glass, brass casings) are lit meshes that fly, spin and bounce off the map. Bullet-hole decals (fade after 25 s, max 90). Pooled flash lights. Quality follows the graphics preset's effects level; cvars `zs.vfx.Enabled/Scale/Decals/Lights`.
- Bullet impacts per surface (picked from the kit's material and mesh names, `ZSVfxRules::SurfaceFromName`): metal sparks + light, concrete dust + chips, wood splinters, glass shards, red mist and sparks on soldiers, violet on body 2. Loose physics props get pushed by bullets.
- Your guns: muzzle star + forward cone + glow + sparks + smoke wisp, a brass case ejected per shot (bounces and rolls), a tracer streak. Bots: the same flash with a room light, a tracer, and misses hit the wall behind you (replaces the debug lines that only showed in development builds).
- `ZSGrenade.h/.cpp` (new): smoke (key 4) and flashbang (key 5), real Chaos rigid bodies that bounce and roll. Smoke billows to 4.3 m for 18 s and blocks bot sight and shots (`AZSVfx::BlocksSight` in `ZSTactics::CanSee/Fire` and `AZSSentinel::CanSee`). Flash blinds whoever sees it, longer the more they faced it; blind bots can't see or shoot. Competitive: 1 smoke + 2 flashes per round; Free Roam/Range recharge in 1.5 s. HUD cards with charge pips.
- `ZSScreenFx.h/.cpp` (new): flashbang white-out with afterimage, body-swap warp (lens pinch, ripple, colour split, violet edges), hurt (colour split, red drained edges, low-health pulse), grey haze inside smoke. Post-process material, with a camera-settings fallback.
- Ragdoll kills (`zs.vfx.Ragdoll`): killed soldiers go limp and fall with the shot, then are put back next round.
- Art: `Tools/VFX/gen_textures.py` makes the textures (64-frame lit smoke flipbook, muzzle stars, sparks, bullet hole + normal map) into `Content/VFX/Source`; `Tools/VFX/build_vfx.py` builds the materials (soft depth-faded particles, flipbook frame blending, decal, post-process) on editor start (marker `vfx_v1.done`).
- Touched shared files: `ZSRunner.cpp/.h` (BeginPlay, ResetForRound, ReceiveHit, the fire block, utility keys, new public members), `ZSSentinel.cpp/.h` (TakeShot, ragdoll, CanSee, basic fire), `ZSTactics.cpp` (CanSee, Fire), `ZSHudPro.cpp/.h` (ability cards), `Build.cs` (PhysicsCore), `init_unreal.py`.

## 2026-12-16: Valorant-style stops, jump and gun motion

Branch `claude/project-thread-x37cve`. **Not compiled or played yet.** Reference: a Valorant Radiant match video the person picked.

- `ZSMovement`: harder stops. Defaults `zs.move.Friction` 10.5 (was 8.6), `zs.move.StopSpeed` 320 (was 280), `zs.move.Accel` 13 (was 11.4). A full run now stops in about 0.15 s on release, faster on a counter-strafe, so accuracy (already speed-based, full below 190 cm/s) comes back sooner.
- `ZSRunner`: shorter, snappier jump: JumpZVelocity 630, GravityScale 1.8. Same ~112 cm peak (box stacks still reachable), about 0.71 s in the air instead of 0.8 s.
- `UZSViewWeapon` (Vermillion / arms) and the stand-in guns in `ZSRunner::UpdateCamera`: draw animation on every swap (gun rises from below the screen in ~0.45 s), float while airborne, dip on landing. Stand-in guns also get the Y inspect the Vermillion already had. Look sway and run bob were already there and are unchanged.

## 2026-12-16: Settings page, graphics options, unlimited FPS

Branch `claude/project-thread-yczbm9`. **Not compiled or played yet.**

- `ZSSettings.h/.cpp` (new): SETTINGS button on the main menu opens a clickable Slate page in the menu's style. GRAPHICS: window mode, resolution up to 4K, frame limit 30-360 or unlimited, VSync, FPS counter, preset, render scale, 8 scalability groups. CONTROLS: sensitivity slider, invert Y. APPLY saves to GameUserSettings.ini; BACK / Esc discards.
- `UZSGraphics` (ZSRender): Custom preset; presets no longer force VSync off or re-apply the resolution; new SetVSync / SetRenderScale / SetShowFps; frame cap also sets the engine limiter.
- `DefaultEngine.ini`: engine frame smoothing off (it held games to 22-62 fps).
- `ZSRunner`: mouse look reads `zs.input.Sensitivity` / `zs.input.InvertY` (input only).
- HUD: FPS counter under the minimap when switched on.
- `ZeroStrike.Build.cs`: unity build off (several files share helper names like `Bone`).

## 2026-12-16: Buy menu polish

Branch `claude/project-thread-ion0ea`. **Not compiled or played yet.**

- Buy menu opens by itself (cursor showing) when each Competitive buy phase starts.
- Every card shows the gun's outline (side view from its placeholder shape, now shared in `ZSWeapons::Shape`); shields get a crest badge.
- Motion: the panel fades and rises in, the gold rule draws across, cards follow one by one, hovering slides and lights the outline, a purchase flashes the card teal, credits roll down instead of jumping.

## 2026-12-16: Bomb sides, drop/pickup, tracer and gun-model fixes

Branch `claude/project-thread-bmggb8`. **Not compiled or played yet.** Rules checked with g++ (`Tests/Bomb`, `Tests/Economy`).

- Halftime after round 6 (`FZSEconomy::HalfRounds`): from round 7 you defend from the defender spawn and the sentinels start in the attacker room. Money resets to 800, round 7 is a pistol round, your guns go back to the Sidewinder.
- Defending: a random sentinel carries the bomb to a random site (`AZSMode::BotSite`), the rest escort; it plants after holding still on the site for 4 s. You hold E at the bomb to defuse (7 s, half checkpoint). Win by stopping the plant (wipe them or run out the clock) or defusing; lose if you die or it detonates. Plant bonus only pays your side.
- Drop / pickup: G drops the bomb in front of you; walk over it to take it back. A sentinel carrying it drops it where it falls and the nearest other sentinel fetches it.
- Bug fixes in `ZSRunner`: bullet tracers are now a real thin mesh (`AZSRunner::ShowTracer`) instead of a debug line, so they show in packaged builds. Gun models switch visibility only when the weapon in hand changes, not every frame.
- HUD: side-specific objective lines, halftime banner, defuse prompt and ring, dropped-bomb marker.

## 2026-12-16: Bomb plant and defuse

Branch `claude/project-thread-bmggb8`, stacked on the economy branch above. **Not compiled or played yet.** The rules are checked with g++ (`Tests/Bomb`).

- `ZSBomb.h` (new, engine-free): you attack. Hold E inside site A or B (the orange floor boundaries) for 4 s to plant; you can't move, jump, dash or shoot meanwhile, and letting go restarts. 40 s fuse, beeps speed up. A sentinel defuses in 7 s with a half-defuse checkpoint at 3.5 s. Blast kills within 15 m.
- `ZSMode`: round results follow CS: wipe the sentinels (any time) or let the bomb detonate to win; get killed or run out the clock before planting, or have it defused, to lose. After the plant the round clock stops and you can die while the bomb keeps ticking. `EndRound(bWon,Why)`; plant pays +300 (`FZSEconomy::OnPlant`). Bomb model is engine cubes with a blinking red light.
- `ZSTactics`: once planted, the nearest sentinel runs to the bomb and defuses (fights instead while it can see you); the rest converge on it. Only in the advanced AI (`zs.ai.Advanced 1`, the default).
- Audio: beep, armed, defused, defuse-started and blast sounds (`ZSAudioSynth.h`, `Tools/AudioPreview`).
- HUD: plant prompt and progress ring, fuse replaces the clock, defuse bar with checkpoint, bomb on the minimap, why the round ended on the result banner.
- Not done: playing defender (switching sides), dropping or picking up the bomb, bots planting.

## 2026-12-16: Buy phase and round economy

Branch `claude/project-thread-ion0ea`. **Not compiled or played yet.** The money rules are checked with g++ (`Tests/Economy`).

- `ZSEconomy.h` (new, engine-free): Competitive is first to 7. Round 1 is a pistol round with 800. Win +3000; loss +1900, +2400, then +2900 in a row (a win resets it); +200 a kill; credits capped at 5000.
- `ZSMode`: every Competitive round opens with a 20 s buy phase. Invisible walls along the blue spawn barriers are solid and the curtains show until it ends; sentinels and the clock wait. F readies up early. Dying loses what you bought.
- `ZSWeapons.h`: 7 guns with prices (Sidewinder free, Hornet 500, Wasp SMG 1600, Ranger 2400, AK-9 Vermillion 2900, Needle 1100, Longshot 4500) and Light / Heavy Shield (400 / 1000). Two carried slots: 1 sidearm, 2 primary. Snipers zoom further.
- `ZSBuyMenu.h/.cpp` (new): Slate buy menu (B), clickable cards in 5 columns, live credits and timer. Free Roam and Range: B any time, everything free.
- HUD: buy-phase card, credits, carried weapons, income on the result screen.
- Placeholder view models (engine cubes) for every gun without a real model, one shape per class. The AK-9 keeps its own model.

## 2026-12-16: Tactical FPS movement (first pass)

Branch `claude/project-thread-qpluue`. ganath gave Claude ownership of movement. **Not compiled or played yet.**

- `ZSMovement.h/.cpp` (new): `UZSMovement` replaces Unreal's ground model with CS/Valorant-style friction and acceleration. Run 560 cm/s; 0 to 95% in ~0.19 s, release-to-stop ~0.22 s, counter-strafe stop ~0.08 s. Tunable live: `zs.move.Friction`, `zs.move.StopSpeed`, `zs.move.Accel`.
- `ZSRunner`: Shift now walks (300, silent) instead of sprinting; Ctrl or C crouches (220, smooth eye drop, crouch-jump allowed); aiming slows to 76%. Landing dip spring and 20% speed loss on hard landings (no bunny-hop gain). Subtle step bob, strafe lean, all scaled by `zs.move.Bob` (0 turns off). Stand-in rifle sways under a `Hands` component.
- Movement inaccuracy: shots are perfect below 190 cm/s, stray up to 2.2/3.6/7 degrees at a full run and 5/7/12 in the air. HUD crosshair bloom follows it.
- Footsteps: `ZSSynth` `Step` sound (4 variants), played by stride when running; sentinels hear the player above `AZSRunner::LoudSpeed` (walk and crouch are silent).
- Open items: tune numbers after a playtest; ViewWeapon's sprint pose is now unused.

## 2026-12-16: Higher jump and jump/landing sounds

Branch `claude/project-thread-v0jv10`. **Not compiled or played yet.**

- `ZSRunner.cpp` (Pooja's file, at ganath's request): Space jump already existed but peaked at about 89 cm. `JumpZVelocity` 500 to 560 (peak about 112 cm, enough for the 1 m box stacks), `AirControl` 0.3. Push-off scuff on jump and a landing thud scaled by fall speed (`bWasFalling`, `FallSpeed` added to `ZSRunner.h`).
- `ZSAudio`: `Jump`, `Land`.

## 2026-12-16: Gun sounds

Branch `claude/project-thread-v0jv10`. **Not compiled or heard in Unreal yet.** The synth itself compiles natively and the clips were rendered to .wav and checked by spectrum only (no one has listened yet).

- `ZSAudioSynth.h`: engine-free synth. Distinct shots for SIDEWINDER (snappy), AK-9 VERMILLION (heavy, short tail for autofire) and LONGSHOT (deep blast, long tail, bolt cycle); per-weapon reloads timed to 1.25 s; dry click; equip; hit tick, headshot dink, kill confirm; a darker enemy rifle shot. Also the paused ambience generators (room tone, buzz, vents, drips, alarm, generator).
- `ZSAudio.h/.cpp`: renders each clip once (4 variants for shots and hit ticks, ±3% pitch), plays it via `USoundWaveProcedural`. Enemy shots are 3D with natural falloff to 60 m, distance low-pass and wall occlusion.
- Wired in with small, marked edits: `ZSRunner.cpp` (Pooja's file: shot, hit, reload, dry click, equip; at ganath's request), `ZSTactics.cpp` and `ZSSentinel.cpp` (enemy shots).
- `Tools/AudioPreview/preview.cpp`: writes every clip plus a 5-shot rifle burst to .wav.

## 2026-12-15: Lighting quality pass (research bunker)

Branch `claude/project-thread-svgk02`. **Not compiled or run yet.** See [docs/RENDERING.md](docs/RENDERING.md).

- `ZSRender`: cove LED strips with shadowless up-facing rect lights along every Stillpoint wall face (lit ceilings), teal guide strips, fixtures retoned to neutral/warm white with contact shadows, grade shifted to graphite/teal. Uses the kit's `MI_Kit_LedWarm`, `MI_Kit_LedTeal`, `MI_Kit_Graphite` when present.
- Presets: Ultra sharpens shadows, light shafts, TSR history and metal reflections.
- Config: PSO precaching, softer local shadow sampling, Lumen short-range AO. `Tools/Render/enable_nanite.py` for meshes outside the kit's baked Stillpoint set.

## 2026-12-15: Stillpoint shelter kit (materials and dressing)

Branch `claude/project-thread-bs7pb1`. ganath wants Stillpoint to stay underground with a retro bunker / fallout-shelter look (not military, not futuristic). **Not compiled or played yet** (no Unreal on Claude's machine). See `Tools/EnvKit/README.md`.

- Original procedural PBR textures (`Tools/EnvKit/gen_textures.py`): painted shelter concrete, cinder block, riveted painted steel, rust, two-tone vinyl floor tile, wood, hazard stripes, concrete.
- `Content/Python/init_unreal.py` runs `Tools/EnvKit/import_envkit.py` on the first editor start: imports them, builds the world-aligned master material `M_ZSKit` and 16 shared instances `MI_Kit_*`.
- `ZSKit.h/.cpp`: looks by name with flat-colour fallbacks. `ZSArena.cpp`: walls, pillars, floor, ceiling, beams, cover, pipes, breakers use the kit; new vault doors in both spawns and wall props (`Dress`); `zs.kit.PropCollision`. Layout, lanes, cover footprints and heights unchanged.
- `Config/DefaultGame.ini`: always cook `/Game/Environment/Kit` and `/Game/Weapons` (loaded by name at runtime).

## 2026-12-15: Rendering, presets and instancing (shelter look)

Branch `claude/project-thread-svgk02`, merged to main. **Not compiled or run yet** (no Unreal on Claude's machine). Details in [docs/RENDERING.md](docs/RENDERING.md).

- New `ZSRender.h/.cpp`: `ZSRender::SetupEnvironment` (fluorescent/sodium fixture tones, shadowless fill, haze, exposure, grade; no sky, per ganath's underground shelter direction) and `UZSGraphics` presets Low/Medium/High/Ultra with `zs.gfx.*` console commands.
- New `ZSInstancer.h/.cpp`: merges repeated map cubes into instanced meshes.
- `ZSArena.cpp`: the fill light / fog / post-process block moved out to ZSRender; Build now ends with `ZSRender::SetupEnvironment(W)` and `ZSInstancer::Consolidate(W)`. `ZSRange.cpp`: one `Consolidate` call at the end.
- Config: Lumen, virtual shadow maps, Nanite, TSR, auto exposure on; `DefaultScalability.ini` keeps motion blur and chromatic aberration off at every level.

## 2026-12-15: Clickable main menu (Slate) and a cleaner HUD

ganath couldn't click anything in the old Canvas menu (it polled the mouse through the game's input, which didn't get clicks). **Not compiled or played yet.**

- **New `SZSMenu`** (`ZSMenu.h/.cpp`): the main menu is now a real Slate widget. COMPETITIVE / FREE ROAM / RANGE are buttons (hover highlight in the mode's colour, hand cursor, click to start), plus RESUME mid-game and QUIT. Keys 1/2/3 pick a mode, Esc/M resume. Blurred dark column on the left over the live scene; rank and RP at the bottom.
- `AZSHudPro::SyncMenu` adds it to the viewport while `AZSMode::bMenuOpen` is true, with UI-only input and the cursor showing, and on close removes it, hides the cursor, sets game-only input and gives focus back to the viewport so you can look, move and shoot. `AZSMode::ApplyMenuInput` is gone (the HUD owns input now). The Canvas menu (`DrawMenu`) is removed.
- HUD: the slanted slabs are replaced with soft gradient fades (flatter, more modern).
- Checked: `ZSHudPro.cpp` passes a GCC C++20 syntax check with stand-in headers; `ZSMenu.cpp` (Slate) was reviewed by hand only. The menu picture in docs is a mock-up of the Slate layout drawn with the same sizes, not a screenshot.

## 2026-12-15: New HUD, main menu and game modes (replaces the old HUD)

Branch `claude/project-thread-sq9rbi`. ganath asked Claude to redo the UI (the old HUD was "too boxy, simple") and add a main menu with mode select, so this replaces Pooja's `ZSHud` and changes `ZSMode` and `ZSRunner`. **Not compiled or played yet** (no Unreal on Claude's machine). `ZSHudPro.cpp` was syntax-checked as C++20 with GCC against stand-in headers and rendered to pictures ([menu](docs/ui-preview-menu.png), [live round](docs/ui-preview-live.png), [other states](docs/ui-preview-states.png)); see `Tests/UI/README.md`. `ZSMode`, `ZSRunner` and `ZSRange` changes were reviewed by hand only.

- **`ZSHud.h/.cpp` removed**; `AZSMode::HUDClass` is now `AZSHudPro` (`ZSHudPro.h/.cpp`), drawn with the Canvas only (no assets): angled gradient panels in ink, bone, teal (you), red (enemies), gold (objective, weapon) and amber (power).
- **Main menu** (opens at launch; Esc, or M in the editor, mid-game): big ZERO STRIKE title, mode cards COMPETITIVE / FREE ROAM / RANGE with hover and click, an info panel with a Play button, rank badge (RECRUIT, OPERATIVE, SPECIALIST, VETERAN, ELITE, ZERO by RP), Resume and Quit. Keys: W/S + Enter, or 1/2/3. Mouse cursor shows while it's open (`AZSMode::ApplyMenuInput`). Before the first pick the camera drifts slowly as a backdrop. A competitive round pauses while the menu is open.
- **Modes** (`EZSPlay`, `AZSMode::ChooseMode`):
  - Competitive: the existing 2 min rounds against the 5 sentinels with RP (no Enter-to-start warmup any more).
  - Free Roam: Stillpoint with the sentinels removed and no clock.
  - Range: a new firing range (`ZSRange.h/.cpp`) built next to Stillpoint at X 9000-14000 cm: 5 lanes, the sentinels as still targets at 10/15/20/30/40 m that never shoot (no round is live), stand back up 1.5 s after going down; distance stripes and wall labels; elims, hits and accuracy on the HUD.
- **HUD in play**: score strip with clock and enemy pips (Range: elims, accuracy, hits; Free Roam: no hostiles), Stillpoint minimap with spotted enemies, kill feed, health/shield with damage chip, Q dash and E breaker cards, ammo with magazine ticks and weapon slots, dynamic crosshair (`zs.ui.Crosshair 0..3`), hit/kill markers, multi-kill and ACE banners, breaker and site-link prompts, blackout tag, damage and low-health vignettes, a mode intro card for 6 s, ROUND N and VICTORY/DEFEAT banners, buy-phase card.
- `ZSRunner`: `Spawn` (where `ResetForRound` puts the player), menu gate at the top of `Tick`, Esc/M opens the menu, no shot for 0.25 s after the menu closes (so the click that picked a mode doesn't fire).
- `ZeroStrike.Build.cs`: added `Slate`, `SlateCore`, `RenderCore`.
- The HUD still reads codex/gameplay's buy phase, shield, credits, site link and camera settings if they're merged in later (C++20 `requires` checks); without them those panels stay hidden.

### Needs from a real build
- Compile (Development Editor / Win64), then check: menu clicks work (cursor visible), each mode starts in the right place, Range targets stand back up, Esc pauses and resumes a round. In the editor, Esc stops Play-In-Editor, so use M there.
- Font is `/Engine/EngineFonts/Roboto.Roboto`, typefaces "Bold" and "Regular".

### For Pooja
- codex/gameplay changes `ZSHud.cpp`, `ZSMode.*` and `ZSRunner.*`, which this replaces or changes, so merging it will conflict there. Keep this branch's menu, modes and HUD; bring over the drill, buy phase and camera settings on top.

## 2026-12-15: Advanced enemy AI

Branch `claude/project-thread-jvpv4r`, built on top of the Stillpoint branch (`claude/project-thread-a626ze`, PR 4). **Not compiled or played yet.** No Unreal on Claude's machine. The engine-independent parts (pathfinding, cover, flanking, decisions, accuracy) are tested for real (see below); the Unreal glue is reviewed by hand only.

- **New `UZSTactics` world subsystem** (`ZSTactics.h/.cpp`) runs the sentinels. `AZSSentinel::Tick` calls `UZSTactics::Drive` first (one line); console variable `zs.ai.Advanced 0` hands the bots back to the hold/hunt code in `ZSSentinel.cpp`.
- **Navigation** (`ZSNavGrid.h`): when the session starts it samples the built level into a 50 cm grid with two layers: where a bot's body fits (1 m crates block walking) and what blocks sight at eye height (walls and 1.6 m cover, not waist-high crates). A* with no corner cutting, a preference for the middle of corridors, and straightened routes. It also finds the nearest cover hidden from a threat, and builds an "exposure field" so a route can avoid the player's sight lines. Because it samples the world rather than the layout data, it works on future maps unchanged. `ZSNav.h` (PR 4) stays as the route finder for the fallback bots.
- **Perception**: a 130 degree view cone with line-of-sight traces; 6 m sight into a blacked-out circuit (`AZSLightRig::IsDarkAt`); hears gunshots within 35 m and sprinting within 13 m (far sounds are placed roughly); a bot that's hit knows where the shot came from.
- **Squad callouts**: after half a second of contact a bot shares the player's position with the others.
- **Roles and decisions** (`ZSBrain.h`): bot 0 is a rotator, bot 1 a lurker, bots 2 to 4 anchor the sites. Five times a second each bot scores Hold, Patrol, Investigate, Engage, Flank, Retreat and Rotate (utility AI) and switches with some stickiness. Anchors only investigate within 22 m of their post; the lurker flanks out of sight; the rotator runs to the called-out site; hurt bots under fire (below 35 health) break off to cover and hold the angle from there. Arriving at a last-known spot, a bot searches around for a few seconds.
- **Combat**: reaction time before the first shot (0.17 to 0.55 s depending on skill), aim that settles over about 0.6 s, accuracy that falls with range, the player's speed, the bot's own movement and flinching from hits; ADAD strafing that stops for each shot; near misses drawn as orange tracers. Roughly 72% per shot at 5 m, 35% at 25 m, 46% at 5 m against a sprinting player (skill 0.5). Damage per shot is unchanged (`AZSSentinel::ShotDamage`).
- **Debug and tuning**: `zs.ai.Debug 1` draws each bot's state, health, route and facing; `zs.ai.Skill 0..1` (default 0.5) sets reaction and accuracy from the next round.
- **Tests**: `Tests/AI/NavBrainTest.cpp` runs 99 checks without Unreal (`g++ -std=c++17 -O2 Tests/AI/NavBrainTest.cpp -o aitest && ./aitest`): routes around walls and through gaps, sight, cover, no corner cutting, flank routes that avoid sight lines, every decision rule, reaction, accuracy, and routes from every sentinel post across the real Stillpoint layout. **It passes.** `Tests/AI/render_paths.py` draws the routes to a picture ([docs/ai-routes.png](docs/ai-routes.png)).

### Shared interfaces touched
- `ZSSentinel.cpp`: one include and one line at the top of `Tick`. Nothing else in Pooja's or the Stillpoint files changes.
- Reads `AZSMode::Player`, `Sentinels`, `Clock`, `Attempts` and `IsRoundLive()`; reads `ZSArena::PlayerStart`, the `Floor`, `ZS.SiteA` and `ZS.SiteB` actor tags, and `AZSLightRig::IsDarkAt`. Writes nothing outside the bots.

### Needs from a real build
- Compile (Development Editor / Win64). Check the output log for `ZSTactics: nav grid ...` and that the first frame of play doesn't hitch badly (the grid takes about 58,000 overlap tests, once).
- Tune by feel: `ZSBrain.h` (`FZSBotTuning`, `HitChance`) and the speeds and ranges at the top of `ZSTactics.cpp`.

### Next
- Bots don't crouch, jump or use the objective yet; there is no plant/defuse to defend.
- Per-bot animation and footstep audio, once character models land.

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

## 2026-12-15: AK-9 Vermillion is the default rifle

Branch `claude/project-thread-xtah62`. **Not compiled or played yet** (no Unreal on Claude's machine).

- **Model**: `Content/Weapons/Vermillion/Source/SM_AK9_Vermillion.glb`, built by Claude from the person's reference: pearl armour, black metal, crimson trim, glowing veins and core, charm, and a sculpted dragon wrapped along both sides with its head bursting out over the handguard (angular black skull, red eyes, fangs, swept-back horns; redone after feedback that the first head looked wrong). About 114k triangles, five material slots. Pictures in `docs/vermillion/`. Source script lives in the project files (`vermillion/vermillion.js`).
- **Import**: `Tools/Vermillion/import_vermillion.py` (run in the editor) imports the mesh and textures, builds `M_Vermillion_Master` (pulsing emissive, `ShotBoost`) and one instance per slot. The `.uproject` now enables the Python Editor Script and Editor Scripting Utilities plugins.
- **Game code**: new `UZSViewWeapon` (`ZSViewWeapon.h/.cpp`) attached by `AZSRunner::BeginPlay`. If the mesh isn't imported, the old sphere stand-in is used. Tracers start at the real muzzle. Slot 2 renamed `AK-9 VERMILLION` in `ZSWeapons.h`; damage, ammo, fire rate and reload are unchanged.
- **Git LFS**: `.gitattributes` tracks `*.uasset` and `*.umap` (editor assets you save). The rifle source files (9 MB .glb, textures) are plain git: this cloud box cannot reach GitHub's LFS server.

### Needs from a real build
- Compile, run the import script, play: check the rifle faces the right way (console fixes `zs.vm.*`, see `Tools/Vermillion/README.md`), ADS lines up, recoil/reload/inspect feel right, frame rate is fine.
- The 114k-triangle mesh may want a lighter LOD later.

## 2026-12-16: Human enemy bodies

Branch `claude/project-thread-xtah62`. **Not compiled or played yet.**

- Sentinels now draw an armoured human soldier (helmet with amber visor, respirator, chest armour, arms holding a carbine, legs with knee pads) from `Content/ZSModels/Sentinel.zsm`, built by Claude (generator script in project files `vermillion/wip-overhaul/enemy.js`). About 24k triangles, 8 parts.
- `ZSModel.h/.cpp` loads `.zsm` files at runtime into `UProceduralMeshComponent`s, so nothing needs importing. Adds the `ProceduralMeshComponent` module and plugin.
- `AZSSentinel` builds the body on its first tick, hides the old box and visor (the box keeps its collision, so hits and headshots work as before) and animates a walk cycle, breathing, lean and a hit flinch.
- Materials: tinted engine basic material (no glow yet). If the soldier renders inside out, run `zs.model.FlipWinding 1` and restart Play, then tell Claude to flip the file.

## 2026-12-16: Real assets: animated soldiers, first-person arms, photo textures, real props

Branch `claude/project-thread-nqq2kl`. **Not compiled or played yet.** See `Tools/FreeAssets/README.md`, credits in `docs/CREDITS.md`.

- **Characters and rifle**: Unreal's own template mannequin, first-person arms, rifle and animations, copied from the engine's `Templates` folder into `Content/` on first editor start (`Tools/FreeAssets/import_free_assets.py`, run by `init_unreal.py`). `ZSAssets.h/.cpp` finds them by name in the asset registry (no hard-coded paths); `/Game/ZSAssets/{Enemy,Arms,Weapons}` overrides win.
- **Enemies** (`ZSSentinel`): skeletal soldier with rifle, idle/walk/run with play rate matched to speed (fixes the sliding), fire, hit, death (body falls, hidden after 3 s). Box collision unchanged. Falls back to `Sentinel.zsm`. `OnFired()` hook added in `ZSTactics.cpp` (one line).
- **Player** (`ZSViewWeapon`): first-person arms holding the rifle, idle/fire/reload animations under the existing sway/bob/recoil/ADS. Hand auto-placed from the evaluated pose. `zs.vm.Arms 0` restores the Vermillion.
- **Textures**: Poly Haven CC0 2K photo sets replace the generated kit textures (Hazard kept). Kit re-imports once (marker `Saved/ZeroStrike/envkit_v2.done`).
- **Props** (`ZSArena`): Poly Haven crates stacked to fill small/medium cover (invisible box keeps collision), barrels + jerrycan, steel shelves, fluorescent ceiling fixtures, extinguishers by breakers. Glb/gltf flattened to one mesh each (`flatten_gltf.py`).

### Needs from a real build
- Compile; first editor start runs both imports (watch Output Log). Check `ZSAssets:` log lines for what was picked.
- Tune by eye: `zs.enemy.Yaw`, `zs.arms.Yaw`, `zs.arms.Offset`. Then make them defaults.

## 2026-12-16: Body swap (two bodies per player and per bot)

Branch `claude/project-thread-ko0l5l`. **Not compiled or played yet.** Rules tested with g++ (`Tests/Split`).

- **Rules** `ZSSplitRules.h` (engine-free): body 2 states Ready / Flying / Forming / Standing / Lost; one key; swap wind-up 0.24 s, arrival 0.38 s, 1.75 s swap cooldown, 6 s re-throw cooldown in a live round; each body has its own health; a lethal hit with body 2 up warps you into it and body 1 is gone for the round.
- **Controls (X only)**: tap = throw body 2 where you look (look down to drop it at your feet); hold = aim arc + landing ring, release to throw (also re-throws); tap with body 2 standing = swap. Denied = red flash + dry click.
- **Body 2** `AZSEcho` (`ZSEcho.h/.cpp`): copies the owner's skeletal meshes and materials (looks identical), idle anim, capsule that blocks shots and walking, takes damage (head x2). Thrown as a violet orb on a grenade arc (bounces, lands on floors, finds room to stand). Materialises from a violet slit with a light flash; shatters when killed. `AZSWarpBurst`: void bubble + light at both ends of a warp.
- **Component** `UZSSplit` (`ZSSplit.h/.cpp`) on the player and every sentinel: throw/place/swap/escape-death, bomb dropped where the left/dying body stands (`AZSMode::DropCarriedBomb`), player warp screen FX (chromatic fringe, violet tint, vignette, FOV pull then 112 FOV burst).
- **Bots** (`ZSTactics`): place body 2 at round start (defending: other site; attacking: 45% along the route to the site), swap to retake/guard the bomb, push the site, rotate to fresh intel, or escape when badly hurt; fall back into body 2 when killed. They see and shoot the player's body 2; the player can shoot theirs.
- **HUD**: X card between DASH and BREAKER (THROW / IN FLIGHT / FORMING / SWAP / WARPING / LOST, cooldown, body 2 health), throw arc, body 2 marker with distance and health, void overlay with streaks, death-warp banner. Mockups in project files `body-swap/`.
- **Audio**: synthesised warp out/in, throw, form, ready, shatter (`ZSAudioSynth.h`).
- Cvars: `zs.split.Enabled`, `zs.split.Bots`.
- Touched shared files lightly: `ZSRunner` (component attach, round reset, death hook, no shots in wind-up, hitting enemy bodies 2), `ZSSentinel` (attach, reset, death hook), `ZSMode` (DropCarriedBomb), `ZSTactics` (targets + RunSplit). No map/environment files.

### Needs from a real build
- Compile; check body 2 copies the look correctly (player body comes from the legs mesh, bots from their soldier mesh), throw arc feel (`ThrowSpeed`/`ThrowLift` in ZSSplit.cpp), warp FX strength, and that bots' swaps look sensible.

## 2026-12-17: Online multiplayer, first version (free-for-all)

Branch `claude/project-thread-s1vp5x`, built on PR 37 (`claude/project-thread-joqp1h`). **Not compiled or played yet.**
See `docs/MULTIPLAYER.md`. Steam app 480 sessions (LAN fallback), HOST / JOIN FRIEND / LEAVE in the menu,
listen server, free-for-all with respawns, host-checked hits, synced walk/aim/dash, online HUD (score strip,
Tab scoreboard, kill feed). Also: HUD drawn at 82% size (person found it too big).

### Needs from a real build
- Compile (new plugins: OnlineSubsystemSteam, SteamSockets). Test two copies on one PC first with LAN
  (`-nosteam` or Steam closed), then with Steam on two PCs.
- Watch for: the guest's local `AZSMode` copy (`AZSMode::Find`, `PreInitializeComponents`), remote bodies
  showing (needs the mannequin; else a red cylinder stand-in), correction jitter on dash.
