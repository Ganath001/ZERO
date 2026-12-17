"""Image -> 3D mesh with Tencent Hunyuan3D 2.1 (open source).

Two backends:
  space  (default) calls the free hosted demo on Hugging Face (Hunyuan3D 2.0, then 2.1).
         Needs only `pip install gradio_client`. Works on any PC, no GPU. The demo runs on
         shared ZeroGPU time: anonymous use gets a small daily quota, a free HF token
         (set HF_TOKEN) gets more.
  local  runs the model on this PC's NVIDIA GPU. Needs a clone of
         https://github.com/Tencent-Hunyuan/Hunyuan3D-2.1 installed per its README
         (Python 3.10, torch cu124). VRAM: 10 GB shape only, 21 GB with texture.

Output: <out>/<name>_shape.glb (untextured) and, with --texture, <name>_textured.glb.
Generated meshes are raw: run clean_generated.py in Blender before any use, and never
put them straight into Content/ (see Tools/Blender/CLAUDE.md).

Examples:
  python gen3d.py ref.png --name GoldStriker --out ../GoldStriker/Generated --texture
  python gen3d.py ref.png --backend local --repo D:\\Hunyuan3D-2.1
"""
import argparse
import os
import shutil
import sys
import time

# 2.0 first: on 2026-12-17 its hosted demo gave a usable gun shape in ~8 s, while 2.1 returned
# a flat slab and refused textured jobs for anonymous users (GPU-time limit).
SPACES = ["tencent/Hunyuan3D-2", "tencent/Hunyuan3D-2.1"]


def _path(x):
    """gradio_client returns a path, or a dict with 'value'/'path'."""
    if isinstance(x, dict):
        x = x.get("value") or x.get("path") or x.get("name")
        if isinstance(x, dict):
            x = x.get("path")
    return x if isinstance(x, str) and os.path.exists(x) else None


def run_space(a):
    from gradio_client import Client, handle_file

    token = os.environ.get("HF_TOKEN")
    last = None
    for space in ([a.space] if a.space else SPACES):
        client = None
        try:
            print(f"[hy3d] connecting to {space} ...")
            client = Client(space, hf_token=token) if token else Client(space)
            api = "/generation_all" if a.texture else "/shape_generation"
            t = time.time()
            # Map our values onto the demo's own parameter names: 2.0 and 2.1 differ
            # (2.1's hosted demo has no caption input), so never pass positionally.
            want = {
                "image": handle_file(a.image), "steps": a.steps, "guidance_scale": a.guidance,
                "seed": a.seed, "octree_resolution": a.octree, "check_box_rembg": not a.keep_bg,
                "num_chunks": 8000, "randomize_seed": False,
            }
            info = client.view_api(print_info=False, return_format="dict")
            params = info["named_endpoints"][api]["parameters"]
            kw = {q["parameter_name"]: want[q["parameter_name"]]
                  for q in params if q["parameter_name"] in want}
            print(f"[hy3d] {api} args: {sorted(kw)}")
            res = client.predict(**kw, api_name=api)
            print(f"[hy3d] done in {time.time() - t:.0f}s")
            files = [p for p in (_path(r) for r in res) if p and p.lower().endswith((".glb", ".obj", ".ply"))]
            if not files:
                raise RuntimeError(f"no mesh in response: {res!r}")
            return files[0], (files[1] if len(files) > 1 else None)
        except Exception as e:  # try the next space, print API on the last failure
            last = e
            print(f"[hy3d] {space} failed: {e}")
            if client:
                client.view_api()
    raise SystemExit(f"[hy3d] all spaces failed: {last}")


def run_local(a):
    if not a.repo or not os.path.isdir(a.repo):
        raise SystemExit("--repo must point at a Hunyuan3D-2.1 clone")
    for sub in ("", "hy3dshape", "hy3dpaint"):
        sys.path.insert(0, os.path.join(a.repo, sub))
    os.chdir(a.repo)  # the paint pipeline loads configs by relative path
    import torch
    from PIL import Image
    from hy3dshape.pipelines import Hunyuan3DDiTFlowMatchingPipeline
    from hy3dshape.rembg import BackgroundRemover

    vram = torch.cuda.get_device_properties(0).total_memory / 2**30 if torch.cuda.is_available() else 0
    print(f"[hy3d] GPU VRAM {vram:.1f} GB")
    if vram < 10:
        raise SystemExit("[hy3d] needs 10 GB+ VRAM for local shape generation; use --backend space")
    img = Image.open(a.image).convert("RGBA")
    if not a.keep_bg:
        img = BackgroundRemover()(img.convert("RGB"))
    pipe = Hunyuan3DDiTFlowMatchingPipeline.from_pretrained("tencent/Hunyuan3D-2.1")
    mesh = pipe(image=img, num_inference_steps=a.steps, guidance_scale=a.guidance,
                octree_resolution=a.octree,
                generator=torch.manual_seed(a.seed))[0]
    shape = os.path.join(a.out, "_shape_tmp.glb")
    mesh.export(shape)
    textured = None
    if a.texture:
        if vram < 21:
            print("[hy3d] under 21 GB VRAM: skipping texture (use --backend space for it)")
        else:
            del pipe
            torch.cuda.empty_cache()
            from textureGenPipeline import Hunyuan3DPaintPipeline, Hunyuan3DPaintConfig
            paint = Hunyuan3DPaintPipeline(Hunyuan3DPaintConfig(max_num_view=6, resolution=512))
            textured = paint(shape, image_path=a.image,
                             output_mesh_path=os.path.join(a.out, "_textured_tmp.obj"))
            glb = os.path.splitext(textured)[0] + ".glb"
            textured = glb if os.path.exists(glb) else textured
    return shape, textured


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("image", help="reference image (one object, plain background is best)")
    p.add_argument("--name", default=None, help="output base name (default: image file name)")
    p.add_argument("--out", default="Generated", help="output folder")
    p.add_argument("--backend", choices=["space", "local"], default="space")
    p.add_argument("--space", default=None, help="override Hugging Face space id")
    p.add_argument("--repo", default=os.environ.get("HY3D_REPO"), help="local Hunyuan3D-2.1 clone")
    p.add_argument("--texture", action="store_true", help="also generate PBR texture")
    p.add_argument("--steps", type=int, default=30)
    p.add_argument("--guidance", type=float, default=5.0)
    p.add_argument("--octree", type=int, default=384)
    p.add_argument("--seed", type=int, default=1234)
    p.add_argument("--keep-bg", action="store_true", help="don't remove the image background")
    a = p.parse_args()

    a.image = os.path.abspath(a.image)
    a.out = os.path.abspath(a.out)
    os.makedirs(a.out, exist_ok=True)
    name = a.name or os.path.splitext(os.path.basename(a.image))[0]

    shape, textured = (run_space if a.backend == "space" else run_local)(a)
    for src, tag in ((shape, "shape"), (textured, "textured")):
        if src and os.path.exists(src):
            dst = os.path.join(a.out, f"{name}_{tag}{os.path.splitext(src)[1]}")
            shutil.copyfile(src, dst)
            print(f"[hy3d] wrote {dst}")


if __name__ == "__main__":
    main()
