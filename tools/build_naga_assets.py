#!/usr/bin/env python3
"""Generate non-destructive Naga (Darkus, species_id=66) runtime mod assets.

Reads game/PS3_GAME/USRDIR/D00.BIN and D00.ARC read-only and writes the
custom asset files under mods/naga/ (811..816, 3599, 4016):
  - 813 (66_Naga_FI_P_1.bin): Dragonoid sphere animation (uncompressed)
  - 814 (66_Naga_FI_P_2.bin): Dragonoid sphere retextured to Naga Darkus (SEGS)
  - 815 (66_Naga_FI_U_1.bin): Dragonoid battle animations rebound to _66_Naga_root/naga (SEGS)
  - 816 (66_Naga_FI_U_2.bin): Real Naga monster mesh with Darkus ramp & subtle tint (SEGS)
  - 811 (66_Naga_FI_1.bin):   Combined 813 + 815 (SEGS)
  - 812 (66_Naga_FI_2.bin):   Combined 814 + 816 (SEGS)
  - 4016 (texture/bakugan/66_DA.bin): Provisional Naga Darkus 2D portraits (PAR\\x02)
  - 3599 (texture/bakugan/66.bin):    Combined 18-GTF portrait pack with DA slots patched
"""

from __future__ import annotations

import argparse
import colorsys
import json
import os
import re
import struct
import zlib
from pathlib import Path


def clamp01(x: float) -> float:
    return 0.0 if x < 0.0 else (1.0 if x > 1.0 else x)


def smoothstep(e0: float, e1: float, x: float) -> float:
    t = clamp01((x - e0) / (e1 - e0))
    return t * t * (3.0 - 2.0 * t)


def parse_d00_bin(bin_path: Path) -> list[tuple[int, str, int, int]]:
    db = bin_path.read_bytes()
    if db[:4] != b"PAA\x00":
        raise ValueError(f"Unexpected D00.BIN magic: {db[:4]!r}")
    count, table_off, off_tab = struct.unpack(">III", db[8:20])
    entries: list[tuple[int, str, int, int]] = []
    for i in range(count):
        name_off, sz, _, _ = struct.unpack(">IIII", db[table_off + i * 16 : table_off + i * 16 + 16])
        end = db.index(b"\x00", name_off)
        name = db[name_off:end].decode("latin-1")
        arc_off = struct.unpack(">I", db[off_tab + i * 4 : off_tab + i * 4 + 4])[0]
        entries.append((i, name, arc_off, sz))
    return entries


def read_d00_entry(arc_path: Path, entries: list[tuple[int, str, int, int]], idx: int) -> bytes:
    _, _, off, sz = entries[idx]
    with arc_path.open("rb") as f:
        f.seek(off)
        data = f.read(sz)
    if len(data) != sz:
        raise IOError(f"Short read for D00[{idx}]: got {len(data)} of {sz}")
    return data


def decompress_segs(buf: bytes) -> bytes:
    if buf[:4] != b"segs":
        return buf
    chunks = struct.unpack(">H", buf[6:8])[0]
    uncomp_sz = struct.unpack(">I", buf[8:12])[0]
    out = bytearray()
    for i in range(chunks):
        zsz, _usz, off = struct.unpack(">HHI", buf[16 + i * 8 : 24 + i * 8])
        if zsz == 0:
            zsz = 0x10000
        raw = buf[off & ~1 : (off & ~1) + zsz]
        if off & 1:
            out.extend(zlib.decompress(raw, -15))
        else:
            out.extend(raw)
    if len(out) != uncomp_sz:
        raise ValueError(f"SEGS size mismatch: expected {uncomp_sz}, got {len(out)}")
    return bytes(out)


