"""Generate HDP1 HD deltas for the Alice & Hal-G character-select atlas.

The mod rewrites the PAL character-select atlas (cha_256.gtf, D00 entries
2321..2328) to add Alice and Hal-G portraits. That changes the texture content
hash, so the vanilla HD pack's ab81b718 atlas no longer matches. This tool
splices the mod's 2x sprite sheet onto the base/localized 4K HD selector atlas
and writes one compact .hdp delta per modded atlas hash, referencing the
vanilla English HD atlas as its base.

Run after baking the HD pack and building the extra players pack:
  python tools\\build_extra_players.py
  python tools\\hd_pack_extra_players.py
  python tools\\package_bundled_mods.py
"""
from __future__ import annotations

import argparse
import shutil
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image

TOOLS_DIR = Path(__file__).resolve().parent
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

import build_button_prompts as bbp
import build_naga_assets as bna
import hd_pack_bake as bake
import hd_pack_localize as hdp

SELECTOR_IDS = range(2321, 2329)
ATLAS_OFFSET = 0x120
ATLAS_DIM = 2048
ATLAS_BYTES = ATLAS_DIM * ATLAS_DIM
ATLAS_FMT = 0x88


def guest_atlas(blob: bytes) -> tuple[bytes, str]:
    data = bna.decompress_segs(blob)
    raw = data[ATLAS_OFFSET:ATLAS_OFFSET + ATLAS_BYTES]
    if len(raw) != ATLAS_BYTES:
        raise ValueError("truncated cha_256 atlas")
    digest = f"{bbp.fnv1a64_tex(raw, ATLAS_DIM, ATLAS_DIM, ATLAS_FMT):016x}"
    return raw, digest


