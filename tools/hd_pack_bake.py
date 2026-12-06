"""Bake the HD texture pack from the user's own dump.

Input: a selection file (hash, scale, note) and a dump manifest with the PNGs the
game wrote (BAKUGAN_DUMP_TEX=1). Output: BC7 DDS files keyed by content hash,
ready for bakugan-recomp/assets/hd_textures.

The pack is derivative of the game's assets: it is generated locally and never
distributed. Only this tool and the selection list are shared.

Per row:
  scale 1            -> BC7 at the original size (no AI)
  note 'lanczos...'  -> Lanczos 2x (cards/text/masks; no AI redraw)
  otherwise          -> Real-ESRGAN 2x
Transparent texels get their colour dilated before scaling so filtering never
mixes black into the edge; binary alpha is rescaled nearest and re-binarised.
"""
from __future__ import annotations

import argparse
import csv
import os
import shutil
import subprocess
from pathlib import Path

import numpy as np
from PIL import Image

DEFAULT_LIST = Path("tools/hd_pack_final.tsv")
DEFAULT_MANIFEST = Path("diagnostics/hd_dump/manifest-union.tsv")
DILATE_ITERS = 40


def find_texconv() -> Path:
    local = Path(os.environ["LOCALAPPDATA"]) / "Microsoft" / "WinGet" / "Links" / "texconv.exe"
    if local.is_file():
        return local
    found = shutil.which("texconv")
    if found:
        return Path(found)
    raise SystemExit("texconv.exe not found (winget install Microsoft.DirectXTex.Texconv)")


def find_realesrgan(explicit: str | None) -> Path | None:
    if explicit:
        return Path(explicit)
    for base in (Path(os.environ.get("TEMP", ".")) / "opencode" / "hd-tools" / "realesrgan",
                 Path("tools/bin")):
        exe = base / "realesrgan-ncnn-vulkan.exe"
        if exe.is_file():
            return exe
    return None


def dilate(rgb: np.ndarray, alpha: np.ndarray, iters: int = DILATE_ITERS) -> np.ndarray:
    """Fill a==0 texels with the nearest known colour (iterative 3x3)."""
    known = alpha > 0
    if known.all():
        return rgb
    out = rgb.copy()
    for _ in range(iters):
        missing = ~known
        if not missing.any():
            break
        acc = np.zeros_like(out)
        cnt = np.zeros(alpha.shape, np.float32)
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                if dy == 0 and dx == 0:
                    continue
                k = np.roll(np.roll(known, dy, 0), dx, 1)
                v = np.roll(np.roll(out, dy, 0), dx, 1)
                acc += np.where(k[..., None], v, 0.0)
                cnt += k
        fill = (cnt > 0) & missing
        out[fill] = acc[fill] / cnt[fill][..., None]
        known = known | fill
    return out


