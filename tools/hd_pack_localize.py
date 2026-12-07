"""Generate HDP1 BC7 block-delta patches for localized UI and HD button prompts.

Instead of duplicating 154 full 4K BC7 DDS files (~1.9 GiB) across six extra
languages, this tool diffs each localized spani/* GTF against its English base,
upscales only the changed regions with Real-ESRGAN, encodes with texconv, and
writes compact HDP1 block-delta (.hdp) files alongside the base English .dds.

It also generates crisp HD button-prompt .hdp overlays for xbox, nintendo, and
keyboard_mouse on every colliding HD atlas (across all languages) so controller
prompts no longer downgrade 4K UI atlases back to 1x guest resolution.
"""
from __future__ import annotations

import argparse
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys

import numpy as np
from PIL import Image

TOOLS_DIR = Path(__file__).resolve().parent
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

import build_button_prompts as bbp
import hd_pack_bake as bake

HDP_MAGIC = b"HDP1"
LANG_SUFFIXES = ("ger", "fre", "spa", "ita", "dut", "swe")


def parse_dds_bc7(path: Path) -> tuple[int, int, int, bytes]:
    data = path.read_bytes()
    if len(data) < 148 or data[:4] != b"DDS ":
        raise ValueError(f"Not a valid DX10 DDS: {path}")
    h, w, _pitch, _depth, mips = struct.unpack_from("<5I", data, 12)
    fourcc = data[84:88]
    if fourcc == b"DX10":
        dxgi = struct.unpack_from("<I", data, 128)[0]
        off = 148
    else:
        raise ValueError(f"Unsupported DDS fourcc {fourcc!r} in {path}")
    if dxgi != 98:
        raise ValueError(f"Expected BC7_UNORM (98), got {dxgi} in {path}")
    mips = max(1, mips)
    total = dds_bc7_bytes(w, h, mips)
    if off + total > len(data):
        raise ValueError(f"Truncated DDS payload in {path}")
    return w, h, mips, data[off:off + total]


