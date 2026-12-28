#!/usr/bin/env python3
"""Build local PAL White Naga and compatible Silent Naga D00 overlay packages."""

from __future__ import annotations

import argparse
import hashlib
import json
import struct
from pathlib import Path
from tempfile import TemporaryDirectory

from build_naga_assets import (
    build_combined_1,
    build_combined_2,
    compress_segs,
    decompress_segs,
    encode_dxt5_rgba,
    parse_d00_bin,
    read_d00_entry,
)


REPO = Path(__file__).resolve().parents[1]
WORK = REPO / "360-data" / "Whithe Naga References" / "work"
CORE_NAMES = {
    811: "bakugan/66_Naga_FI_1.bin",
    812: "bakugan/66_Naga_FI_2.bin",
    813: "bakugan/66_Naga_FI_P_1.bin",
    814: "bakugan/66_Naga_FI_P_2.bin",
    815: "bakugan/66_Naga_FI_U_1.bin",
    816: "bakugan/66_Naga_FI_U_2.bin",
    3599: "texture/bakugan/66.bin",
    4016: "texture/bakugan/66_DA.bin",
}
SFX_NAMES = {
    5491: "sound/g_00dra.pas",
    5537: "sound/gbk_com.pas",
}
ALL_NAMES = {**CORE_NAMES, **SFX_NAMES}
VIRTUAL_STRIDE = 0x00400000
VIRTUAL_BASE = 0x72000000


def sha256(payload: bytes) -> str:
    return hashlib.sha256(payload).hexdigest()


def validate_disc(vfs_root: Path) -> list[tuple[int, str, int, int]]:
    game = vfs_root / "PS3_GAME"
    if b"BLES00758" not in (game / "PARAM.SFO").read_bytes():
        raise ValueError("White Naga currently targets the BLES00758 (PAL) overlay")
    usrdir = game / "USRDIR"
    entries = parse_d00_bin(usrdir / "D00.BIN")
    arc_size = (usrdir / "D00.ARC").stat().st_size
    if any(offset + size > min(arc_size, VIRTUAL_BASE) for _, _, offset, size in entries):
        raise ValueError("D00 ranges do not fit the stable overlay's virtual address space")
    for index, name in CORE_NAMES.items():
        if index >= len(entries) or entries[index][1] != name:
            raise ValueError(f"Unexpected PAL D00 entry {index}: expected {name}")
    return entries


def read_phase2(base: Path) -> dict[int, bytes]:
    manifest = json.loads((base / "manifest.json").read_text(encoding="utf-8-sig"))
    outputs = {}
    for index, name in CORE_NAMES.items():
        info = manifest[str(index)]
        if info["d00_name"] != name:
            raise ValueError(f"Unexpected source entry {index}: {info['d00_name']}")
        payload = (base / f"{index}.bin").read_bytes()
        if len(payload) != info["size"]:
            raise ValueError(f"Source entry {index} size differs from its manifest")
        outputs[index] = payload
    return outputs


def container_slot(data: bytes, slot: int, expected_magic: bytes | None = None) -> bytes:
    count = struct.unpack_from(">I", data)[0]
    if count not in (12, 24) or slot >= count // 2:
        raise ValueError("Unexpected model/animation container header")
    offset, size = struct.unpack_from(">II", data, 4 + 8 * slot)
    if offset < 4 + count * 4 or not size or offset + size > len(data):
        raise ValueError(f"Invalid model/animation container slot {slot}")
    result = data[offset:offset + size]
    if expected_magic and not result.startswith(expected_magic):
        raise ValueError(f"Unexpected magic for slot {slot}")
    return result


def patch_icon(par: bytes, slot: int, encoded: bytes) -> bytes:
    if not par.startswith(b"PAR\x02"):
        raise ValueError("Expected a portrait PAR archive")
    count = struct.unpack_from(">I", par, 8)[0]
    if not 0 <= slot < count:
        raise ValueError("Portrait slot is outside the archive")
    offset = struct.unpack_from(">I", par, 16 + slot * 4)[0]
    pixels, size = struct.unpack_from(">II", par, offset + 0x10)
    width, height = struct.unpack_from(">HH", par, offset + 0x20)
    if (width, height) != (136, 136) or par[offset + 0x18] & 0x1F != 8:
        raise ValueError("Expected a 136x136 DXT5 sphere portrait")
    start = offset + pixels
    if size != len(encoded) or start + size > len(par):
        raise ValueError("Portrait replacement must have the original byte size")
    result = bytearray(par)
    result[start:start + size] = encoded
    return bytes(result)


