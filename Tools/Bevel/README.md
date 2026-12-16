# Bevel and structure kit

Stillpoint is built at runtime from boxes and cylinders. Plain engine cubes have razor-sharp
edges, which is a big part of why the map looked blocky. This kit replaces them.

- `build_bevel.py` (Blender 5.3) makes 64 boxes and 16 cylinders, one per size bucket
  (10 / 60 / 300 / 1500 cm on each axis). Each is modelled at its bucket's real size with a
  2.5 cm, 3-segment chamfer and weighted normals, then scaled back to the 100 cm unit shape.
  `ZSArena.cpp` (`FBuilder::Rounded`) picks the variant that matches each shape's size, so
  the chamfer keeps the same width when a shape is stretched. Each box has an exact `UCX_`
  collision box. Chamfer faces carry vertex colour R=1, and `M_ZSKit` wears the paint there.
- `build_structure.py` makes the steel I-beam (ceiling beams and joists), a wall panel and a
  pipe clamp.
- `import_bevel.py` imports both FBX files into `/Game/Environment/Kit/Bevel` with Nanite on.
  `Content/Python/init_unreal.py` runs it once (marker `Saved/ZeroStrike/bevel_kit_v1.done`).

Rebuild: `blender -b --factory-startup --python Tools/Bevel/build_bevel.py -- Tools/Bevel/SM_Bevel.fbx`