def compress_segs(raw: bytes) -> bytes:
    chunk_size = 0x10000
    parts = [raw[i : i + chunk_size] for i in range(0, len(raw), chunk_size)] or [b""]
    n = len(parts)
    header_len = (16 + n * 8 + 15) & ~15
    table = bytearray()
    payload = bytearray()
    cur_off = header_len
    for part in parts:
        comp = zlib.compressobj(level=6, method=zlib.DEFLATED, wbits=-15)
        z = comp.compress(part) + comp.flush()
        usz_field = 0 if len(part) == 0x10000 else len(part)
        if len(z) < len(part) and len(z) < 0x10000:
            zsz_field = len(z)
            off_field = cur_off | 1
            blob = z
        else:
            zsz_field = 0 if len(part) == 0x10000 else len(part)
            off_field = cur_off
            blob = part
        table.extend(struct.pack(">HHI", zsz_field, usz_field, off_field))
        payload.extend(blob)
        cur_off += len(blob)
        pad = (-cur_off) & 15
        if pad:
            payload.extend(b"\x00" * pad)
            cur_off += pad
    header_pad = b"\x00" * (header_len - (16 + n * 8))
    total_sz = header_len + len(payload)
    hdr = struct.pack(">4sHHII", b"segs", 5, n, len(raw), total_sz)
    out = hdr + bytes(table) + header_pad + bytes(payload)
    if decompress_segs(out) != raw:
        raise RuntimeError("SEGS round-trip verification failed")
    return out


def map_rgb565_naga_sphere(c565: int) -> int:
    """Recolor red/gold Dragonoid sphere -> Naga White One (ivory-pearl body, dark slate-blue trim, crimson eyes)."""
    r = ((c565 >> 11) & 31) / 31.0
    g = ((c565 >> 5) & 63) / 63.0
    b = (c565 & 31) / 31.0
    h, s, v = colorsys.rgb_to_hsv(r, g, b)
    h_deg = h * 360.0
    if v < 0.07:
        return c565
    if 85.0 <= h_deg <= 165.0 and s >= 0.20:
        # Green Dragonoid eye -> vivid crimson-red Naga eye
        r, g, b = colorsys.hsv_to_rgb(358.0 / 360.0, clamp01(max(s, 0.90)), clamp01(max(v, 0.86)))
    elif 22.0 <= h_deg <= 68.0 and s >= 0.22:
        # Warm yellow/gold Dragonoid horn & markings -> dark steel/slate blue (matching Naga toy)
        t = smoothstep(24.0, 58.0, h_deg)
        nh = 216.0 + t * 6.0
        ns = clamp01(0.30 + s * 0.14)
        nv = clamp01(0.24 + v * 0.34)
        r, g, b = colorsys.hsv_to_rgb(nh / 360.0, ns, nv)
    elif (h_deg < 22.0 or h_deg >= 330.0) and s >= 0.14:
        # Red Dragonoid shell -> warm ivory / bone pearl-white Naga body
        is_hi = smoothstep(0.22, 0.78, v)
        nh = 44.0
        ns = clamp01(0.06 + (1.0 - is_hi) * 0.06)
        nv = clamp01(0.54 + is_hi * 0.39)
        r, g, b = colorsys.hsv_to_rgb(nh / 360.0, ns, nv)
    else:
        # Neutral vents / joints -> cool metallic silver-grey
        nv = clamp01(0.32 + v * 0.54)
        r, g, b = clamp01(nv * 0.96), clamp01(nv * 0.97), clamp01(nv * 1.01)
    ri = int(clamp01(r) * 31.0 + 0.5)
    gi = int(clamp01(g) * 63.0 + 0.5)
    bi = int(clamp01(b) * 31.0 + 0.5)
    return (ri << 11) | (gi << 5) | bi


def map_rgb565_naga_portrait(c565: int) -> int:
    """Recolor Pyrus Dragonoid 2D portraits (00_FI) -> Naga White One (ivory-pearl body, steel-slate accents, red eyes)."""
    r = ((c565 >> 11) & 31) / 31.0
    g = ((c565 >> 5) & 63) / 63.0
    b = (c565 & 31) / 31.0
    h, s, v = colorsys.rgb_to_hsv(r, g, b)
    h_deg = h * 360.0
    if v < 0.08:
        return c565
    if 80.0 <= h_deg <= 170.0 and s >= 0.20:
        # Green Dragonoid eyes -> glowing crimson-red Naga eyes
        r, g, b = colorsys.hsv_to_rgb(356.0 / 360.0, clamp01(max(s, 0.90)), clamp01(max(v, 0.86)))
    elif 22.0 <= h_deg <= 72.0 and s >= 0.22:
        # Gold/orange wing membranes, horn & trim -> steel slate-blue/silver (no purple)
        t = smoothstep(24.0, 62.0, h_deg)
        nh = 216.0 + t * 8.0
        ns = clamp01(0.22 + s * 0.14)
        nv = clamp01(0.36 + v * 0.34)
        r, g, b = colorsys.hsv_to_rgb(nh / 360.0, ns, nv)
    elif (h_deg < 22.0 or h_deg >= 325.0) and s >= 0.14:
        # Red dragon scales -> warm ivory / bone pearl-white Naga scales
        is_hi = smoothstep(0.24, 0.78, v)
        nh = 42.0
        ns = clamp01(0.05 + (1.0 - is_hi) * 0.06)
        nv = clamp01(0.50 + is_hi * 0.43)
        r, g, b = colorsys.hsv_to_rgb(nh / 360.0, ns, nv)
    ri = int(clamp01(r) * 31.0 + 0.5)
    gi = int(clamp01(g) * 63.0 + 0.5)
    bi = int(clamp01(b) * 31.0 + 0.5)
    return (ri << 11) | (gi << 5) | bi