def dds_bc7_bytes(w: int, h: int, mips: int) -> int:
    total = 0
    for m in range(mips):
        mw = max(1, w >> m)
        mh = max(1, h >> m)
        total += ((mw + 3) // 4) * ((mh + 3) // 4) * 16
    return total


def mip_block_dims(w: int, h: int, mips: int) -> list[tuple[int, int, int]]:
    out: list[tuple[int, int, int]] = []
    cursor = 0
    for m in range(mips):
        mw = max(1, w >> m)
        mh = max(1, h >> m)
        bw = (mw + 3) // 4
        bh = (mh + 3) // 4
        out.append((cursor, bw, bh))
        cursor += bw * bh
    return out


def dilate_mask(mask: np.ndarray, radius: int = 1) -> np.ndarray:
    out = mask.copy()
    for _ in range(radius):
        cur = out
        pad = np.pad(cur, 1, mode="edge")
        out = (
            pad[0:-2, 0:-2] | pad[0:-2, 1:-1] | pad[0:-2, 2:] |
            pad[1:-1, 0:-2] | pad[1:-1, 1:-1] | pad[1:-1, 2:] |
            pad[2:,   0:-2] | pad[2:,   1:-1] | pad[2:,   2:]
        )
    return out


def propagate_dirty_mips(mask_mip0: np.ndarray, w: int, h: int, mips: int) -> list[np.ndarray]:
    masks: list[np.ndarray] = [mask_mip0]
    cur = mask_mip0
    for m in range(1, mips):
        mw = max(1, w >> m)
        mh = max(1, h >> m)
        bw = (mw + 3) // 4
        bh = (mh + 3) // 4
        ch, cw = cur.shape
        ph = bh * 2
        pw = bw * 2
        if ch < ph or cw < pw:
            padded = np.zeros((max(ch, ph), max(cw, pw)), dtype=bool)
            padded[:ch, :cw] = cur
        else:
            padded = cur[:ph, :pw]
        nxt = padded.reshape(bh, 2, bw, 2).any(axis=(1, 3))
        masks.append(nxt)
        cur = nxt
    return masks


def write_hdp(
    out_path: Path,
    base_hash_hex: str,
    w: int,
    h: int,
    mips: int,
    base_payload: bytes,
    target_payload: bytes,
    dirty_mips: list[np.ndarray],
) -> int:
    base_blocks = np.frombuffer(base_payload, dtype=np.uint8).reshape(-1, 16)
    targ_blocks = np.frombuffer(target_payload, dtype=np.uint8).reshape(-1, 16)
    records = bytearray()
    count = 0
    for (cursor, bw, bh), dmask in zip(mip_block_dims(w, h, mips), dirty_mips):
        ys, xs = np.where(dmask)
        if ys.size == 0:
            continue
        idxs = cursor + ys.astype(np.int64) * bw + xs.astype(np.int64)
        diff = np.any(base_blocks[idxs] != targ_blocks[idxs], axis=1)
        changed = idxs[diff]
        for idx in changed:
            idx_i = int(idx)
            records.extend(struct.pack("<I", idx_i))
            records.extend(targ_blocks[idx_i].tobytes())
            count += 1
    out_path.parent.mkdir(parents=True, exist_ok=True)
    header = struct.pack(
        "<4sIQIIII",
        HDP_MAGIC,
        0,
        int(base_hash_hex, 16),
        w,
        h,
        mips,
        count,
    )
    out_path.write_bytes(header + bytes(records))
    return count


def apply_hdp_to_payload(base_payload: bytes, hdp_path: Path) -> bytes:
    data = hdp_path.read_bytes()
    magic, _res, _bhash, w, h, mips, count = struct.unpack_from("<4sIQIIII", data, 0)
    if magic != HDP_MAGIC or 32 + count * 20 != len(data):
        raise ValueError(f"Invalid HDP file: {hdp_path}")
    total_blocks = dds_bc7_bytes(w, h, mips) // 16
    out = bytearray(base_payload)
    pos = 32
    for _ in range(count):
        (idx,) = struct.unpack_from("<I", data, pos)
        if idx >= total_blocks:
            raise ValueError(f"Block index {idx} >= {total_blocks} in {hdp_path}")
        out[idx * 16:idx * 16 + 16] = data[pos + 4:pos + 20]
        pos += 20
    return bytes(out)


def run_texconv_to_png(texconv: Path, dds_paths: list[Path], out_dir: Path) -> None:
    out_dir.mkdir(parents=True, exist_ok=True)
    if not dds_paths:
        return
    # Batch in small chunks to stay well under Windows command-line length limits.
    for i in range(0, len(dds_paths), 16):
        chunk = dds_paths[i:i + 16]
        subprocess.run(
            [str(texconv), "-ft", "png", "-f", "R8G8B8A8_UNORM", "-m", "1", "-y",
             "-o", str(out_dir)] + [str(p) for p in chunk],
            check=True,
            capture_output=True,
        )


def run_texconv_to_bc7(texconv: Path, png_paths: list[Path], out_dir: Path) -> None:
    out_dir.mkdir(parents=True, exist_ok=True)
    if not png_paths:
        return
    for i in range(0, len(png_paths), 12):
        chunk = png_paths[i:i + 12]
        cmd = [str(texconv), "-f", "BC7_UNORM", "-m", "0", "-gpu", "0", "-y",
               "-o", str(out_dir)] + [str(p) for p in chunk]
        res = subprocess.run(cmd, capture_output=True)
        if res.returncode != 0:
            subprocess.run(
                [str(texconv), "-f", "BC7_UNORM", "-m", "0", "-y",
                 "-o", str(out_dir)] + [str(p) for p in chunk],
                check=True,
                capture_output=True,
            )


def load_spani_gtfs(game_dir: Path) -> dict[tuple[str, str], dict[str, tuple[int, int, int, bytes]]]:
    entries = bbp.read_paa_entries(game_dir / "D00.BIN")
    arc_path = game_dir / "D00.ARC"
    groups: dict[tuple[str, str], dict[str, tuple[int, int, int, bytes]]] = {}
    with arc_path.open("rb") as arc:
        for ent in entries:
            if not ent.name.startswith("spani/"):
                continue
            folder, abase = ent.name.rsplit("/", 1)
            arc.seek(ent.arc_offset)
            dec = bbp.decompress_segs(arc.read(ent.arc_size))
            for gname, gtf in bbp.parse_par_gtfs(dec).items():
                groups.setdefault((folder, gname), {})[abase] = gtf
    return groups


def is_english_archive(abase: str) -> bool:
    return abase.endswith(".dat") and not any(abase.endswith(f"_{s}.dat") for s in LANG_SUFFIXES)


def main() -> int:
    repo_root = TOOLS_DIR.parent
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--game-dir", type=Path, default=repo_root / "game" / "PS3_GAME" / "USRDIR")
    ap.add_argument("--hd-dir", type=Path, default=repo_root / "bakugan-recomp" / "assets" / "hd_textures")
    ap.add_argument("--install-hd", type=Path, default=None,
                    help="also copy generated localized .hdp files into this folder (e.g. %%LOCALAPPDATA%%\\BakuganRecomp\\mods\\hd_textures)")
    ap.add_argument("--prompts-dir", type=Path, default=repo_root / "bakugan-recomp" / "assets" / "button_prompts")
    ap.add_argument("--work", type=Path, default=repo_root / "build" / "hd_localize")
    ap.add_argument("--realesrgan", default=None)
    ap.add_argument("--skip-ai", action="store_true")
    ap.add_argument("--skip-prompts", action="store_true")
    ap.add_argument("--langs", default="all", help="comma-separated lang suffixes (spa,fre,...) or 'all'")
    args = ap.parse_args()

    texconv = bake.find_texconv()
    rg = None if args.skip_ai else bake.find_realesrgan(args.realesrgan)
    if not args.skip_ai and rg is None:
        raise SystemExit("realesrgan-ncnn-vulkan not found; pass --realesrgan or --skip-ai")

    want_langs = set(LANG_SUFFIXES) if args.langs == "all" else {s.strip() for s in args.langs.split(",") if s.strip()}
    hd_dds = {p.name[:16].lower(): p for p in sorted(args.hd_dir.glob("*.dds"))}
    if not hd_dds:
        raise SystemExit(f"No base .dds files found in {args.hd_dir}")

    print(f"Scanning spani/* archives in {args.game_dir}...", flush=True)
    groups = load_spani_gtfs(args.game_dir)

    # Identify all English base GTFs that are in the HD pack.
    # Key: (folder, gname) -> (en_hash, dds_path, en_gtf, variants_dict)
    hd_groups: dict[tuple[str, str], tuple[str, Path, tuple[int, int, int, bytes], dict[str, tuple[int, int, int, bytes]]]] = {}
    for (folder, gname), variants in sorted(groups.items()):
        en_bases = [ab for ab in variants if is_english_archive(ab)]
        if not en_bases:
            continue
        en_gtf = variants[en_bases[0]]
        w, h, bf, raw_l0 = en_gtf
        en_hash = f"{bbp.fnv1a64_tex(raw_l0, w, h, bf):016x}"
        if en_hash in hd_dds:
            hd_groups[(folder, gname)] = (en_hash, hd_dds[en_hash], en_gtf, variants)

    print(f"Matched {len(hd_groups)} HD spani/* groups", flush=True)

    # Work folders
    if args.work.exists():
        shutil.rmtree(args.work)
    base_png_dir = args.work / "base_png"
    loc_png_dir = args.work / "loc_png"
    loc_dds_dir = args.work / "loc_dds"
    prompt_png_dir = args.work / "prompt_png"
    prompt_dds_dir = args.work / "prompt_dds"
    for d in (base_png_dir, loc_png_dir, loc_dds_dir, prompt_png_dir, prompt_dds_dir):
        d.mkdir(parents=True, exist_ok=True)

    # Step 1: Decode base English DDSs we actually need (localized OR button-prompt colliding).
    needed_base_dds: list[Path] = []
    loc_jobs: list[dict] = []
    seen_loc_hashes: set[str] = set()

    for (folder, gname), (en_hash, dds_path, en_gtf, variants) in sorted(hd_groups.items()):
        gw, gh, bf, raw_en = en_gtf
        hd_w, hd_h, hd_mips, _base_payload = parse_dds_bc7(dds_path)
        scale = hd_w // gw
        has_prompt_slots = any(bbp.slots_for_spani_gtf(folder, ab, gname) for ab in variants)
        has_loc = False

        bsz = 8 if bf == 0x86 else 16
        bw_g, bh_g = (gw + 3) // 4, (gh + 3) // 4
        b_en = np.frombuffer(raw_en, dtype=np.uint8).reshape(bh_g, bw_g, bsz)

        for abase, loc_gtf in sorted(variants.items()):
            if is_english_archive(abase):
                continue
            lang = abase.rsplit("_", 1)[-1].replace(".dat", "")
            if lang not in want_langs:
                continue
            lw, lh, lbf, raw_loc = loc_gtf
            if (lw, lh, lbf) != (gw, gh, bf) or raw_loc == raw_en:
                continue
            loc_hash = f"{bbp.fnv1a64_tex(raw_loc, lw, lh, lbf):016x}"
            if loc_hash == en_hash or loc_hash in hd_dds or loc_hash in seen_loc_hashes:
                continue
            seen_loc_hashes.add(loc_hash)
            has_loc = True
            b_loc = np.frombuffer(raw_loc, dtype=np.uint8).reshape(bh_g, bw_g, bsz)
            diff_g = np.any(b_en != b_loc, axis=2)
            ys, xs = np.where(diff_g)
            pad = 16
            x0 = max(0, int(xs.min()) * 4 - pad)
            y0 = max(0, int(ys.min()) * 4 - pad)
            x1 = min(gw, (int(xs.max()) + 1) * 4 + pad)
            y1 = min(gh, (int(ys.max()) + 1) * 4 + pad)
            loc_jobs.append({
                "folder": folder,
                "gname": gname,
                "abase": abase,
                "en_hash": en_hash,
                "dds_path": dds_path,
                "loc_hash": loc_hash,
                "gw": gw, "gh": gh, "bf": bf,
                "hd_w": hd_w, "hd_h": hd_h, "hd_mips": hd_mips, "scale": scale,
                "raw_loc": raw_loc,
                "diff_g": diff_g,
                "crop": (x0, y0, x1, y1),
            })

        if has_loc or has_prompt_slots:
            needed_base_dds.append(dds_path)

    print(f"Decoding {len(needed_base_dds)} base English DDS(s) to PNG...", flush=True)
    run_texconv_to_png(texconv, needed_base_dds, base_png_dir)

    # Step 2: Upscale localized crops in batched Real-ESRGAN runs (grouped by scale).
    print(f"Preparing {len(loc_jobs)} localized crop(s) for AI upscale...", flush=True)
    ai_by_scale: dict[int, list[dict]] = {}
    for job in loc_jobs:
        img = bbp.decode_rsx_level0(job["raw_loc"], job["gw"], job["gh"], job["bf"])
        x0, y0, x1, y1 = job["crop"]
        crop_im = img.crop((x0, y0, x1, y1))
        rgba = np.asarray(crop_im, dtype=np.float32)
        alpha = rgba[..., 3]
        soft_alpha = not bool(np.isin(alpha, (0, 255)).all())
        job["crop_im"] = crop_im
        job["soft_alpha"] = soft_alpha
        scale = job["scale"]
        if args.skip_ai or scale == 1:
            continue
        ai_in = args.work / f"ai_in_{scale}x"
        ai_a_in = args.work / f"ai_a_in_{scale}x"
        ai_in.mkdir(parents=True, exist_ok=True)
        rgb = bake.dilate(rgba[..., :3], alpha, iters=8)
        Image.fromarray(rgb.astype(np.uint8), "RGB").save(ai_in / f"{job['loc_hash']}.png")
        if soft_alpha:
            ai_a_in.mkdir(parents=True, exist_ok=True)
            Image.fromarray(alpha.astype(np.uint8), "L").convert("RGB").save(ai_a_in / f"{job['loc_hash']}.png")
        ai_by_scale.setdefault(scale, []).append(job)

    for scale, jobs in sorted(ai_by_scale.items()):
        ai_in = args.work / f"ai_in_{scale}x"
        ai_out = args.work / f"ai_out_{scale}x"
        ai_a_in = args.work / f"ai_a_in_{scale}x"
        ai_a_out = args.work / f"ai_a_out_{scale}x"
        ai_out.mkdir(parents=True, exist_ok=True)
        cmd = [str(rg), "-i", str(ai_in), "-o", str(ai_out), "-n", "realesr-animevideov3",
               "-s", str(scale), "-f", "png", "-t", "64"]
        print(f"Running Real-ESRGAN {scale}x on {len(jobs)} localized RGB crops...", flush=True)
        subprocess.run(cmd, check=True, capture_output=True)
        if ai_a_in.is_dir() and any(ai_a_in.glob("*.png")):
            ai_a_out.mkdir(parents=True, exist_ok=True)
            cmd_a = [str(rg), "-i", str(ai_a_in), "-o", str(ai_a_out), "-n", "realesr-animevideov3",
                     "-s", str(scale), "-f", "png", "-t", "64"]
            print(f"Running Real-ESRGAN {scale}x on localized soft-alpha crops...", flush=True)
            subprocess.run(cmd_a, check=True, capture_output=True)

    # Step 3: Splice upscaled localized crops onto decoded English HD PNGs, compress to BC7, write .hdp.
    base_png_cache: dict[str, np.ndarray] = {}
    base_dds_cache: dict[str, tuple[int, int, int, bytes]] = {}
    loc_hd_png_paths: dict[str, Path] = {}
    loc_payloads: dict[str, tuple[int, int, int, bytes]] = {}

    def get_base_png(en_hash: str, dds_path: Path) -> np.ndarray:
        if en_hash not in base_png_cache:
            p = base_png_dir / f"{dds_path.stem}.png"
            base_png_cache[en_hash] = np.asarray(Image.open(p).convert("RGBA"))
        return base_png_cache[en_hash]

    def get_base_dds(en_hash: str, dds_path: Path) -> tuple[int, int, int, bytes]:
        if en_hash not in base_dds_cache:
            base_dds_cache[en_hash] = parse_dds_bc7(dds_path)
        return base_dds_cache[en_hash]

    spliced_pngs: list[Path] = []
    for job in loc_jobs:
        scale = job["scale"]
        x0, y0, x1, y1 = job["crop"]
        cw, ch = x1 - x0, y1 - y0
        crop_im: Image.Image = job["crop_im"]
        if args.skip_ai or scale == 1:
            up_im = crop_im.resize((cw * scale, ch * scale), Image.Resampling.LANCZOS)
        else:
            raw_rgb = Image.open(args.work / f"ai_out_{scale}x" / f"{job['loc_hash']}.png").convert("RGB")
            if raw_rgb.size != (cw * scale, ch * scale):
                raw_rgb = raw_rgb.resize((cw * scale, ch * scale), Image.Resampling.LANCZOS)
            a_path = args.work / f"ai_a_out_{scale}x" / f"{job['loc_hash']}.png"
            if job["soft_alpha"] and a_path.is_file():
                up_a = Image.open(a_path).convert("L")
                if up_a.size != (cw * scale, ch * scale):
                    up_a = up_a.resize((cw * scale, ch * scale), Image.Resampling.LANCZOS)
            else:
                alpha_ch = crop_im.getchannel("A")
                up_a = alpha_ch.resize(
                    (cw * scale, ch * scale),
                    Image.Resampling.LANCZOS if job["soft_alpha"] else Image.Resampling.NEAREST,
                )
            up_im = raw_rgb.convert("RGBA")
            up_im.putalpha(up_a)

        base_arr = get_base_png(job["en_hash"], job["dds_path"]).copy()
        up_arr = np.asarray(up_im)
        # Splice strictly on the differing 4x4 guest-block mask so unchanged art stays untouched.
        pix_mask_g = np.repeat(np.repeat(job["diff_g"], 4 * scale, axis=0), 4 * scale, axis=1)
        sub_mask = pix_mask_g[y0 * scale:y1 * scale, x0 * scale:x1 * scale]
        region = base_arr[y0 * scale:y1 * scale, x0 * scale:x1 * scale]
        region[sub_mask] = up_arr[sub_mask]
        base_arr[y0 * scale:y1 * scale, x0 * scale:x1 * scale] = region

        out_png = loc_png_dir / f"{job['loc_hash']}_{job['gw']}x{job['gh']}_fmt{job['bf']:02X}.png"
        Image.fromarray(base_arr, "RGBA").save(out_png)
        spliced_pngs.append(out_png)
        loc_hd_png_paths[job["loc_hash"]] = out_png
        job["out_png"] = out_png

    print(f"Compressing {len(spliced_pngs)} localized HD atlas(es) to BC7...", flush=True)
    run_texconv_to_bc7(texconv, spliced_pngs, loc_dds_dir)

    loc_hdp_written: list[Path] = []
    loc_total_bytes = 0
    for job in loc_jobs:
        scale = job["scale"]
        bw_h, bh_h = job["hd_w"] // 4, job["hd_h"] // 4
        # Map guest 4x4 diff mask -> HD 4x4 block mask and dilate by 1 HD block for clean seams.
        dirty0 = np.repeat(np.repeat(job["diff_g"], scale, axis=0), scale, axis=1)[:bh_h, :bw_h]
        dirty0 = dilate_mask(dirty0, radius=1)
        dirty_mips = propagate_dirty_mips(dirty0, job["hd_w"], job["hd_h"], job["hd_mips"])
        base_w, base_h, base_m, base_payload = get_base_dds(job["en_hash"], job["dds_path"])
        targ_dds = loc_dds_dir / f"{job['out_png'].stem}.dds"
        tw, th, tm, targ_payload = parse_dds_bc7(targ_dds)
        assert (tw, th, tm) == (base_w, base_h, base_m)
        hdp_name = f"{job['loc_hash']}_{job['gw']}x{job['gh']}_fmt{job['bf']:02X}.hdp"
        hdp_path = args.hd_dir / hdp_name
        write_hdp(hdp_path, job["en_hash"], base_w, base_h, base_m, base_payload, targ_payload, dirty_mips)
        patched_payload = apply_hdp_to_payload(base_payload, hdp_path)
        loc_payloads[job["loc_hash"]] = (base_w, base_h, base_m, patched_payload)
        loc_hdp_written.append(hdp_path)
        loc_total_bytes += hdp_path.stat().st_size
        if args.install_hd:
            args.install_hd.mkdir(parents=True, exist_ok=True)
            shutil.copy2(hdp_path, args.install_hd / hdp_name)

    print(
        f"Wrote {len(loc_hdp_written)} localized .hdp file(s) ({loc_total_bytes / 1048576:.1f} MiB total)",
        flush=True,
    )

    if args.skip_prompts:
        return 0

    # Step 4: Generate crisp HD button_prompts .hdp overlays for all colliding HD atlases (EN + localized).
    prompt_jobs: list[dict] = []
    seen_prompt_keys: set[tuple[str, str]] = set()

    for (folder, gname), (en_hash, dds_path, _en_gtf, variants) in sorted(hd_groups.items()):
        base_w, base_h, base_m, base_payload = get_base_dds(en_hash, dds_path)
        for abase, (gw, gh, bf, raw_l0) in sorted(variants.items()):
            slots = bbp.slots_for_spani_gtf(folder, abase, gname)
            if not slots:
                continue
            tex_hash = f"{bbp.fnv1a64_tex(raw_l0, gw, gh, bf):016x}"
            if tex_hash == en_hash:
                src_png = base_png_dir / f"{dds_path.stem}.png"
                target_payload = base_payload
            elif tex_hash in loc_hd_png_paths:
                src_png = loc_hd_png_paths[tex_hash]
                target_payload = loc_payloads[tex_hash][3]
            else:
                continue
            scale = base_w // gw
            scaled_slots = [
                bbp.PatchSlot(
                    (s.box[0] * scale, s.box[1] * scale, s.box[2] * scale, s.box[3] * scale),
                    s.slot,
                    s.clear_mode,
                )
                for s in slots
            ]
            hd_img = Image.open(src_png).convert("RGBA")
            for style in bbp.STYLE_SPECS:
                if (style, tex_hash) in seen_prompt_keys:
                    continue
                seen_prompt_keys.add((style, tex_hash))
                patched_img = bbp.apply_patch_slots(hd_img, scaled_slots, style)
                out_png = prompt_png_dir / f"{style}_{tex_hash}.png"
                patched_img.save(out_png)
                prompt_jobs.append({
                    "style": style,
                    "tex_hash": tex_hash,
                    "w": base_w, "h": base_h, "mips": base_m,
                    "base_payload": target_payload,
                    "scaled_slots": scaled_slots,
                    "out_png": out_png,
                })

    print(f"Compressing {len(prompt_jobs)} HD button-prompt atlas(es) to BC7...", flush=True)
    run_texconv_to_bc7(texconv, [j["out_png"] for j in prompt_jobs], prompt_dds_dir)

    prompt_total_bytes = 0
    for job in prompt_jobs:
        w, h, mips = job["w"], job["h"], job["mips"]
        bw_h, bh_h = w // 4, h // 4
        dirty0 = np.zeros((bh_h, bw_h), dtype=bool)
        for s in job["scaled_slots"]:
            bx0 = max(0, s.box[0] // 4)
            by0 = max(0, s.box[1] // 4)
            bx1 = min(bw_h, (s.box[2] + 3) // 4)
            by1 = min(bh_h, (s.box[3] + 3) // 4)
            dirty0[by0:by1, bx0:bx1] = True
        dirty0 = dilate_mask(dirty0, radius=1)
        dirty_mips = propagate_dirty_mips(dirty0, w, h, mips)
        targ_dds = prompt_dds_dir / f"{job['out_png'].stem}.dds"
        tw, th, tm, targ_payload = parse_dds_bc7(targ_dds)
        assert (tw, th, tm) == (w, h, mips)
        hdp_path = args.prompts_dir / job["style"] / f"{job['tex_hash']}.hdp"
        write_hdp(hdp_path, job["tex_hash"], w, h, mips, job["base_payload"], targ_payload, dirty_mips)
        apply_hdp_to_payload(job["base_payload"], hdp_path)
        prompt_total_bytes += hdp_path.stat().st_size

    print(
        f"Wrote {len(prompt_jobs)} HD prompt .hdp file(s) ({prompt_total_bytes / 1048576:.1f} MiB total)",
        flush=True,
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