def scale_image(src: Path, dst: Path, factor: int, use_ai: np.ndarray | None = None,
                use_ai_alpha: np.ndarray | None = None, rgb_only: bool = False) -> None:
    im = Image.open(src).convert("RGBA")
    rgba = np.asarray(im, dtype=np.float32)
    alpha = rgba[..., 3]
    binary = bool(np.isin(alpha, (0, 255)).all())
    size = (im.width * factor, im.height * factor)
    if factor == 1:
        rgb = dilate(rgba[..., :3], alpha)
        out = Image.fromarray(rgb.astype(np.uint8), "RGB")
        if not rgb_only:
            out.putalpha(Image.fromarray(alpha.astype(np.uint8), "L"))
    else:
        if use_ai is not None:
            base = Image.fromarray(use_ai, "RGB")
        else:
            rgb = dilate(rgba[..., :3], alpha)
            base = Image.fromarray(rgb.astype(np.uint8), "RGB")
        out = base.resize(size, Image.LANCZOS).convert("RGBA")
        if use_ai_alpha is not None:
            a = Image.fromarray(use_ai_alpha, "L").resize(size, Image.LANCZOS)
        else:
            a = Image.fromarray(alpha.astype(np.uint8), "L").resize(size,
                    Image.NEAREST if binary else Image.LANCZOS)
        out.putalpha(a)
    out.save(dst)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--list", type=Path, default=DEFAULT_LIST)
    ap.add_argument("--manifest", type=Path, default=DEFAULT_MANIFEST)
    ap.add_argument("--work", type=Path, default=Path("build/hd_bake"))
    ap.add_argument("--install", type=Path, default=None,
                    help="copy the DDS into this folder (e.g. bakugan-recomp/assets/hd_textures)")
    ap.add_argument("--realesrgan", default=None, help="path to realesrgan-ncnn-vulkan.exe")
    ap.add_argument("--skip-ai", action="store_true", help="Lanczos for everything (no GPU)")
    args = ap.parse_args()

    texconv = find_texconv()
    rg = None if args.skip_ai else find_realesrgan(args.realesrgan)
    if not args.skip_ai and rg is None:
        raise SystemExit("realesrgan-ncnn-vulkan not found; pass --realesrgan or --skip-ai")

    man = {r["hash"]: r for r in csv.DictReader(args.manifest.open(encoding="utf-8"), delimiter="\t")}
    rows = list(csv.DictReader(args.list.open(encoding="utf-8"), delimiter="\t"))
    if not rows:
        raise SystemExit(f"{args.list} is empty")

    one_x = args.work / "1x"
    scaled_dir = args.work / "scaled"
    dds = args.work / "dds"
    for d in (one_x, scaled_dir, dds):
        shutil.rmtree(d, ignore_errors=True)
        d.mkdir(parents=True)

    ai_by_scale: dict[int, list[tuple[dict, dict, Path, bool]]] = {}
    for r in rows:
        m = man.get(r["hash"])
        if not m or not Path(m["png"]).is_file():
            print(f"skip {r['hash']}: no dump PNG (re-run the tour with BAKUGAN_DUMP_TEX=1)")
            continue
        src = Path(m["png"])
        scale = int(r["scale"])
        if scale == 1:
            scale_image(src, one_x / src.name, 1)
        elif r["note"].startswith("lanczos") or args.skip_ai:
            scale_image(src, scaled_dir / src.name, scale)
        else:
            im_a = np.asarray(Image.open(src).convert("RGBA"))[..., 3]
            soft_alpha = not bool(np.isin(im_a, (0, 255)).all())
            ai_in = args.work / f"ai_in_{scale}x"
            ai_a_in = args.work / f"ai_a_in_{scale}x"
            ai_in.mkdir(parents=True, exist_ok=True)
            scale_image(src, ai_in / src.name, 1, rgb_only=True)
            if soft_alpha:
                ai_a_in.mkdir(parents=True, exist_ok=True)
                Image.fromarray(im_a, "L").convert("RGB").save(ai_a_in / src.name)
            ai_by_scale.setdefault(scale, []).append((r, m, src, soft_alpha))

    for scale, ai_rows in sorted(ai_by_scale.items()):
        ai_in = args.work / f"ai_in_{scale}x"
        ai_out = args.work / f"ai_out_{scale}x"
        ai_a_in = args.work / f"ai_a_in_{scale}x"
        ai_a_out = args.work / f"ai_a_out_{scale}x"
        shutil.rmtree(ai_out, ignore_errors=True)
        ai_out.mkdir(parents=True)
        cmd = [str(rg), "-i", str(ai_in), "-o", str(ai_out), "-n", "realesr-animevideov3",
               "-s", str(scale), "-f", "png", "-t", "64"]
        print("running", " ".join(cmd), flush=True)
        res = subprocess.run(cmd, capture_output=True, text=True)
        if res.returncode != 0:
            print(res.stdout[-1500:])
            print(res.stderr[-1500:])
            return 1
        if ai_a_in.is_dir() and any(ai_a_in.glob("*.png")):
            shutil.rmtree(ai_a_out, ignore_errors=True)
            ai_a_out.mkdir(parents=True)
            cmd_a = [str(rg), "-i", str(ai_a_in), "-o", str(ai_a_out), "-n", "realesr-animevideov3",
                     "-s", str(scale), "-f", "png", "-t", "64"]
            print("running", " ".join(cmd_a), flush=True)
            res_a = subprocess.run(cmd_a, capture_output=True, text=True)
            if res_a.returncode != 0:
                print(res_a.stdout[-1500:])
                print(res_a.stderr[-1500:])
                return 1
        for r, m, src, soft_alpha in ai_rows:
            raw = ai_out / src.name
            if not raw.is_file():
                print(f"missing AI output for {src.name}")
                continue
            up = np.asarray(Image.open(raw).convert("RGB"))
            if up.shape[1] != int(m["w"]) * scale or up.shape[0] != int(m["h"]) * scale:
                print(f"AI size mismatch {src.name}")
                continue
            up_a = None
            if soft_alpha and (ai_a_out / src.name).is_file():
                up_a = np.asarray(Image.open(ai_a_out / src.name).convert("L"))
            scale_image(src, scaled_dir / src.name, scale, use_ai=up, use_ai_alpha=up_a)

    # Validate every output against the selection before compressing.
    bad = 0
    for r in rows:
        m = man.get(r["hash"])
        if not m:
            continue
        src = Path(m["png"])
        dst = (one_x if int(r["scale"]) == 1 else scaled_dir) / src.name
        if not dst.is_file():
            continue
        want = (int(m["w"]) * int(r["scale"]), int(m["h"]) * int(r["scale"]))
        if Image.open(dst).size != want:
            print(f"FAIL size {src.name}")
            bad += 1
    if bad:
        raise SystemExit(f"{bad} asset(s) with bad dimensions; not compressing")

    for folder in (one_x, scaled_dir):
        if any(folder.glob("*.png")):
            subprocess.run([str(texconv), "-f", "BC7_UNORM", "-m", "0", "-y",
                            "-o", str(dds)] + [str(p) for p in folder.glob("*.png")],
                           check=True, capture_output=True)

    produced = sorted(dds.glob("*.dds"))
    print(f"{len(produced)} DDS in {dds}")
    if args.install:
        args.install.mkdir(parents=True, exist_ok=True)
        for p in produced:
            shutil.copy2(p, args.install / p.name)
        print(f"installed into {args.install}")
    total = sum(p.stat().st_size for p in produced)
    print(f"pack size {total / 1048576:.1f} MB")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