def recolor_dxt1_inplace(buf: bytearray, mapper) -> None:
    for p in range(0, len(buf) - 7, 8):
        c0, c1, cbits = struct.unpack_from("<HHI", buf, p)
        nc0 = mapper(c0)
        nc1 = mapper(c1)
        if c0 > c1:
            if nc0 < nc1:
                nc0, nc1 = nc1, nc0
                cbits ^= 0x55555555
            elif nc0 == nc1:
                if nc0 < 0xFFFF:
                    nc0 += 1
                elif nc1 > 0:
                    nc1 -= 1
        elif nc0 > nc1:
            nc0, nc1 = nc1, nc0
            swapped = 0
            for k in range(0, 32, 2):
                v = (cbits >> k) & 3
                if v == 0:
                    v = 1
                elif v == 1:
                    v = 0
                swapped |= v << k
            cbits = swapped
        struct.pack_into("<HHI", buf, p, nc0, nc1, cbits)


def recolor_dxt35_inplace(buf: bytearray, mapper) -> None:
    """Recolor DXT3 (0x87) or DXT5 (0x88/0xA8) 16-byte blocks preserving alpha & indices."""
    for p in range(0, len(buf) - 15, 16):
        c0, c1 = struct.unpack_from("<HH", buf, p + 8)
        struct.pack_into("<HH", buf, p + 8, mapper(c0), mapper(c1))


def recolor_gtf_in_par(par: bytearray, idx: int, mapper) -> None:
    count = struct.unpack_from(">I", par, 8)[0]
    if idx >= count:
        raise IndexError(f"PAR GTF index {idx} >= {count}")
    gtf_off = struct.unpack_from(">I", par, 16 + idx * 4)[0]
    pix_off, pix_sz = struct.unpack_from(">II", par, gtf_off + 0x10)
    fmt = par[gtf_off + 0x18]
    abs_off = gtf_off + pix_off
    pix = bytearray(par[abs_off : abs_off + pix_sz])
    if (fmt & 0x1F) == 0x06:
        recolor_dxt1_inplace(pix, mapper)
    elif (fmt & 0x1F) in (0x07, 0x08):
        recolor_dxt35_inplace(pix, mapper)
    else:
        raise ValueError(f"Unsupported GTF format {fmt:#x} at idx {idx}")
    par[abs_off : abs_off + pix_sz] = pix


def extract_gtf_pixels(par: bytes, idx: int) -> tuple[int, bytes]:
    gtf_off = struct.unpack_from(">I", par, 16 + idx * 4)[0]
    pix_off, pix_sz = struct.unpack_from(">II", par, gtf_off + 0x10)
    fmt = par[gtf_off + 0x18]
    return fmt, par[gtf_off + pix_off : gtf_off + pix_off + pix_sz]