def flip_dxt5_horizontal(data: bytes, width: int, height: int) -> bytes:
    if width % 4 != 0 or height % 4 != 0:
        raise ValueError("DXT5 dimensions must be multiples of 4")
    bw, bh = width // 4, height // 4
    if len(data) != bw * bh * 16:
        raise ValueError("Unexpected DXT5 byte size")
    out = bytearray(len(data))
    for by in range(bh):
        row_off = by * bw * 16
        for bx in range(bw):
            src = row_off + bx * 16
            dst = row_off + (bw - 1 - bx) * 16
            out[dst:dst + 2] = data[src:src + 2]
            alpha_bits = int.from_bytes(data[src + 2:src + 8], "little")
            flipped_alpha = 0
            for r in range(4):
                row_idx = (alpha_bits >> (r * 12)) & 0xFFF
                new_row = (
                    ((row_idx & 0x007) << 9)
                    | ((row_idx & 0x038) << 3)
                    | ((row_idx & 0x1C0) >> 3)
                    | ((row_idx & 0xE00) >> 9)
                )
                flipped_alpha |= new_row << (r * 12)
            out[dst + 2:dst + 8] = flipped_alpha.to_bytes(6, "little")
            out[dst + 8:dst + 12] = data[src + 8:src + 12]
            for r in range(4):
                b = data[src + 12 + r]
                out[dst + 12 + r] = (
                    ((b & 0x03) << 6)
                    | ((b & 0x0C) << 2)
                    | ((b & 0x30) >> 2)
                    | ((b & 0xC0) >> 6)
                )
    return bytes(out)


def flip_par_dxt5_slot(par: bytes, slot: int, expected_size: tuple[int, int]) -> bytes:
    if not par.startswith(b"PAR\x02"):
        raise ValueError("Expected a portrait PAR archive")
    count = struct.unpack_from(">I", par, 8)[0]
    if not 0 <= slot < count:
        raise ValueError("Portrait slot is outside the archive")
    offset = struct.unpack_from(">I", par, 16 + slot * 4)[0]
    pixels, size = struct.unpack_from(">II", par, offset + 0x10)
    width, height = struct.unpack_from(">HH", par, offset + 0x20)
    if (width, height) != expected_size or par[offset + 0x18] & 0x1F != 8:
        raise ValueError(f"Expected a {expected_size[0]}x{expected_size[1]} DXT5 portrait")
    start = offset + pixels
    if start + size > len(par):
        raise ValueError("Portrait pixel buffer extends past archive end")
    result = bytearray(par)
    result[start:start + size] = flip_dxt5_horizontal(bytes(par[start:start + size]), width, height)
    return bytes(result)


def build_portraits(base: dict[int, bytes], icon_path: Path) -> tuple[bytes, bytes]:
    from PIL import Image

    with Image.open(icon_path) as image:
        image = image.convert("RGBA")
        if image.size != (136, 136):
            raise ValueError("The exported sphere icon must be 136x136")
        if image.getchannel("A").getextrema()[0] != 0:
            raise ValueError("The exported sphere icon must have a transparent background")
        encoded = encode_dxt5_rgba(image)
    da = flip_par_dxt5_slot(patch_icon(base[4016], 0, encoded), 2, (204, 120))
    all_par = flip_par_dxt5_slot(patch_icon(base[3599], 4, encoded), 16, (204, 120))
    return da, all_par


