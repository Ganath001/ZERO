# Blender rules for Zero Strike (read before any Blender work)

Adapted from Semichenko's "How to Make 3D in Blender With Claude" guide (Dec 2026) to this
project: Unreal Engine 5.9, a competitive tactical FPS, assets built in code and imported by
UE Python scripts. The person does not want to open Blender or Unreal themselves.

## How Claude runs Blender here

- **Headless is the default.** Every model is a script in `Tools/<Asset>/build_<asset>.py`, run as
  `blender -b --factory-startup --python Tools/<Asset>/build_<asset>.py -- <args>`.
  On the Windows PC use `Tools\Blender\run_blender.cmd <script.py> [args]`, which finds blender.exe.
  In a cloud session use a `blender` binary or the `bpy` pip module.
- **Never edit a .blend by hand.** The .blend is an output. Change the script and rebuild.
- **Live MCP (Blender Lab add-on) is optional**, only for exploring on the PC from Claude Desktop
  or Claude Code there. Anything that works live gets frozen into the build script before it ships.
- Commit or back up before every big request. The MCP runs model-written code with no guards.
- If an import or export "times out", check the scene/output before retrying (it usually finished,
  and a retry makes a duplicate).

## Route by object

- Anything you could measure with a ruler (guns, cover, crates, doors, walls, map kit): pure code.
- Anything you'd sculpt (characters, creatures, faces, hands): do NOT build in code (it comes out
  as a toy robot). Use a generator (Hunyuan3D first, see below; Meshy's API needs a paid plan)
  or a free asset (Poly Haven, UE templates, see `/docs/CREDITS.md`), then clean, rig and export
  in Blender.
- Guns and other hard-surface pieces may use a Hunyuan3D mesh only as a **shape reference** for
  the code build (silhouette, proportions). Generated meshes are soft and lumpy on crisp edges,
  text and thin lines, so they never ship as a first-person gun.

## Hunyuan3D (image -> 3D, `Tools/Hunyuan3D/`)

Tencent's open-source image-to-3D model, version 2.1 (shape + PBR texture). Licence: Tencent
Hunyuan Community Licence (free; not licensed in the EU, UK or South Korea).

- **Hosted route (default, the only one on the person's PC):** `gen3d.py` calls the free Hugging
  Face demos (`tencent/Hunyuan3D-2` first, then `-2.1`) with `gradio_client`. No GPU needed.
  huggingface.co is blocked from cloud sessions, so run it on the Windows PC.
  Tested 2026-12-17: 2.0 shape-only gave a usable Gold Striker in ~8 s; 2.1 gave a flat slab.
  Texture (`--texture`) is refused for anonymous users (needs ~270 s of GPU, over the free limit);
  a free HF token in `HF_TOKEN` may get it through, HF PRO certainly does.
- **Local route:** needs an NVIDIA (CUDA) GPU with 10 GB VRAM (shape) or 21 GB (texture). The
  person's PC has an AMD Radeon RX 9070, so it can't run locally. Kept for other machines:
  clone to `D:\Hunyuan3D-2.1` and pass `--backend local --repo D:\Hunyuan3D-2.1`.
- Everything installs on D: (person's rule): work folder `D:\hy3d`, tools in `D:\Tools`.
- Steps on the PC:
  1. `Tools\Hunyuan3D\setup_hunyuan3d.cmd` once.
  2. `Tools\Hunyuan3D\gen3d.cmd <image> --name <Asset> --out Tools\<Asset>\Generated --texture`
  3. `Tools\Blender\run_blender.cmd Tools\Hunyuan3D\clean_generated.py -- in.glb out.glb
     --length-cm <real length> --tris <budget>` (orients, scales, decimates, prints size + tris).
  4. Render it next to the reference and show the person. `Generated/` folders are review only:
     nothing goes into `Content/` until the person says so.
- Best input: one object, side or 3/4 view, plain background, nothing cropped. A clean
  orthographic side view (build loop step 1) beats a busy concept render. No editor gizmos or
  UI drawn over the object (they get modelled in).
- Character looks and animations wait for the person's direction.

## Conventions (Unreal-ready)

- Units: cm in code, metres in the file (`U = 0.01`), export so 1 Blender m = 100 UE cm.
- Up +Z. Guns: muzzle +X, right side faces -Y (as in `Tools/Guns/build_guns.py`).
  Props: origin at base centre, front faces -Y.
- Triangle budgets: prop 2,000; cover/map piece 5,000; first-person gun 30,000; third-person gun 8,000.
- Max 5 material slots per mesh, named by role (Body, Metal, Grip, Accent, Emissive).
- Bevel hard edges (2-3 mm on guns, 2.5 cm on map kit, see `Tools/Bevel`), weighted normals,
  apply modifiers before export.
- Export `.glb` or `.fbx` into `Content/<Category>/<Asset>/Source/`, and ship a matching
  `Tools/<Asset>/import_<asset>.py` for Unreal (pattern: `Tools/GoldStriker/import_goldstriker.py`).
- Style: premium, clean, readable silhouettes. No blocky "Roblox" look. No pipes on the map.

## The build loop

1. **Measurable reference first.** Orthographic side / front / top views, one per file, white
   background, flat colours, no perspective. Put them in `Tools/<Asset>/Reference/`.
   Prompt for an image model: "Orthographic [side] view of [object], perfectly flat, no
   perspective. White background, flat colours, no shadows. Same scale as the front and top
   views. Nothing cropped."
2. **Numbers before geometry.** Write `Tools/<Asset>/parts.json`: every part with start/end along
   the length in cm, height, width, colour, parent. Show it to the person and wait for OK
   (skip the wait only if they said to go ahead).
3. **One part at a time.** Build it, render the same view as the reference side by side, list the
   differences in cm, fix. Max 3 fix rounds per part, then stop and show the person.
4. **Assembly check, in numbers:** gap between every part and its parent (must be 0 mm), total
   triangles vs budget, bounding size vs parts.json, renders front / side / 3-4 / first-person.
5. **Measure, don't eyeball.** Compare proportions as ratios to the reference, and silhouette
   density (dark pixels in the bounding box, yours vs reference; below 0.8 fails).
6. **Critic pass.** The builder never grades its own work: a fresh agent sees only the renders and
   the reference and returns at most 5 problems, each with a fix in numbers.
7. Renders go to `/mnt/project-files/<asset>/` (cloud) so the person can see them without Unreal.

## Characters (when the person asks)

Turnaround sheet (front, side, back, orthographic, A-pose, empty hands, each view in its own slot)
-> generator -> clean (face forward, feet on Z=0, merge verts, fix normals, decimate a copy to
budget, bake colour) -> split into parts -> joints.json -> UE Mannequin bone names -> weights by
rule (torso/coat 0 on arm bones, hands 100% on hand bones) -> check foot slide and loop seams in
numbers -> export FBX.

## When it breaks

- Parts float: the reference was in perspective (step 1-2).
- Session or context fills up: one part per prompt (step 3).
- Toy-robot character: organic shape built in code (route by object).
- Second face on the back: a view in the wrong turnaround slot.
- Clothes stretch with the arm: coat weighted to arm bones.
- "Connection refused" on port 9876: the MCP bridge isn't running, or two Blender MCP add-ons
  (official + community) are fighting for the port. Run one.

## Corrections log

When the person corrects a model, add the lesson here as one line with a number in it.

- 2026-12-17: a Hunyuan3D Gold Striker (30k-tri AI mesh, design painted on as textures) was
  rejected as "garbage". Never offer a generated mesh as a gun; at most use it as a shape reference.