def encode_dxt5_rgba(rgba_img) -> bytes:
    """Encode an RGBA PIL Image (dims divisible by 4) into linear DXT5 (BC3) bytes."""
    import numpy as np

    arr = np.asarray(rgba_img.convert("RGBA"), dtype=np.uint8)
    h, w, _ = arr.shape
    if (w % 4) != 0 or (h % 4) != 0:
        raise ValueError(f"DXT5 dimensions must be multiples of 4, got {w}x{h}")

    bh, bw = h // 4, w // 4
    blocks = arr.reshape(bh, 4, bw, 4, 4).transpose(0, 2, 1, 3, 4).reshape(bh * bw, 16, 4)
    n = blocks.shape[0]

    # --- Alpha block (8 bytes): 8-level interpolation (a0 > a1) ---
    alpha = blocks[:, :, 3].astype(np.int32)
    a0 = alpha.max(axis=1)
    a1 = alpha.min(axis=1)
    # Force a0 > a1 when flat=0/255? If a0 == a1, idx 0 picks a0 directly.
    a_pal = np.empty((n, 8), dtype=np.int32)
    a_pal[:, 0] = a0
    a_pal[:, 1] = a1
    for k in range(1, 7):
        a_pal[:, k + 1] = ((7 - k) * a0 + k * a1 + 3) // 7
    a_idx = np.abs(alpha[:, :, None] - a_pal[:, None, :]).argmin(axis=2).astype(np.uint64)
    a_bits = np.zeros(n, dtype=np.uint64)
    for k in range(16):
        a_bits |= (a_idx[:, k] & 7) << (3 * k)

    # --- Color block (8 bytes): 4-color RGB565 endpoints using opaque pixels ---
    rgb = blocks[:, :, :3].astype(np.int32)
    opaque = alpha > 16
    has_opaque = opaque.any(axis=1)
    rgb_hi = np.where(opaque[:, :, None], rgb, -1).max(axis=1)
    rgb_lo = np.where(opaque[:, :, None], rgb, 256).min(axis=1)
    rgb_hi = np.where(has_opaque[:, None], rgb_hi, rgb.max(axis=1))
    rgb_lo = np.where(has_opaque[:, None], rgb_lo, rgb.min(axis=1))

    # Pick endpoints along principal luminance/channel range using actual block pixels
    # (prevents desaturated mud on high-contrast black-outline + white-scale blocks).
    axis = (rgb_hi - rgb_lo).astype(np.float32)
    proj = (rgb.astype(np.float32) * axis[:, None, :]).sum(axis=2)
    proj_hi = np.where(opaque, proj, -1e9)
    proj_lo = np.where(opaque, proj, 1e9)
    idx_max = np.where(has_opaque, proj_hi.argmax(axis=1), proj.argmax(axis=1))
    idx_min = np.where(has_opaque, proj_lo.argmin(axis=1), proj.argmin(axis=1))
    rows = np.arange(n)
    p0 = rgb[rows, idx_max]
    p1 = rgb[rows, idx_min]

    def to_565(c: np.ndarray) -> np.ndarray:
        r5 = (c[:, 0] * 31 + 127) // 255
        g6 = (c[:, 1] * 63 + 127) // 255
        b5 = (c[:, 2] * 31 + 127) // 255
        return ((r5 << 11) | (g6 << 5) | b5).astype(np.uint32)

    c0 = to_565(p0)
    c1 = to_565(p1)
    swap = c0 < c1
    c0, c1 = np.where(swap, c1, c0), np.where(swap, c0, c1)

    def from_565(c: np.ndarray) -> np.ndarray:
        r = ((c >> 11) & 31) * 255 // 31
        g = ((c >> 5) & 63) * 255 // 63
        b = (c & 31) * 255 // 31
        return np.stack([r, g, b], axis=1).astype(np.int32)

    q0 = from_565(c0)
    q1 = from_565(c1)
    c_pal = np.stack(
        [q0, q1, (2 * q0 + q1 + 1) // 3, (q0 + 2 * q1 + 1) // 3],
        axis=1,
    )
    diff = rgb[:, :, None, :] - c_pal[:, None, :, :]
    dist = (diff * diff).sum(axis=3)
    c_idx = dist.argmin(axis=2).astype(np.uint32)
    c_bits = np.zeros(n, dtype=np.uint32)
    for k in range(16):
        c_bits |= (c_idx[:, k] & 3) << (2 * k)

    out = np.empty((n, 16), dtype=np.uint8)
    out[:, 0] = a0.astype(np.uint8)
    out[:, 1] = a1.astype(np.uint8)
    for b_i in range(6):
        out[:, 2 + b_i] = ((a_bits >> (8 * b_i)) & 0xFF).astype(np.uint8)
    out[:, 8] = (c0 & 0xFF).astype(np.uint8)
    out[:, 9] = ((c0 >> 8) & 0xFF).astype(np.uint8)
    out[:, 10] = (c1 & 0xFF).astype(np.uint8)
    out[:, 11] = ((c1 >> 8) & 0xFF).astype(np.uint8)
    out[:, 12] = (c_bits & 0xFF).astype(np.uint8)
    out[:, 13] = ((c_bits >> 8) & 0xFF).astype(np.uint8)
    out[:, 14] = ((c_bits >> 16) & 0xFF).astype(np.uint8)
    out[:, 15] = ((c_bits >> 24) & 0xFF).astype(np.uint8)
    return out.tobytes()


def render_naga_foto_portrait(foto_path: Path, size: tuple[int, int], closeup: bool) -> bytes:
    """Frame 360-data/Foto.webp cleanly into baku2 (228x300) or baku3 (204x120) and encode as DXT5."""
    from PIL import Image

    src = Image.open(foto_path).convert("RGBA")
    bbox = src.getbbox()
    if bbox:
        src = src.crop(bbox)
    sw, sh = src.size
    tw, th = size

    if closeup:
        # Tight head + glowing red eye + neck + wing-crest crop matching vanilla baku3 banners.
        crop_box = (int(sw * 0.34), int(sh * 0.08), int(sw * 0.94), int(sh * 0.56))
        sub = src.crop(crop_box)
        scale = max(tw / sub.width, th / sub.height)
        nw, nh = max(1, int(round(sub.width * scale))), max(1, int(round(sub.height * scale)))
        resized = sub.resize((nw, nh), Image.Resampling.LANCZOS)
        left = (nw - tw) // 2
        top = (nh - th) // 2
        canvas = resized.crop((left, top, left + tw, top + th))
    else:
        # Full-body portrait framing Naga's head/wings/torso above the bottom-right G-Power badge.
        crop_box = (int(sw * 0.14), 0, int(sw * 0.96), int(sh * 0.96))
        sub = src.crop(crop_box)
        scale = min(tw / sub.width, th / sub.height) * 1.12
        nw, nh = max(1, int(round(sub.width * scale))), max(1, int(round(sub.height * scale)))
        resized = sub.resize((nw, nh), Image.Resampling.LANCZOS)
        canvas = Image.new("RGBA", (tw, th), (0, 0, 0, 0))
        ox = (tw - nw) // 2 - int(tw * 0.03)
        oy = max(0, (th - nh) // 2 - int(th * 0.04))
        canvas.paste(resized, (ox, oy), resized)

    return encode_dxt5_rgba(canvas)


def shift_naga_eye_dxt1_mips(par: bytearray, gtf_idx: int = 3) -> None:
    """Lower Naga's red iris by 32 px inside 66_Naga_U_03_FI.gtf's black eye socket (y=320..501)
    using lossless 4x4 DXT1 block shifts across mips 0..3 so Naga looks straight ahead instead of up."""
    gtf_off = struct.unpack_from(">I", par, 16 + gtf_idx * 4)[0]
    pix_off, pix_sz = struct.unpack_from(">II", par, gtf_off + 0x10)
    fmt, mips = par[gtf_off + 0x18], par[gtf_off + 0x19]
    w, h = struct.unpack_from(">HH", par, gtf_off + 0x20)
    if (fmt & 0x1F) != 0x06 or w != 512 or h != 512:
        return

    abs_off = gtf_off + pix_off
    pix = bytearray(par[abs_off : abs_off + pix_sz])
    black_blk = b"\x00\x00\x00\x00\x00\x00\x00\x00"
    mip_off = 0
    mw, mh = w, h
    for lvl in range(min(mips, 4)):
        bw, bh = max(1, mw // 4), max(1, mh // 4)
        shift_rows = 8 >> lvl  # 8, 4, 2, 1 block rows (+32 px at 512x512)
        bx0, bx1 = 24 >> lvl, (40 + (1 << lvl) - 1) >> lvl
        by0, by1 = 84 >> lvl, (101 + (1 << lvl) - 1) >> lvl
        saved = {}
        for by in range(by0, by1):
            for bx in range(bx0, bx1):
                o = mip_off + (by * bw + bx) * 8
                saved[(bx, by)] = bytes(pix[o : o + 8])
                pix[o : o + 8] = black_blk
        for (bx, by), blk in saved.items():
            ny = by + shift_rows
            if ny < bh:
                o = mip_off + (ny * bw + bx) * 8
                pix[o : o + 8] = blk
        mip_off += bw * bh * 8
        mw = max(1, mw // 2)
        mh = max(1, mh // 2)
    par[abs_off : abs_off + pix_sz] = pix


def patch_drago_u1_root_names(raw: bytes) -> bytes:
    """Rebind fixed-width zero-padded root node names in Dragonoid _U_1.bin to Naga across all 13 clips.
    Attack clips (clip[2..9]) name the root node 'dragonoid_' and channels 'dragonoid__*',
    so those must be mapped to 'naga' / 'naga_*' before generic 'dragonoid' -> 'naga'."""
    out = bytearray(raw)
    replacements = [
        (b"_00_Dragonoid_root", b"_66_Naga_root"),
        (b"dragonoid__", b"naga_"),
        (b"dragonoid_\x00", b"naga\x00"),
        (b"dragonoid", b"naga"),
    ]
    patched_count = 0
    for old_prefix, new_prefix in replacements:
        if old_prefix.endswith(b"\x00"):
            pat = re.compile(re.escape(old_prefix))
            for m in pat.finditer(bytes(out)):
                padded = new_prefix + b"\x00" * (len(old_prefix) - len(new_prefix))
                out[m.start() : m.start() + len(old_prefix)] = padded
                patched_count += 1
            continue
        pat = re.compile(re.escape(old_prefix) + rb"[A-Za-z0-9_]*\x00+")
        for m in pat.finditer(bytes(out)):
            full = m.group(0)
            nul_pos = full.index(b"\x00")
            old_str = full[:nul_pos]
            new_str = new_prefix + old_str[len(old_prefix) :]
            if len(new_str) > len(old_str):
                raise ValueError(f"Replacement longer than original: {old_str!r} -> {new_str!r}")
            padded = new_str + b"\x00" * (len(old_str) - len(new_str))
            out[m.start() : m.start() + len(old_str)] = padded
            patched_count += 1
    if patched_count == 0:
        raise RuntimeError("No Dragonoid root strings found in 00_Dragonoid_FI_U_1.bin")
    if b"dragonoid" in out or b"naga_\x00" in out or b"naga__" in out:
        raise RuntimeError("Unresolved root node/channel string left in 66_Naga_FI_U_1.bin")
    return bytes(out)


_SPHERE_TEXTURE_RENAMES = (
    (b"00_Dragonoid_P_n_FI.gtf", b"66_Naga_P_n_FI.gtf"),
    (b"00_Dragonoid_P_FI.gtf", b"66_Naga_P_FI.gtf"),
    (b"00_Dragonoid_P_n", b"66_Naga_P_n"),
    (b"00_Dragonoid_P", b"66_Naga_P"),
)


def rename_naga_sphere_textures(raw: bytes) -> bytes:
    """Keep the Naga sphere from sharing Dragonoid's global GTF/material names."""
    out = bytearray(raw)
    for old, new in _SPHERE_TEXTURE_RENAMES:
        if len(new) > len(old):
            raise ValueError("Replacement name exceeds its fixed table slot")
        needle = old + b"\x00"
        replacement = new + b"\x00" * (len(needle) - len(new))
        pos = 0
        while True:
            pos = out.find(needle, pos)
            if pos < 0:
                break
            out[pos : pos + len(needle)] = replacement
            pos += len(needle)
    return bytes(out)


def build_combined_1(p1: bytes, u1: bytes) -> bytes:
    """Merge *_P_1.bin and *_U_1.bin into *_1.bin (0x40 container header, 6 pairs)."""
    if struct.unpack_from(">I", p1, 0)[0] != 0x0C or struct.unpack_from(">I", u1, 0)[0] != 0x0C:
        raise ValueError("Unexpected *_1.bin container header")
    u1_off0, u1_sz0 = struct.unpack_from(">II", u1, 4 + 4 * 8)
    if u1_off0 != 0x40:
        raise ValueError(f"Unexpected _U_1 slot 4 offset: {u1_off0:#x}")
    p1_aligned = (len(p1) + 15) & ~15
    u1_payload = u1[0x40:]
    out = bytearray(p1_aligned + len(u1_payload))
    out[: len(p1)] = p1
    out[p1_aligned : p1_aligned + len(u1_payload)] = u1_payload
    struct.pack_into(">II", out, 4 + 4 * 8, p1_aligned, u1_sz0)
    return bytes(out)


def build_combined_2(p2: bytes, u2: bytes) -> bytes:
    """Merge *_P_2.bin (slots 0..2) and *_U_2.bin (slots 6..8) into *_2.bin (0x80 header)."""
    if struct.unpack_from(">I", p2, 0)[0] != 0x18 or struct.unpack_from(">I", u2, 0)[0] != 0x18:
        raise ValueError("Unexpected *_2.bin container header")
    u2_base = (len(p2) + 15) & ~15
    if u2_base == len(p2):
        u2_base += 16  # match vanilla 0x10-byte alignment gap (0x1048D0 -> 0x1048E0)
    u2_payload = u2[0x80:]
    out = bytearray(u2_base + len(u2_payload))
    out[: len(p2)] = p2
    out[u2_base : u2_base + len(u2_payload)] = u2_payload
    shift = u2_base - 0x80
    for slot in (6, 7, 8):
        off, sz = struct.unpack_from(">II", u2, 4 + slot * 8)
        if off != 0 and sz != 0:
            struct.pack_into(">II", out, 4 + slot * 8, off + shift, sz)
    return bytes(out)


def build_naga_assets(vfs_root: Path, out_dir: Path, portrait_path: Path | None = None) -> dict[str, dict[str, int | str]]:
    bin_path = vfs_root / "PS3_GAME" / "USRDIR" / "D00.BIN"
    arc_path = vfs_root / "PS3_GAME" / "USRDIR" / "D00.ARC"
    entries = parse_d00_bin(bin_path)
    by_name = {nm: idx for idx, nm, _, _ in entries}

    # 813: Sphere animation (uncompressed copy of Dragonoid _P_1, idx 45)
    naga_p1 = read_d00_entry(arc_path, entries, 45)

    # 814: Sphere model (Dragonoid _P_2 idx 46 -> recolor diffuse 00_Dragonoid_P_FI.gtf to Naga White One)
    drago_p2 = bytearray(decompress_segs(read_d00_entry(arc_path, entries, 46)))
    p2_par_off, p2_par_sz = struct.unpack_from(">II", drago_p2, 4 + 2 * 8)
    p2_par = bytearray(drago_p2[p2_par_off : p2_par_off + p2_par_sz])
    recolor_gtf_in_par(p2_par, 0, map_rgb565_naga_sphere)
    drago_p2[p2_par_off : p2_par_off + p2_par_sz] = p2_par
    naga_p2_raw = rename_naga_sphere_textures(bytes(drago_p2))

    # 815: Monster animations (Dragonoid _U_1 idx 47 -> rebind root node names to Naga across all 13 clips)
    drago_u1_raw = decompress_segs(read_d00_entry(arc_path, entries, 47))
    naga_u1_raw = patch_drago_u1_root_names(drago_u1_raw)

    # 816: Real Naga monster model (idx 816), original White One palette + centered red eye iris
    naga_u2 = bytearray(decompress_segs(read_d00_entry(arc_path, entries, 816)))
    u2_par_off, u2_par_sz = struct.unpack_from(">II", naga_u2, 4 + 8 * 8)
    u2_par = bytearray(naga_u2[u2_par_off : u2_par_off + u2_par_sz])
    shift_naga_eye_dxt1_mips(u2_par, 3)
    naga_u2[u2_par_off : u2_par_off + u2_par_sz] = u2_par
    naga_u2_raw = bytes(naga_u2)

    # 811 & 812: Combined animation & model containers
    naga_1_raw = build_combined_1(naga_p1, naga_u1_raw)
    naga_2_raw = build_combined_2(naga_p2_raw, naga_u2_raw)

    # 4016: texture/bakugan/66_DA.bin (3-GTF PAR\x02: baku1 sphere + baku2/baku3 from 360-data/Foto.webp when present)
    drago_fi_par = bytearray(read_d00_entry(arc_path, entries, by_name["texture/bakugan/00_FI.bin"]))
    naga_da_par = bytearray(read_d00_entry(arc_path, entries, 4016))
    foto_file = portrait_path if portrait_path is not None else Path("360-data/Foto.webp")
    use_foto = foto_file.is_file()
    for k in range(3):
        dst_gtf_off = struct.unpack_from(">I", naga_da_par, 16 + k * 4)[0]
        dst_pix_off, dst_pix_sz = struct.unpack_from(">II", naga_da_par, dst_gtf_off + 0x10)
        w, h = struct.unpack_from(">HH", naga_da_par, dst_gtf_off + 0x20)
        if use_foto and k in (1, 2):
            src_pix = render_naga_foto_portrait(foto_file, (w, h), closeup=(k == 2))
        else:
            recolor_gtf_in_par(drago_fi_par, k, map_rgb565_naga_portrait)
            _, src_pix = extract_gtf_pixels(drago_fi_par, k)
        if dst_pix_sz != len(src_pix):
            raise ValueError(f"Portrait slot {k} size mismatch: {dst_pix_sz} vs {len(src_pix)}")
        naga_da_par[dst_gtf_off + dst_pix_off : dst_gtf_off + dst_pix_off + dst_pix_sz] = src_pix

    # 3599: texture/bakugan/66.bin (18-GTF combined portrait pack: patch DA slots 4, 10, 16)
    naga_all_par = bytearray(read_d00_entry(arc_path, entries, by_name["texture/bakugan/66.bin"]))
    for k in range(3):
        _, src_pix = extract_gtf_pixels(naga_da_par, k)
        slot = k * 6 + 4  # DA = attribute 4
        dst_gtf_off = struct.unpack_from(">I", naga_all_par, 16 + slot * 4)[0]
        dst_pix_off, dst_pix_sz = struct.unpack_from(">II", naga_all_par, dst_gtf_off + 0x10)
        if dst_pix_sz == len(src_pix):
            naga_all_par[dst_gtf_off + dst_pix_off : dst_gtf_off + dst_pix_off + dst_pix_sz] = src_pix

    out_dir.mkdir(parents=True, exist_ok=True)
    outputs: dict[int, tuple[str, bytes]] = {
        811: ("66_Naga_FI_1.bin", compress_segs(naga_1_raw)),
        812: ("66_Naga_FI_2.bin", compress_segs(naga_2_raw)),
        813: ("66_Naga_FI_P_1.bin", naga_p1),
        814: ("66_Naga_FI_P_2.bin", compress_segs(naga_p2_raw)),
        815: ("66_Naga_FI_U_1.bin", compress_segs(naga_u1_raw)),
        816: ("66_Naga_FI_U_2.bin", compress_segs(naga_u2_raw)),
        3599: ("66.bin", bytes(naga_all_par)),
        4016: ("66_DA.bin", bytes(naga_da_par)),
    }

    manifest: dict[str, dict[str, int | str]] = {}
    for d00_idx, (label, payload) in outputs.items():
        fname = f"{d00_idx}.bin"
        (out_dir / fname).write_bytes(payload)
        manifest[str(d00_idx)] = {
            "file": fname,
            "d00_name": entries[d00_idx][1],
            "size": len(payload),
            "segs": 1 if payload[:4] == b"segs" else 0,
        }
    (out_dir / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    return manifest


def main() -> int:
    parser = argparse.ArgumentParser(description="Build Naga Darkus Phase-1 mod assets from D00.ARC")
    parser.add_argument("--vfs-root", type=Path, default=Path("game"), help="Directory containing PS3_GAME")
    parser.add_argument("--out", type=Path, default=Path("mods/naga"), help="Output mod directory")
    parser.add_argument("--portrait", type=Path, default=None, help="Optional PNG/WebP portrait for baku2/baku3")
    args = parser.parse_args()

    manifest = build_naga_assets(args.vfs_root, args.out, args.portrait)
    print(f"Generated {len(manifest)} Naga Darkus assets in {args.out}:")
    for idx_str, info in manifest.items():
        print(f"  [{int(idx_str):4d}] {info['file']:10s} ({info['size']:7d} B, segs={info['segs']}) <- {info['d00_name']}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