def validate_package(outputs: dict[int, bytes]) -> None:
    if set(outputs) not in (set(CORE_NAMES), set(ALL_NAMES)):
        raise ValueError("The overlay must include all eight PAL Naga entries (plus optional SFX banks)")
    for index, payload in outputs.items():
        if not payload or len(payload) > VIRTUAL_STRIDE:
            raise ValueError(f"Entry {index} exceeds the virtual slot size")
    models = {index: decompress_segs(outputs[index]) for index in range(811, 817)}
    sphere_animation = container_slot(models[813], 0)
    count, clip_offset, clip_size = struct.unpack_from(">III", sphere_animation)
    if (count != 2 or clip_offset + clip_size > len(sphere_animation) or
            sphere_animation[clip_offset:clip_offset + 4] != b"PMT\x01"):
        raise ValueError("Invalid sphere motion wrapper")
    sphere_rig = container_slot(models[813], 1, b"PMD\x01")
    if container_slot(models[811], 0) != sphere_animation or container_slot(models[811], 1) != sphere_rig:
        raise ValueError("Combined animation differs from the sphere motion or its rig")
    if container_slot(models[811], 4) != container_slot(models[815], 4):
        raise ValueError("Combined monster animation differs")
    for index in (812, 814):
        if (b"00_Dragonoid_P_FI.gtf" in models[index] or
                b"00_Dragonoid_P_n_FI.gtf" in models[index]):
            raise ValueError(f"Naga sphere asset {index} still uses Dragonoid texture names")
        if b"66_Naga_P_FI.gtf" not in models[index]:
            raise ValueError(f"Naga sphere asset {index} lacks its own texture name")
    for slot, magic in ((0, b"PMD\x01"), (1, b"PMD\x01"), (2, b"PAR\x02")):
        if container_slot(models[812], slot) != container_slot(models[814], slot, magic):
            raise ValueError(f"Combined model differs in sphere slot {slot}")
    for slot, magic in ((6, b"PMD\x01"), (7, b"PMD\x01"), (8, b"PAR\x02")):
        if container_slot(models[812], slot) != container_slot(models[816], slot, magic):
            raise ValueError(f"Combined model differs in monster slot {slot}")
    # Prevent battle heap / RSX buffer overflow (black screen flashes) when combined 812 exceeds 4 MiB uncompressed.
    if len(models[812]) >= VIRTUAL_STRIDE:
        raise ValueError(f"Uncompressed 812.bin ({len(models[812])} B) exceeds 4 MiB battle arena limit")
    # Verify strict 16-byte PAR\x02 name-table alignment and _DA texture naming in monster slot 8.
    par8 = container_slot(models[816], 8, b"PAR\x02")
    par_count = struct.unpack_from(">I", par8, 8)[0]
    name_base = (16 + 4 * par_count + 15) & ~15
    if name_base + 32 * par_count > struct.unpack_from(">I", par8, 16)[0]:
        raise ValueError("Monster PAR\\x02 name table overlaps first GTF payload")
    for idx in range(par_count):
        nm = par8[name_base + 32 * idx : name_base + 32 * (idx + 1)].split(b"\x00", 1)[0]
        if not nm.endswith(b".gtf"):
            raise ValueError(f"Misaligned PAR\\x02 name entry {idx}: {nm!r}")
        if nm.startswith(b"66_Naga") and not nm.endswith(b"_DA.gtf"):
            raise ValueError(f"Monster PAR\\x02 entry {idx} must use _DA.gtf suffix: {nm!r}")
    if not outputs[3599].startswith(b"PAR\x02") or not outputs[4016].startswith(b"PAR\x02"):
        raise ValueError("Invalid portrait archive")
    for sfx_idx in SFX_NAMES:
        if sfx_idx in outputs and not outputs[sfx_idx].startswith(b"PAR\x02"):
            raise ValueError(f"Invalid SFX PAR\\x02 archive for {sfx_idx}")


