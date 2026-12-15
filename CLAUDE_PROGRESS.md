# Claude progress log

## Base character models (paused 2026-12-15)

Paused by the person right after this first pass; effort moved to the map and AI. Draft PR #3 holds it. Do not merge until the person picks models back up.

Scope set by the person: base models only. No animation and no visual design yet; the person will direct both later.

### What was inspected
- `main` at 9557e81 and `codex/gameplay` at e314d9a. Sentinels are red 55 x 75 x 170 cm boxes (`ZSArena.cpp`) with a yellow visor box attached; their front is -X. The player is an `ACharacter` with a 88 cm half-height capsule and a first-person camera. There are no assets in `Content/`.

### What was added
- `Source/ZeroStrike/ZSBody.h/.cpp` (new files only; no other source file changed):
  - `UZSBody`: a plain, neutral grey humanoid built from engine shapes (box, sphere, cylinder) in a still standing pose. 17 joints named like the Unreal mannequin's bones (`pelvis`, `spine`, `chest`, `neck`, `head`, `upperarm_l/r`, `lowerarm_l/r`, `hand_l/r`, `thigh_l/r`, `calf_l/r`, `foot_l/r`). Each piece hangs off a joint, so animation can later rotate joints (`GetJoint`). Each piece records its body region (head, torso, arm, leg) for future per-part hitboxes (`RegionOf`). Pieces have no collision.
  - `UZSBodySpawner` (world subsystem): gives every sentinel a model sized to its box (170 cm) and hides the box and visor, which stay as the hitbox. Gives the player a model they can't see themselves, with no shadow, ready for spectator or other-player views.
- `docs/ARCHITECTURE.md`: row for the new part.

### Not verified
- Not compiled: there is no Unreal Engine in Claude's environment. Needs a Development Editor / Win64 build and a look in PIE.
- Things to check in PIE: sentinels show the grey figure facing the player; the figure disappears when a sentinel goes down and comes back next round; shots still register on sentinels; the player doesn't see their own body.

### Notes for others
- Hits and headshots still use the sentinel box and `AZSSentinel::HeadHeight` (135 cm). On the 170 cm model the head starts at about 147 cm, so the top of the chest also counts as a headshot today. Matching it to the model is a `ZSSentinel` change, left to whoever owns bot combat.
- The model stands still while the player crouches; that's why the player's model casts no shadow yet.

### Next (waiting on the person)
- Character look and design.
- Animation and IK on the joints.
- Swapping the shapes for a skeletal mesh once a model asset is chosen.