def block_mask(a: bytes, b: bytes) -> np.ndarray:
    ba = np.frombuffer(a, dtype=np.uint8).reshape(ATLAS_DIM // 4, ATLAS_DIM // 4, 16)
    bb = np.frombuffer(b, dtype=np.uint8).reshape(ATLAS_DIM // 4, ATLAS_DIM // 4, 16)
    return np.any(ba != bb, axis=2)


def main() -> int:
    root = TOOLS_DIR.parent
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--game-dir", type=Path, default=root / "game/PS3_GAME/USRDIR")
    ap.add_argument("--pack-dir", type=Path, default=root / "bakugan-recomp/assets/hd_textures")
    ap.add_argument("--mod-dir", type=Path, default=root / "analysis/alice_hal_g/players")
    ap.add_argument("--out", type=Path, default=None,
                    help="output directory (default: <mod-dir>/hd_textures)")
    ap.add_argument("--work", type=Path, default=root / "build/hd_extra_players")
    ap.add_argument("--install", type=Path, default=None,
                    help="also copy generated .hdp files into this folder")
    args = ap.parse_args()
    out_dir = args.out or args.mod_dir / "hd_textures"

    if not (args.game_dir / "D00.BIN").is_file():
        raise SystemExit(f"D00.BIN not found in {args.game_dir}")
    if not args.mod_dir.is_dir():
        raise SystemExit(f"{args.mod_dir} not found; run tools/build_extra_players.py first")

    entries = bna.parse_d00_bin(args.game_dir / "D00.BIN")
    original: dict[int, bytes] = {}
    for index in SELECTOR_IDS:
        raw, _digest = guest_atlas(bna.read_d00_entry(args.game_dir / "D00.ARC", entries, index))
        original[index] = raw
    base_raw = original[2321]
    base_hash = f"{bbp.fnv1a64_tex(base_raw, ATLAS_DIM, ATLAS_DIM, ATLAS_FMT):016x}"

    dds_files = sorted(args.pack_dir.glob(f"{base_hash}*.dds"))
    if not dds_files:
        raise SystemExit(f"base HD atlas {base_hash}*.dds not found in {args.pack_dir}")
    base_dds = dds_files[0]
    hd_w, hd_h, hd_mips, base_payload = hdp.parse_dds_bc7(base_dds)
    if hd_w != hd_h or hd_w % ATLAS_DIM:
        raise SystemExit(f"unexpected base HD atlas dimensions {hd_w}x{hd_h}")
    scale = hd_w // ATLAS_DIM

    sprite_path = args.mod_dir / "selector/sprites0.png"
    if not sprite_path.is_file():
        raise SystemExit(f"{sprite_path} not found")

    if args.work.exists():
        shutil.rmtree(args.work)
    decoded_png = args.work / "decoded"
    dds_src = args.work / "src_dds"
    target_png = args.work / "target_png"
    target_dds = args.work / "target_dds"
    for folder in (decoded_png, dds_src, target_png, target_dds):
        folder.mkdir(parents=True, exist_ok=True)

    texconv = bake.find_texconv()
    out_dir.mkdir(parents=True, exist_ok=True)

    up_sprite = args.work / "sprites2x.png"
    bake.scale_image(sprite_path, up_sprite, scale)
    sprite = np.asarray(Image.open(up_sprite).convert("RGBA"))
    if sprite.shape[:2] != (512 * scale, 768 * scale):
        raise SystemExit(f"unexpected sprite sheet size {sprite.shape[1]}x{sprite.shape[0]}")

    header = base_dds.read_bytes()[:148]

    localized_png: dict[str, Path] = {}
    jobs: dict[str, dict] = {}
    for index in SELECTOR_IDS:
        mod_blob = (args.mod_dir / "selector" / f"{index}.bin").read_bytes()
        mod_raw, mod_hash = guest_atlas(mod_blob)
        orig_raw = original[index]
        orig_hash = f"{bbp.fnv1a64_tex(orig_raw, ATLAS_DIM, ATLAS_DIM, ATLAS_FMT):016x}"
        if mod_hash not in jobs:
            jobs[mod_hash] = {
                "orig_raw": orig_raw,
                "orig_hash": orig_hash,
                "mod_raw": mod_raw,
                "indexes": [],
            }
        jobs[mod_hash]["indexes"].append(index)

        if orig_hash != base_hash and orig_hash not in localized_png:
            localized_hdp = next(args.pack_dir.glob(f"{orig_hash}_*.hdp"), None)
            if localized_hdp is None:
                raise SystemExit(
                    f"localized HDP for unmodified selector atlas {orig_hash} not found in "
                    f"{args.pack_dir}; rebuild the HD pack with localized deltas")
            payload = hdp.apply_hdp_to_payload(base_payload, localized_hdp)
            patched_dds = dds_src / f"{orig_hash}.dds"
            patched_dds.write_bytes(header + payload)
            localized_png[orig_hash] = patched_dds

    # Decode the base and each localized 4K atlas once.
    decode_dds = [base_dds, *localized_png.values()]
    hdp.run_texconv_to_png(texconv, decode_dds, decoded_png)

    target_pngs: list[Path] = []
    written: list[Path] = []
    total_bytes = 0
    for mod_hash, job in sorted(jobs.items()):
        orig_raw = job["orig_raw"]
        orig_hash = job["orig_hash"]
        if orig_hash == base_hash:
            source_png = decoded_png / f"{base_dds.stem}.png"
        else:
            source_png = decoded_png / f"{orig_hash}.png"
        if not source_png.is_file():
            raise SystemExit(f"texconv did not decode {source_png}")

        arr = np.asarray(Image.open(source_png).convert("RGBA")).copy()
        y0 = 1536 * scale
        x0 = 0
        sh, sw = sprite.shape[:2]
        region = arr[y0:y0 + sh, x0:x0 + sw]
        if region.shape != sprite.shape:
            raise SystemExit("sprite sheet outside HD atlas bounds")
        mask = sprite[..., 3] > 0
        region[mask] = sprite[mask]
        arr[y0:y0 + sh, x0:x0 + sw] = region

        png_path = target_png / f"{mod_hash}.png"
        Image.fromarray(arr, "RGBA").save(png_path)
        target_pngs.append(png_path)

        loc_diff = block_mask(base_raw, orig_raw)
        mod_diff = block_mask(orig_raw, job["mod_raw"])
        guest_mask = loc_diff | mod_diff
        bh_h, bw_h = hd_h // 4, hd_w // 4
        dirty0 = np.repeat(np.repeat(guest_mask, scale, axis=0), scale, axis=1)[:bh_h, :bw_h]
        dirty0 = hdp.dilate_mask(dirty0, radius=1)
        dirty_mips = hdp.propagate_dirty_mips(dirty0, hd_w, hd_h, hd_mips)
        job["dirty_mips"] = dirty_mips

    hdp.run_texconv_to_bc7(texconv, target_pngs, target_dds)
    for mod_hash, job in sorted(jobs.items()):
        targ_path = target_dds / f"{mod_hash}.dds"
        tw, th, tm, target_payload = hdp.parse_dds_bc7(targ_path)
        if (tw, th, tm) != (hd_w, hd_h, hd_mips):
            raise SystemExit(f"target DDS mismatch for {mod_hash}: {tw}x{th} mips={tm}")
        out_path = out_dir / f"{mod_hash}_{ATLAS_DIM}x{ATLAS_DIM}_fmt{ATLAS_FMT:02X}.hdp"
        count = hdp.write_hdp(out_path, base_hash, hd_w, hd_h, hd_mips,
                              base_payload, target_payload, job["dirty_mips"])
        header_check = struct.unpack_from("<4sIQIIII", out_path.read_bytes(), 0)
        if header_check[2] != int(base_hash, 16) or header_check[3:6] != (hd_w, hd_h, hd_mips):
            raise SystemExit(f"bad HDP header for {out_path}")
        written.append(out_path)
        total_bytes += out_path.stat().st_size
        print(f"{out_path.name}: {count} BC7 blocks, {out_path.stat().st_size} bytes "
              f"(entries {','.join(map(str, job['indexes']))})")
        if args.install:
            args.install.mkdir(parents=True, exist_ok=True)
            shutil.copy2(out_path, args.install / out_path.name)

    print(f"Wrote {len(written)} selector .hdp file(s), {total_bytes / 1024:.1f} KiB total "
          f"into {out_dir}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