def write_package(target: Path, outputs: dict[int, bytes], variant: str,
                  sources: dict, attribution: str) -> None:
    validate_package(outputs)
    target = target.resolve()
    if target.exists():
        marker = target / "build-info.json"
        if not marker.is_file() or json.loads(marker.read_text(encoding="utf-8")).get("variant") != variant:
            raise ValueError(f"Refusing to replace an unrelated mod at {target}")
    target.parent.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(prefix=f".{variant}-", dir=target.parent) as temp:
        stage = Path(temp) / "package"
        stage.mkdir()
        manifest = {}
        for index, payload in outputs.items():
            filename = f"{index}.bin"
            (stage / filename).write_bytes(payload)
            manifest[str(index)] = {
                "file": filename,
                "d00_name": ALL_NAMES[index],
                "size": len(payload),
                "segs": int(payload.startswith(b"segs")),
                "sha256": sha256(payload),
            }
        (stage / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
        info = {"variant": variant, "title_id": "BLES00758", "sources": sources}
        (stage / "build-info.json").write_text(json.dumps(info, indent=2) + "\n", encoding="utf-8")
        (stage / "ATTRIBUTION.txt").write_text(attribution + "\n", encoding="utf-8")
        title = "White Naga" if variant == "white" else "Silent Naga"
        (stage / f"Probar {title}.cmd").write_text(
            '@echo off\nsetlocal\n'
            'cd /d "%~dp0..\\.." || exit /b 1\n'
            f'powershell -NoProfile -ExecutionPolicy Bypass -File tools\\play_naga.ps1 -Variant {variant}\n'
            'exit /b %errorlevel%\n', encoding="utf-8")
        previous = Path(temp) / "previous"
        if target.exists():
            target.rename(previous)
        try:
            stage.rename(target)
        except OSError:
            if previous.exists():
                previous.rename(target)
            raise
    print(f"Generated {title}: {target} ({len(outputs)} D00 entries)")


def center_naga_eye_u2(u2_raw: bytes, shift_blocks: int = 16) -> bytes:
    """Lower Naga's red iris inside 66_Naga_U_03_FI.gtf's black eye socket (by=84..124)
    so Naga looks straight ahead instead of upward into the upper eyelid."""
    par_off, par_sz = struct.unpack_from(">II", u2_raw, 4 + 8 * 8)
    par = bytearray(u2_raw[par_off : par_off + par_sz])
    gtf_off = struct.unpack_from(">I", par, 16 + 3 * 4)[0]
    pix_off, pix_sz = struct.unpack_from(">II", par, gtf_off + 0x10)
    fmt, mips = par[gtf_off + 0x18], par[gtf_off + 0x19]
    w, h = struct.unpack_from(">HH", par, gtf_off + 0x20)
    if (fmt & 0x1F) != 0x06 or w != 512 or h != 512:
        raise ValueError("Unexpected 66_Naga_U_03_FI.gtf format")
    abs_off = gtf_off + pix_off
    pix = bytearray(par[abs_off : abs_off + pix_sz])
    black_blk = b"\x00" * 8
    mip_off = 0
    mw, mh = w, h
    for lvl in range(min(mips, 5)):
        bw, bh = max(1, mw // 4), max(1, mh // 4)
        dy = shift_blocks >> lvl
        if dy > 0:
            bx0, bx1 = 24 >> lvl, (42 + (1 << lvl) - 1) >> lvl
            by0, by1 = 84 >> lvl, (101 + (1 << lvl) - 1) >> lvl
            saved = {}
            for by in range(by0, by1):
                for bx in range(bx0, bx1):
                    o = mip_off + (by * bw + bx) * 8
                    saved[(bx, by)] = bytes(pix[o : o + 8])
                    pix[o : o + 8] = black_blk
            for (bx, by), blk in saved.items():
                ny = by + dy
                if ny < bh:
                    o = mip_off + (ny * bw + bx) * 8
                    pix[o : o + 8] = blk
        mip_off += bw * bh * 8
        mw = max(1, mw // 2)
        mh = max(1, mh // 2)
    par[abs_off : abs_off + pix_sz] = pix
    out = bytearray(u2_raw)
    out[par_off : par_off + par_sz] = par
    return bytes(out)


def use_beam_for_all_attacks_u1(u1_raw: bytes) -> bytes:
    """Point Attack 1 slots (2..5, Dragonoid kick) to Attack 2 (slot 6, Dragonoid energy beam)."""
    base = struct.unpack_from(">I", u1_raw, 0x24)[0]
    beam_off, beam_len = struct.unpack_from(">II", u1_raw, base + 4 + 8 * 6)
    out = bytearray(u1_raw)
    for slot in (2, 3, 4, 5):
        struct.pack_into(">II", out, base + 4 + 8 * slot, beam_off, beam_len)
    return bytes(out)


def build_white(model: Path, icon: Path, base_dir: Path, outputs: dict[int, bytes],
                destination: Path, vfs_root: Path,
                entries: list[tuple[int, str, int, int]]) -> None:
    from white_naga_codec import build_sphere
    from white_naga_cinematics import build_cinematics, load_story_hover
    from white_naga_sfx import build_naga_attack_sfx
    from white_naga_vfx import apply_naga_attack_vfx_u1, inject_naga_attack_vfx

    p1, p2 = build_sphere(model, base_dir)
    p1_raw, p2_raw = decompress_segs(p1), decompress_segs(p2)
    # Lower Naga's red iris +64 px (+16 DXT1 block rows) inside vanilla 816's black socket so he looks straight ahead.
    vanilla_816 = read_d00_entry(vfs_root / "PS3_GAME" / "USRDIR" / "D00.ARC", entries, 816)
    u2_raw = center_naga_eye_u2(decompress_segs(vanilla_816), shift_blocks=16)
    u2_raw = inject_naga_attack_vfx(
        u2_raw,
        p2_raw,
        vfs_root=vfs_root,
        preview_png=destination.parent / f"{destination.name}_vfx_atlas.png",
    )
    hover_clip = load_story_hover(vfs_root)
    u1_raw, cinematic_metadata = build_cinematics(decompress_segs(outputs[815]), u2_raw, hover_clip)
    u1_raw = use_beam_for_all_attacks_u1(u1_raw)
    u1_raw = apply_naga_attack_vfx_u1(u1_raw, u2_raw)
    portrait_da, portrait_all = build_portraits(outputs, icon)
    sfx_outputs, sfx_metadata = build_naga_attack_sfx(
        vfs_root,
        entries,
        preview_wav=Path(r"C:\Temp\white_naga_sfx_preview\attack_sfx_timeline_preview.wav"),
    )
    result = dict(outputs)
    result.update({
        811: compress_segs(build_combined_1(p1_raw, u1_raw)),
        812: compress_segs(build_combined_2(p2_raw, u2_raw)),
        813: p1_raw,
        814: compress_segs(p2_raw),
        815: compress_segs(u1_raw),
        816: compress_segs(u2_raw),
        3599: portrait_all,
        4016: portrait_da,
    })
    result.update(sfx_outputs)
    data = json.loads(model.read_text(encoding="utf-8"))
    attribution = (
        "White Naga model: user-approved derivative of Infinity Dragonoid V2 - Bakugan\n"
        "NoShayminFeeding, CC BY-NC 4.0\n"
        "https://printables.com/model/832791-infinity-dragonoid-v2-bakugan\n"
        "https://creativecommons.org/licenses/by-nc/4.0/\n"
        "Local PAL overlay. Original game files are supplied by the player's own dump."
    )
    write_package(destination, result, "white", {
        "model_sha256": sha256(model.read_bytes()),
        "model": model.name,
        "model_source": data.get("source", ""),
        "icon_sha256": sha256(icon.read_bytes()),
        "phase2": {str(i): sha256(p) for i, p in outputs.items()},
        "cinematics": cinematic_metadata,
        "sfx": sfx_metadata,
    }, attribution)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--vfs-root", type=Path, default=REPO / "game")
    parser.add_argument("--phase2", type=Path, default=REPO / "mods" / "naga-phase2")
    parser.add_argument("--model", type=Path, default=WORK / "white_naga_export.json")
    parser.add_argument("--icon", type=Path, default=WORK / "white_naga_icon.png")
    parser.add_argument("--out", type=Path, default=REPO / "mods" / "white-naga")
    parser.add_argument("--silent-out", type=Path, default=REPO / "mods" / "silent-naga")
    parser.add_argument("--silent-only", action="store_true", help="Build only the compatible Silent overlay")
    parser.add_argument("--white-only", action="store_true", help="Build only the White Naga overlay")
    args = parser.parse_args()
    entries = validate_disc(args.vfs_root)
    base = read_phase2(args.phase2)
    attribution = (args.phase2 / "ATTRIBUTION.txt").read_text(encoding="utf-8-sig").strip()
    if not args.white_only:
        write_package(args.silent_out, base, "silent", {
            "phase2": {str(i): sha256(p) for i, p in base.items()},
            "omitted_indices": [5557, 5558],
        }, attribution)
    if not args.silent_only:
        build_white(args.model, args.icon, args.phase2, base, args.out, args.vfs_root, entries)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
