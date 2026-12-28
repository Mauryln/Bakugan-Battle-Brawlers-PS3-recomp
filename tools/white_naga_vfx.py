"""Inject native Void Core (cfx_040) + electric arcs (cfx_078m) White Naga attack VFX
directly into 66_Naga_FI_U_2.bin (816.bin / 812.bin) and 66_Naga_FI_U_1.bin (815.bin / 811.bin).

Everything lives inside Naga's native PMD/PAR container (100% data-only):
- Slot 6 (Naga_U_Mesh): appends PTE[5] (66_Naga_VFX), PMA[5] (_Naga_VFX),
  PME[2] (native cfx_040 Void Core orb + aura bound to node 47 = effect00), and
  PME[3] (spiraling purple beam + lightning ribbons bound to node 48 = effect01).
- Slot 7 (Naga_U_line): untouched (no black toon outline on energy VFX).
- Slot 8 (PAR): appends tex[5] = 66_Naga_VFX_FI.gtf (512x512 DXT5 0x88, 1 mip)
  with strict 16-byte PAR\\x02 name-table alignment.
"""
from __future__ import annotations

import math
import struct
from pathlib import Path

import numpy as np
from PIL import Image

from build_naga_assets import (
    decompress_segs,
    encode_dxt5_rgba,
    parse_d00_bin,
    read_d00_entry,
)
from white_naga_codec import (
    STRIP_RESTART,
    cross,
    encode_table,
    length,
    pmd_sections,
    rewrite_slots,
    slots,
    snorm,
    sub,
    tables,
    u32,
    unit,
)

EFFECT00_NODE = 47
EFFECT01_NODE = 48
VFX_TEX_NAME = "66_Naga_VFX_DA.gtf"
VFX_PTE_STEM = "66_Naga_VFX"

MEV_000_EFFECT_INDEX = 2095
MEV_000_EFFECT_NAME = "effect/pack_MEV_000.bin"

# Local offsets in Bip01_Head (node 12) space:
# +X points out the snout (HeadNub at +14.04), +Y points down toward lower jaw (Ponytail_1).
ORB_HEAD_LOCAL = (28.0, 8.5, 0.0)
BEAM_HEAD_LOCAL = (11.0, 8.5, 0.0)

# Synchronized attack timing in slot 6 (t = 0.0..4.0s, 30 fps, 121 frames):
# Head tilts up until t~2.90s, then snaps forward/down at t=2.95..3.98s.
CHARGE_START = 1.10
CHARGE_END = 2.95
BEAM_START = 2.95
BEAM_FADE = 3.85
BEAM_END = 3.98


def _decode_dxt_blocks(data: bytes, width: int, height: int, is_dxt5: bool) -> Image.Image:
    """Decode PS3 linear DXT1 (0x86) or DXT5 (0x88) mip-0 pixels to an RGBA PIL Image."""
    bw, bh = max(1, width // 4), max(1, height // 4)
    blk_sz = 16 if is_dxt5 else 8
    raw = np.frombuffer(data[: bw * bh * blk_sz], dtype=np.uint8).reshape(bh, bw, blk_sz)

    # Color block is last 8 bytes for DXT5, or all 8 bytes for DXT1.
    cb = raw[:, :, 8:16] if is_dxt5 else raw
    c0 = cb[:, :, 0].astype(np.uint16) | (cb[:, :, 1].astype(np.uint16) << 8)
    c1 = cb[:, :, 2].astype(np.uint16) | (cb[:, :, 3].astype(np.uint16) << 8)

    def unpack565(c: np.ndarray) -> np.ndarray:
        r = ((c >> 11) & 31) * 255 // 31
        g = ((c >> 5) & 63) * 255 // 63
        b = (c & 31) * 255 // 31
        return np.stack([r, g, b], axis=-1).astype(np.int32)

    rgb0 = unpack565(c0)
    rgb1 = unpack565(c1)
    pal = np.zeros((bh, bw, 4, 3), dtype=np.int32)
    pal[:, :, 0] = rgb0
    pal[:, :, 1] = rgb1
    four_color = (c0 > c1) | is_dxt5
    m4 = four_color[:, :, None]
    pal[:, :, 2] = np.where(m4, (2 * rgb0 + rgb1) // 3, (rgb0 + rgb1) // 2)
    pal[:, :, 3] = np.where(m4, (rgb0 + 2 * rgb1) // 3, 0)

    c_bits = (
        cb[:, :, 4].astype(np.uint32)
        | (cb[:, :, 5].astype(np.uint32) << 8)
        | (cb[:, :, 6].astype(np.uint32) << 16)
        | (cb[:, :, 7].astype(np.uint32) << 24)
    )
    shifts = np.arange(0, 32, 2, dtype=np.uint32)
    c_idx = ((c_bits[:, :, None] >> shifts[None, None, :]) & 3).reshape(bh, bw, 4, 4)

    # Gather RGB per pixel: (bh, bw, 4, 4, 3)
    bi = np.arange(bh)[:, None, None, None]
    bj = np.arange(bw)[None, :, None, None]
    rgb = pal[bi, bj, c_idx]

    if is_dxt5:
        a0 = raw[:, :, 0].astype(np.int32)
        a1 = raw[:, :, 1].astype(np.int32)
        apal = np.zeros((bh, bw, 8), dtype=np.int32)
        apal[:, :, 0] = a0
        apal[:, :, 1] = a1
        gt = a0 > a1
        for k in range(2, 8):
            if k < 6:
                v_gt = ((8 - k) * a0 + (k - 1) * a1) // 7
                v_le = ((6 - k) * a0 + (k - 1) * a1) // 5
                apal[:, :, k] = np.where(gt, v_gt, v_le)
            elif k == 6:
                apal[:, :, k] = np.where(gt, (2 * a0 + 5 * a1) // 7, 0)
            else:
                apal[:, :, k] = np.where(gt, (a0 + 6 * a1) // 7, 255)
        a_bits = np.zeros((bh, bw), dtype=np.uint64)
        for k in range(6):
            a_bits |= raw[:, :, 2 + k].astype(np.uint64) << np.uint64(8 * k)
        ashifts = np.arange(0, 48, 3, dtype=np.uint64)
        a_idx = ((a_bits[:, :, None] >> ashifts[None, None, :]) & np.uint64(7)).astype(np.int32).reshape(bh, bw, 4, 4)
        alpha = apal[bi, bj, a_idx]
    else:
        alpha = np.where((~four_color[:, :, None, None]) & (c_idx == 3), 0, 255)

    rgba = np.concatenate([rgb, alpha[:, :, :, :, None]], axis=-1).astype(np.uint8)
    rgba = rgba.transpose(0, 2, 1, 3, 4).reshape(bh * 4, bw * 4, 4)
    return Image.fromarray(rgba[:height, :width], mode="RGBA")


def _extract_par_gtf_map(pack_dec: bytes) -> dict[str, Image.Image]:
    """Decode all GTF textures embedded in PAR\\x02 archives inside an effect pack."""
    out: dict[str, Image.Image] = {}
    pos = 0
    while True:
        off = pack_dec.find(b"PAR\x02", pos)
        if off < 0:
            break
        count = u32(pack_dec, off + 8)
        if 0 < count < 64:
            name_base = off + ((16 + 4 * count + 15) & ~15)
            for i in range(count):
                gtf_off = off + u32(pack_dec, off + 16 + 4 * i)
                name = pack_dec[name_base + 32 * i : name_base + 32 * (i + 1)].split(b"\x00", 1)[0].decode("ascii", "ignore")
                if not name.endswith(".gtf") or gtf_off + 0x24 > len(pack_dec):
                    continue
                pix_off, pix_sz = struct.unpack_from(">II", pack_dec, gtf_off + 0x10)
                fmt = pack_dec[gtf_off + 0x18] & 0x1F
                w, h = struct.unpack_from(">HH", pack_dec, gtf_off + 0x20)
                if fmt in (6, 8) and 16 <= w <= 1024 and 16 <= h <= 1024 and gtf_off + pix_off + pix_sz <= len(pack_dec):
                    out[name] = _decode_dxt_blocks(pack_dec[gtf_off + pix_off : gtf_off + pix_off + pix_sz], w, h, fmt == 8)
        pos = off + 4
    return out


def _decode_pme_triangles(rec: bytes) -> tuple[list[tuple[tuple[float, float, float], tuple[float, float, float], tuple[float, float]]], list[tuple[int, int, int]]]:
    """Decode a native PME (fmt 0x5, 0x45, or 0x47) into (pos, normal, uv) vertices + triangles."""
    hsz = u32(rec, 4)
    fmt = u32(rec, 0x40)
    vc = u32(rec, 0x44)
    vpos, vsz, ic, ipos, _ = struct.unpack_from(">5I", rec, 0x48)
    stride = vsz // vc
    verts = []
    for i in range(vc):
        vo = hsz + vpos + i * stride
        x, y, z, _ = struct.unpack_from(">4f", rec, vo)
        if fmt == 0x47 and stride == 48:
            nx, ny, nz, _ = struct.unpack_from(">4h", rec, vo + 16)
            n = unit((nx / 32767.0, ny / 32767.0, nz / 32767.0))
            u, v = struct.unpack_from(">2f", rec, vo + 24)
        else:
            # fmt 0x5 (24B) or 0x45 (40B): pos(4f) + uv(2f) [+ color(4f)]
            u, v = struct.unpack_from(">2f", rec, vo + 16)
            n = unit((x, y, z)) if (x * x + y * y + z * z) > 1e-8 else (0.0, 0.0, 1.0)
        verts.append(((x, y, z), n, (u, v)))

    idxs = struct.unpack_from(f">{ic}H", rec, hsz + ipos)
    tris: list[tuple[int, int, int]] = []
    strip: list[int] = []
    for idx in idxs:
        if idx == STRIP_RESTART or idx == 0xFFFF:
            strip.clear()
            continue
        strip.append(idx)
        if len(strip) >= 3:
            a, b, c = strip[-3], strip[-2], strip[-1]
            if len(strip) % 2 == 0:
                b, c = c, b
            if a != b and b != c and a != c and max(a, b, c) < vc:
                tris.append((a, b, c))
    return verts, tris


def load_mev000_effect_pack(vfs_root: Path) -> bytes:
    """Load and decompress D00[2095] (effect/pack_MEV_000.bin) from the user's local dump."""
    usrdir = vfs_root / "PS3_GAME" / "USRDIR"
    entries = parse_d00_bin(usrdir / "D00.BIN")
    if MEV_000_EFFECT_INDEX >= len(entries) or entries[MEV_000_EFFECT_INDEX][1] != MEV_000_EFFECT_NAME:
        raise ValueError(f"Expected {MEV_000_EFFECT_NAME} at D00[{MEV_000_EFFECT_INDEX}]")
    raw = read_d00_entry(usrdir / "D00.ARC", entries, MEV_000_EFFECT_INDEX)
    return decompress_segs(raw) if raw.startswith(b"segs") else raw


def build_void_core_geometry_from_pack(pack_dec: bytes | None = None, orb_scale: float = 1.0, aura_scale: float = 1.0) -> tuple[list, list]:
    """Build 100% native fmt=0x207 multi-layer Void Core charge orb for PME[2] (effect00),
    strictly bounded within R <= 32 u so it never clips the camera:
    - Inner incandescent white-lavender core sphere (R=13.5 u, opaque bright center)
    - Mid translucent violet vortex shell (R=22.5 u, sampled from cfx_040m_03/04 with radial alpha)
    - 3 tilted glowing energy rings (R=26..28.5 u, sampled from cfx_040m_05 alpha aura)
    - 12 converging electric sparks/arcs (R=22..31.5 u, cyan/white/violet) pulling into the core
    """
    vertices: list[tuple[tuple[float, float, float], tuple[float, float, float], tuple[float, float]]] = []
    triangles: list[tuple[int, int, int]] = []

    def add_sphere(radius: float, stacks: int, slices: int, u0: float, v0: float, ur: float, vr: float, flip: bool = False):
        base = len(vertices)
        for i in range(stacks + 1):
            phi = math.pi * i / stacks
            sp, cp = math.sin(phi), math.cos(phi)
            for j in range(slices + 1):
                theta = math.tau * j / slices
                nx, ny, nz = sp * math.cos(theta), cp, sp * math.sin(theta)
                # Radial mapping from center so the rim/core gradient reads from every camera angle
                u = u0 + ur * math.cos(theta) * (0.20 + 0.80 * sp)
                v = v0 + vr * math.sin(theta) * (0.20 + 0.80 * sp)
                n = (-nx, -ny, -nz) if flip else (nx, ny, nz)
                vertices.append(((nx * radius, ny * radius, nz * radius), n, (u, v)))
        st = slices + 1
        for i in range(stacks):
            for j in range(slices):
                a = base + i * st + j
                b = a + 1
                c = a + st
                d = c + 1
                if i > 0:
                    triangles.append((a, b, c) if flip else (a, c, b))
                if i < stacks - 1:
                    triangles.append((b, d, c) if flip else (b, c, d))

    # 1. Inner incandescent white-lavender core (R=13.5 u) -> top-left bright core zone (0.125, 0.125)
    add_sphere(13.5, 12, 20, u0=0.125, v0=0.125, ur=0.105, vr=0.105)

    # 2. Mid translucent violet vortex shell (R=22.5 u) -> top-left vortex zone (0.375, 0.25)
    add_sphere(22.5, 16, 28, u0=0.375, v0=0.25, ur=0.11, vr=0.21)

    # 3. Three tilted glowing energy rings (R=26..28.5 u) -> top-right cfx_040m_05 aura quadrant
    for rx, ry, rz, r_maj, r_min in (
        (0.25, 0.0, 0.0, 26.5, 1.45),
        (1.35, 0.45, 0.2, 28.0, 1.25),
        (-0.85, 1.25, 0.5, 27.2, 1.25),
    ):
        cx, sx = math.cos(rx), math.sin(rx)
        cy, sy = math.cos(ry), math.sin(ry)
        cz, sz = math.cos(rz), math.sin(rz)

        def rot(p):
            x, y, z = p
            y, z = y * cx - z * sx, y * sx + z * cx
            x, z = x * cy + z * sy, -x * sy + z * cy
            x, y = x * cz - y * sz, x * sz + y * cz
            return (x, y, z)

        n_maj, n_min = 28, 6
        base = len(vertices)
        for i in range(n_maj + 1):
            a = math.tau * i / n_maj
            ca, sa = math.cos(a), math.sin(a)
            for j in range(n_min + 1):
                b = math.tau * j / n_min
                cb, sb = math.cos(b), math.sin(b)
                rr = r_maj + r_min * cb
                p = rot((rr * ca, rr * sa, r_min * sb))
                n = unit(rot((cb * ca, cb * sa, sb)))
                u = 0.53 + 0.44 * (i / n_maj)
                v = 0.04 + 0.42 * (j / n_min)
                vertices.append((p, n, (u, v)))
        st = n_min + 1
        for i in range(n_maj):
            for j in range(n_min):
                a0 = base + i * st + j
                triangles.append((a0, a0 + st, a0 + 1))
                triangles.append((a0 + 1, a0 + st, a0 + st + 1))

    # 4. Twelve converging electric sparks/arcs (R=20..31.5 u) pulling into the core
    for k in range(12):
        az = math.tau * k / 12.0 + 0.17 * math.sin(7 * k)
        el = 0.72 * math.sin(k * 2.35)
        dir_out = unit((math.cos(az) * math.cos(el), math.sin(az) * math.cos(el), math.sin(el)))
        ref = (0.0, 0.0, 1.0) if abs(dir_out[2]) < 0.9 else (1.0, 0.0, 0.0)
        t1 = unit(cross(dir_out, ref))
        t2 = unit(cross(dir_out, t1))

        # Alternate electric cyan-blue (even) and hot white-violet (odd) strips in top-left bottom band
        u_base = 0.05 if (k % 2 == 0) else 0.16
        prof = [
            (19.5, 0.15, 0.28),
            (23.0, 1.35, 0.34),
            (27.0, 0.95, 0.40),
            (31.2, 0.10, 0.46),
        ]
        n_sides = 5
        base = len(vertices)
        for dist, rad, v_uv in prof:
            for j in range(n_sides + 1):
                ang = math.tau * j / n_sides
                ca, sa = math.cos(ang), math.sin(ang)
                px = dir_out[0] * dist + (t1[0] * ca + t2[0] * sa) * rad
                py = dir_out[1] * dist + (t1[1] * ca + t2[1] * sa) * rad
                pz = dir_out[2] * dist + (t1[2] * ca + t2[2] * sa) * rad
                n = unit((t1[0] * ca + t2[0] * sa, t1[1] * ca + t2[1] * sa, t1[2] * ca + t2[2] * sa))
                u_uv = u_base + 0.07 * (j / n_sides)
                vertices.append(((px, py, pz), n, (u_uv, v_uv)))
        st = n_sides + 1
        for i in range(len(prof) - 1):
            for j in range(n_sides):
                a0 = base + i * st + j
                triangles.append((a0, a0 + 1, a0 + st))
                triangles.append((a0 + 1, a0 + st + 1, a0 + st))

    return vertices, triangles


def generate_vfx_atlas_image(pack_dec: bytes | None = None, size: int = 512) -> Image.Image:
    """Compose a 512x512 RGBA DXT5 VFX atlas with real depth, luminance contrast, and alpha:
    - Top-left upper-left (0..128, 0..128): Incandescent white-lavender inner core (opaque)
    - Top-left lower-left (0..128, 128..256): Electric cyan & hot white-violet spark gradients
    - Top-left right half (128..256, 0..256): Translucent violet vortex (cfx_040m_03/04 + radial glow, alpha ~0.58)
    - Top-right (256..512, 0..256): Native cfx_040m_05 Void Core aura ribbons (DXT5 alpha preserved)
    - Bottom (0..512, 256..512): Spiraling dark-violet translucent plasma beam + native cfx_078m_01 lightning arcs
    """
    half = size // 2
    q = half // 2
    atlas = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    gtfs = _extract_par_gtf_map(pack_dec) if pack_dec is not None else {}

    # 1a. Top-left upper-left (0..128, 0..128): Incandescent white-lavender core
    yy, xx = np.mgrid[0:q, 0:q].astype(np.float32)
    rr = np.hypot((xx - q * 0.5) / (q * 0.5), (yy - q * 0.5) / (q * 0.5))
    hot = np.exp(-(rr / 0.62) ** 2)
    core_arr = np.zeros((q, q, 4), dtype=np.uint8)
    core_arr[:, :, 0] = np.clip(175 + 80 * hot, 0, 255)
    core_arr[:, :, 1] = np.clip(115 + 140 * hot, 0, 255)
    core_arr[:, :, 2] = np.clip(235 + 20 * hot, 0, 255)
    core_arr[:, :, 3] = 255
    atlas.paste(Image.fromarray(core_arr, mode="RGBA"), (0, 0))

    # 1b. Top-left lower-left (0..128, 128..256): Electric cyan (left) & hot white-violet (right) sparks
    yy_s, xx_s = np.mgrid[0:q, 0:q].astype(np.float32)
    v_s = yy_s / float(q)
    glow_s = np.clip(1.0 - v_s * 0.65, 0.25, 1.0)
    sp_arr = np.zeros((q, q, 4), dtype=np.uint8)
    # Left half: electric cyan-blue
    sp_arr[:, : q // 2, 0] = np.clip(95 + 150 * glow_s[:, : q // 2] ** 2, 0, 255)
    sp_arr[:, : q // 2, 1] = np.clip(190 + 65 * glow_s[:, : q // 2], 0, 255)
    sp_arr[:, : q // 2, 2] = 255
    # Right half: hot white-magenta
    sp_arr[:, q // 2 :, 0] = 255
    sp_arr[:, q // 2 :, 1] = np.clip(110 + 145 * glow_s[:, q // 2 :] ** 1.5, 0, 255)
    sp_arr[:, q // 2 :, 2] = 255
    sp_arr[:, :, 3] = np.clip(255 * (1.0 - 0.55 * v_s), 90, 255)
    atlas.paste(Image.fromarray(sp_arr, mode="RGBA"), (0, q))

    # 1c. Top-left right half (128..256, 0..256): Translucent violet vortex using cfx_040m_03/04
    yy_v, xx_v = np.mgrid[0:half, 0:q].astype(np.float32)
    nx = (xx_v - q * 0.5) / (q * 0.5)
    ny = (yy_v - half * 0.5) / (half * 0.5)
    rv = np.hypot(nx, ny)
    ang = np.arctan2(ny, nx)
    swirl = 0.5 + 0.5 * np.sin(5.0 * ang + 8.0 * rv)
    rim = np.exp(-((rv - 0.86) / 0.16) ** 2)
    if "cfx_040m_03.gtf" in gtfs and "cfx_040m_04.gtf" in gtfs:
        s_arr = np.asarray(gtfs["cfx_040m_03.gtf"].resize((q, half), Image.Resampling.BILINEAR), dtype=np.float32)
        c_arr = np.asarray(gtfs["cfx_040m_04.gtf"].resize((q, half), Image.Resampling.BILINEAR), dtype=np.float32)
        c_a = (c_arr[:, :, 3:4] / 255.0) * 0.70
        base_rgb = s_arr[:, :, :3] * (1.0 - c_a) + c_arr[:, :, :3] * c_a
        # Boost luminous violet contrast & bright rim
        vr = np.clip(base_rgb[:, :, 0] * 0.85 + 75.0 * swirl + 130.0 * rim, 0, 255)
        vg = np.clip(base_rgb[:, :, 1] * 0.65 + 22.0 * swirl + 95.0 * rim, 0, 255)
        vb = np.clip(base_rgb[:, :, 2] * 1.15 + 110.0 * swirl + 140.0 * rim, 0, 255)
    else:
        vr = np.clip(45 + 110 * swirl + 125 * rim, 0, 255)
        vg = np.clip(12 + 35 * swirl + 95 * rim, 0, 255)
        vb = np.clip(85 + 145 * swirl + 120 * rim, 0, 255)
    # Translucent center (~125) so incandescent inner core shines through, stronger glow at rim (~225)
    va = np.clip(120.0 + 105.0 * np.clip(rim + 0.35 * swirl, 0.0, 1.0), 110, 235)
    vortex_rgba = np.stack([vr, vg, vb, va], axis=-1).astype(np.uint8)
    atlas.paste(Image.fromarray(vortex_rgba, mode="RGBA"), (q, 0))

    # 2. Top-right (256..512, 0..256): Native Void Core aura swirl (cfx_040m_05.gtf, boosted glow + alpha)
    if "cfx_040m_05.gtf" in gtfs:
        a_arr = np.asarray(gtfs["cfx_040m_05.gtf"].resize((half, half), Image.Resampling.BILINEAR), dtype=np.float32)
        # Keep luminous violet veins transparent in dark gaps so rings read as energy, not solid plastic
        lum = (0.3 * a_arr[:, :, 0] + 0.2 * a_arr[:, :, 1] + 0.5 * a_arr[:, :, 2]) / 255.0
        a_out = np.zeros((half, half, 4), dtype=np.uint8)
        a_out[:, :, 0] = np.clip(a_arr[:, :, 0] * 1.15 + 35.0 * lum, 0, 255)
        a_out[:, :, 1] = np.clip(a_arr[:, :, 1] * 0.95 + 20.0 * lum, 0, 255)
        a_out[:, :, 2] = np.clip(a_arr[:, :, 2] * 1.20 + 40.0 * lum, 0, 255)
        a_out[:, :, 3] = np.clip(a_arr[:, :, 3] * (0.45 + 0.55 * lum), 0, 240)
        atlas.paste(Image.fromarray(a_out, mode="RGBA"), (half, 0))
    else:
        atlas.paste(Image.fromarray(vortex_rgba, mode="RGBA").resize((half, half)), (half, 0))

    # 3. Bottom half (0..512, 256..512): Spiraling translucent violet plasma + native cfx_078m_01 lightning arcs
    yy_b, xx_b = np.mgrid[0:half, 0:size].astype(np.float32)
    u_b = xx_b / float(size)
    v_b = yy_b / float(half)
    w = math.tau * u_b
    phase = 4.0 * w - 9.0 * v_b + 0.22 * np.sin(8.0 * v_b)
    f = 0.20 + 0.22 * np.cos(phase) + 0.30 * np.exp(9.0 * (np.cos(phase - 0.49) - 1.0))
    f += 0.14 * np.cos(7.0 * w + 13.0 * v_b) + 0.08 * np.sin(19.0 * w - 18.0 * v_b)
    f = (0.28 + f * 0.78) * (0.38 + 0.62 * np.minimum(1.0, v_b * 2.5)) + 0.14 * v_b
    palette = [(18, 4, 42), (56, 12, 102), (108, 24, 178), (176, 68, 244), (228, 134, 255), (255, 232, 255)]
    beam_rgb = np.stack([np.interp(np.clip(f, 0.0, 1.0), np.linspace(0, 1, len(ch)), ch) for ch in zip(*palette)], axis=2)
    beam_alpha = np.clip(165.0 + 75.0 * np.clip(f, 0.0, 1.0), 155, 240)

    if "cfx_078m_01.gtf" in gtfs:
        bolt_tile = gtfs["cfx_078m_01.gtf"].resize((half, half), Image.Resampling.BILINEAR)
        b_arr = np.asarray(bolt_tile, dtype=np.float32)
        b_tiled = np.concatenate([b_arr, b_arr], axis=1)
        b_a = b_tiled[:, :, 3:4] / 255.0
        beam_rgb = np.clip(beam_rgb + b_tiled[:, :, :3] * b_a * 1.15, 0, 255)
        beam_alpha = np.clip(beam_alpha + b_tiled[:, :, 3] * 0.55, 160, 255)

    beam_rgba = np.concatenate([beam_rgb, beam_alpha[:, :, None]], axis=-1).astype(np.uint8)
    atlas.paste(Image.fromarray(beam_rgba, mode="RGBA"), (0, half))
    return atlas


def build_spiral_beam_geometry() -> tuple[list, list]:
    """Build rigid multi-layer beam for effect01 along +Z axis (0 = Naga's open mouth, +760 = target):
    - Inner incandescent white-lavender beam core (R=5..24 u, mapped to bright core UV)
    - Outer spiraling fluted translucent violet plasma sheath (R=10..76 u, mapped to bottom half)
    - 3 helical electric-arc ribbons wrapping the beam (mapped to cfx_078m_01 bolts)
    """
    vertices: list[tuple[tuple[float, float, float], tuple[float, float, float], tuple[float, float]]] = []
    triangles: list[tuple[int, int, int]] = []

    beam_len = 760.0

    # 1. Inner incandescent white-lavender core cylinder-cone (high-luminance heart of the beam)
    c_rows, c_cols = 14, 16
    base_c = len(vertices)
    for i in range(c_rows + 1):
        t = i / c_rows
        r_c = 5.0 + 21.0 * (t ** 0.90)
        for j in range(c_cols + 1):
            a = math.tau * j / c_cols
            ca, sa = math.cos(a), math.sin(a)
            vertices.append(((r_c * ca, r_c * sa, beam_len * 0.96 * t), (ca, sa, 0.0), (0.125 + 0.06 * ca, 0.125 + 0.06 * sa)))
    st_c = c_cols + 1
    for i in range(c_rows):
        for j in range(c_cols):
            q = base_c + i * st_c + j
            b = q + st_c
            triangles.append((q, q + 1, b))
            triangles.append((q + 1, b + 1, b))

    # 2. Outer spiraling fluted translucent plasma sheath
    rows, cols = 32, 40
    base = len(vertices)
    for i in range(rows + 1):
        t = i / rows
        for j in range(cols + 1):
            u = j / cols
            a = math.tau * u
            phase = 4.0 * a - 9.0 * t + 0.22 * math.sin(8.0 * t)
            radius = (10.5 + 74.0 * (t ** 0.88)) * (1.0 + 0.095 * math.cos(phase) + 0.022 * math.sin(7.0 * a + 13.0 * t))
            n = unit((math.cos(a) + 0.33 * math.sin(phase) * math.sin(a),
                      math.sin(a) - 0.33 * math.sin(phase) * math.cos(a), -0.12))
            vertices.append(((radius * math.cos(a), radius * math.sin(a), beam_len * t), n, (0.015 + 0.97 * u, 0.51 + 0.47 * t)))
    st = cols + 1
    for i in range(rows):
        for j in range(cols):
            q = base + i * st + j
            b = q + st
            triangles.append((q, q + 1, b))
            triangles.append((q + 1, b + 1, b))

    # 3. Three helical electric-arc ribbons around the beam (sampled from bottom-half lightning atlas)
    arc_steps = 26
    for arc_idx in range(3):
        a_off = math.tau * arc_idx / 3.0
        base_a = len(vertices)
        for i in range(arc_steps + 1):
            t = i / arc_steps
            ang = a_off + t * 2.5 * math.tau
            r_mid = 14.0 + 92.0 * (t ** 0.88)
            w_rib = 5.5 + 9.5 * t
            ca, sa = math.cos(ang), math.sin(ang)
            n = (ca, sa, 0.0)
            for sgn, u_uv in ((-1.0, 0.05), (1.0, 0.45)):
                px = r_mid * ca - sa * (sgn * w_rib)
                py = r_mid * sa + ca * (sgn * w_rib)
                pz = beam_len * t
                vertices.append(((px, py, pz), n, (u_uv, 0.52 + 0.46 * t)))
        for i in range(arc_steps):
            q = base_a + i * 2
            triangles.append((q, q + 1, q + 2))
            triangles.append((q + 1, q + 3, q + 2))
            triangles.append((q, q + 2, q + 1))
            triangles.append((q + 1, q + 2, q + 3))

    return vertices, triangles


def build_rigid_pme(pme_template: bytes, node_index: int, mat_index: int,
                    vertices: list, triangles: list) -> bytes:
    """Build a native rigid PME record (fmt=0x207, stride=40) bound to node_index & mat_index."""
    if u32(pme_template, 4) != 0xFC or u32(pme_template, 0x40) != 0x207:
        raise ValueError("Expected rigid 0x207 PME template")
    stream = bytearray()
    for pos, n, uv in vertices:
        stream.extend(struct.pack(">4f", *pos, 1.0))
        axis = min(range(3), key=lambda i: abs(n[i]))
        tangent = unit(cross(n, tuple(float(i == axis) for i in range(3))))
        stream.extend(struct.pack(">4h2f4h",
                                  *(snorm(x) for x in (*n, n[2])),
                                  *uv,
                                  *(snorm(x) for x in (*tangent, 1.0))))
    indices = b"".join(struct.pack(">4H", a, c, b, STRIP_RESTART) for a, b, c in triangles)
    count = 4 * len(triangles) - 1
    total = len(stream) + len(indices)
    header = bytearray(pme_template[:0xFC])
    extent = total + 24
    fields = {
        0x30: node_index,
        0x34: 0,
        0x44: len(vertices),
        0x48: 0,
        0x4C: len(stream),
        0x50: count,
        0x54: len(stream),
        0x58: len(indices),
        0x5C: 1,
        0x60: total,
        0x64: 24,
        0x68: 0,
        0x6C: extent,
        0xB4: extent,
        0xCC: extent + 4,
    }
    for off, value in fields.items():
        struct.pack_into(">I", header, off, value)
    low = tuple(min(p[0][i] for p in vertices) for i in range(3))
    high = tuple(max(p[0][i] for p in vertices) for i in range(3))
    center = tuple((a + b) * 0.5 for a, b in zip(low, high))
    radius = max(length(sub(p[0], center)) for p in vertices)
    struct.pack_into(">3f", header, 0x90, *low)
    struct.pack_into(">3f", header, 0xA0, *high)
    struct.pack_into(">6f", header, 0xDC, *center, radius, radius, radius)
    descriptor = struct.pack(">6I", mat_index, 0, count, 1, 0, len(vertices) - 1)
    return bytes(header) + bytes(stream) + indices + descriptor + struct.pack(">I", node_index)


def build_gtf_dxt5(img: Image.Image) -> bytes:
    """Build a 0x80-header PS3 GTF (fmt=0x88 DXT5, 1 mip) from a 512x512 RGBA PIL Image."""
    w, h = img.size
    pix = encode_dxt5_rgba(img)
    hdr = bytearray(0x80)
    struct.pack_into(">I", hdr, 0x00, 0x01040000)
    struct.pack_into(">I", hdr, 0x04, len(pix))
    struct.pack_into(">I", hdr, 0x08, 1)
    struct.pack_into(">I", hdr, 0x0C, 0)
    struct.pack_into(">I", hdr, 0x10, 0x80)
    struct.pack_into(">I", hdr, 0x14, len(pix))
    hdr[0x18] = 0x88
    hdr[0x19] = 1
    hdr[0x1A] = 2
    hdr[0x1B] = 0
    struct.pack_into(">I", hdr, 0x1C, 0x0000AAE4)
    struct.pack_into(">HH", hdr, 0x20, w, h)
    struct.pack_into(">HH", hdr, 0x24, 1, 0)
    struct.pack_into(">I", hdr, 0x28, 0)
    return bytes(hdr) + pix


def append_par_texture(par: bytes, tex_name: str, gtf_blob: bytes, rename_naga_da: bool = True) -> bytes:
    """Append a GTF entry to a PAR\\x02 archive preserving strict 16-byte name-table alignment:
    name_base = (16 + 4*count + 15) & ~15, followed by count * 32-byte null-padded ASCII names.
    """
    if not par.startswith(b"PAR\x02"):
        raise ValueError("Expected PAR\\x02 archive")
    ver, count, flags = struct.unpack_from(">3I", par, 4)
    old_offs = list(struct.unpack_from(f">{count}I", par, 16))
    old_name_base = (16 + 4 * count + 15) & ~15
    old_names = []
    for i in range(count):
        nm = par[old_name_base + 32 * i : old_name_base + 32 * (i + 1)].split(b"\x00", 1)[0]
        if rename_naga_da and nm.startswith(b"66_Naga") and nm.endswith(b"_FI.gtf"):
            nm = nm.replace(b"_FI.gtf", b"_DA.gtf")
        old_names.append(nm.ljust(32, b"\x00"))

    old_blobs = [
        par[old_offs[i] : (old_offs[i + 1] if i + 1 < count else len(par))]
        for i in range(count)
    ]

    new_name_bytes = tex_name.encode("ascii")
    if len(new_name_bytes) > 31:
        raise ValueError(f"PAR texture name too long (>31 chars): {tex_name}")
    all_names = old_names + [new_name_bytes.ljust(32, b"\x00")]
    all_blobs = old_blobs + [gtf_blob]
    new_count = count + 1

    new_name_base = (16 + 4 * new_count + 15) & ~15
    header_len = new_name_base + 32 * new_count
    header_len = (header_len + 15) & ~15
    out = bytearray(header_len)
    out[0:4] = b"PAR\x02"
    struct.pack_into(">3I", out, 4, ver, new_count, flags)
    for i, rec in enumerate(all_names):
        pos = new_name_base + 32 * i
        out[pos : pos + 32] = rec

    for i, blob in enumerate(all_blobs):
        while len(out) % 16:
            out.append(0)
        struct.pack_into(">I", out, 16 + 4 * i, len(out))
        out.extend(blob)
    while len(out) % 16:
        out.append(0)
    return bytes(out)


def inject_naga_attack_vfx(u2_raw: bytes, p2_raw: bytes, vfs_root: Path | None = None,
                           preview_png: Path | None = None) -> bytes:
    """Inject native Void Core (cfx_040) on effect00 and spiraling beam + lightning (cfx_078m)
    on effect01 into uncompressed 66_Naga_FI_U_2.bin (u2_raw)."""
    p2_o, p2_n = slots(p2_raw)[0]
    p2_pmd = p2_raw[p2_o : p2_o + p2_n]
    rigid_pme_template = None
    for _, magic, recs, _ in pmd_sections(p2_pmd):
        if magic == b"PME\x01" and recs:
            rigid_pme_template = recs[0]
            break
    if rigid_pme_template is None:
        raise ValueError("Sphere PMD lacked a rigid PME template")

    if vfs_root is None:
        vfs_root = Path(__file__).resolve().parents[1] / "game"
    pack_dec = load_mev000_effect_pack(vfs_root)

    vfx_img = generate_vfx_atlas_image(pack_dec, size=512)
    if preview_png is not None:
        preview_png.parent.mkdir(parents=True, exist_ok=True)
        vfx_img.save(preview_png)
    vfx_gtf = build_gtf_dxt5(vfx_img)

    # 1. Append tex[5] to Slot 8 PAR with strict 16-byte name-table alignment + _DA texture naming
    u2_slots = slots(u2_raw)
    par_o, par_n = u2_slots[8]
    new_par = append_par_texture(u2_raw[par_o : par_o + par_n], VFX_TEX_NAME, vfx_gtf, rename_naga_da=True)

    # 2. Rebuild Slot 6 Naga_U_Mesh PMD with PTE[5], PMA[5], PME[2] (effect00), PME[3] (effect01)
    pmd_o, pmd_n = u2_slots[6]
    pmd = u2_raw[pmd_o : pmd_o + pmd_n]
    orb_verts, orb_tris = build_void_core_geometry_from_pack(pack_dec, orb_scale=12.0, aura_scale=7.5)
    beam_verts, beam_tris = build_spiral_beam_geometry()

    out_pmd = bytearray(pmd[: u32(pmd, 8)])
    for p, magic, recs, end in pmd_sections(pmd):
        if magic == b"PME\x01":
            pme_orb = build_rigid_pme(rigid_pme_template, EFFECT00_NODE, 5, orb_verts, orb_tris)
            pme_beam = build_rigid_pme(rigid_pme_template, EFFECT01_NODE, 5, beam_verts, beam_tris)
            out_pmd.extend(encode_table(pmd[p : p + 32], list(recs) + [pme_orb, pme_beam]))
        elif magic == b"PMA\x01":
            mat = bytearray(recs[1])
            mat[12:44] = b"_Naga_VFX".ljust(32, b"\x00")
            # Match native cfx_040 luminous VFX material parameters (full emissive + rim glow, zero toon/outline)
            for off in (0x74, 0x78, 0x7C, 0x80, 0x84, 0x88, 0x8C, 0x90,
                        0xA4, 0xA8, 0xAC, 0xE0, 0xE4, 0xE8):
                struct.pack_into(">f", mat, off, 1.0)
            struct.pack_into(">f", mat, 0xB4, 70.0)        # specular power (cfx_040)
            struct.pack_into(">I", mat, 0xBC, 5)           # diffuse PTE[5]
            struct.pack_into(">f", mat, 0xEC, 2.0)         # glow scale (cfx_040)
            for off in (0xF0, 0xF4, 0xF8, 0xFC):
                struct.pack_into(">I", mat, off, 0)        # disable toon/outline ramp params
            struct.pack_into(">I", mat, 0x100, 0xFFFFFFFF) # self-lit / no toon ramp
            out_pmd.extend(encode_table(pmd[p : p + 32], list(recs) + [bytes(mat)]))
        elif magic == b"PTE\x01":
            pte = bytearray(recs[2])
            pte[12:44] = b"naga_vfx_tex".ljust(32, b"\x00")
            old_stem = b"66_Naga_U_02"
            pos_stem = pte.find(old_stem)
            if pos_stem < 0:
                raise ValueError("Could not locate texture stem in PTE[2]")
            new_stem = VFX_PTE_STEM.encode("ascii").ljust(len(old_stem), b"\x00")
            pte[pos_stem : pos_stem + len(old_stem)] = new_stem
            out_pmd.extend(encode_table(pmd[p : p + 32], list(recs) + [bytes(pte)]))
        else:
            out_pmd.extend(pmd[p:end])
    while len(out_pmd) % 16:
        out_pmd.append(0)

    return rewrite_slots(u2_raw, {6: bytes(out_pmd), 8: new_par}, 128)


def _hide_vfx_in_clip(clip: bytes) -> bytes:
    """Scale effect00 and effect01 to 0.0001 across the entire clip so 3D VFX are invisible."""
    from white_naga_cinematics import channels, rebuild_clip, sample_count

    _, recs = channels(clip)
    n = sample_count(clip)
    motion = {}
    for node in ("effect00", "effect01"):
        for axis in "XYZ":
            key = f"{node}_scale{axis}"
            if key in recs:
                motion[key] = [0.0001] * n
    return rebuild_clip(clip, motion) if motion else clip


def _head_local_to_world(R_head, p_head, local_xyz: tuple[float, float, float]) -> tuple[float, float, float]:
    lx, ly, lz = local_xyz
    return (
        p_head[0] + R_head[0][0] * lx + R_head[0][1] * ly + R_head[0][2] * lz,
        p_head[1] + R_head[1][0] * lx + R_head[1][1] * ly + R_head[1][2] * lz,
        p_head[2] + R_head[2][0] * lx + R_head[2][1] * ly + R_head[2][2] * lz,
    )


def _author_attack_beam_clip(clip: bytes, nodes: list) -> bytes:
    """Drive effect00 (Void Core charge) and effect01 (spiraling purple beam) anchored directly
    in Bip01_Head local space and synchronized with Naga's real head/jaw motion in slot 6."""
    from white_naga_cinematics import (
        AXES,
        FPS,
        channels,
        decode,
        near,
        rebuild_clip,
        sample_count,
        smooth,
        window,
        world_positions,
    )

    _, recs = channels(clip)
    curves = {name: decode(clip, rec) for name, rec in recs.items()}
    indices = {node.name: i for i, node in enumerate(nodes)}
    head_idx = indices["Bip01_Head"]
    start, end = window(clip)
    n = sample_count(clip)

    drives: dict[str, list[float]] = {}
    for node_name in ("effect00", "effect01"):
        for attr in ("translate", "rotate", "scale"):
            for axis in AXES:
                key = f"{node_name}_{attr}{axis}"
                if key in recs:
                    drives[key] = []
    for tail_bone in ("Bip01_Tail6", "Bip01_Tail7"):
        for axis in ("Y", "Z"):
            key = f"{tail_bone}_rotate{axis}"
            if key in recs:
                drives[key] = []

    for i in range(n):
        time = end if i == n - 1 else start + i / FPS
        t = i / max(1, n - 1)

        transforms = []
        for node in nodes:
            p = tuple(curves[k].at(time) if (k := f"{node.name}_translate{a}") in curves else v
                      for a, v in zip(AXES, node.position))
            r = tuple(curves[k].at(time) if (k := f"{node.name}_rotate{a}") in curves else v
                      for a, v in zip(AXES, node.rotation))
            sc = tuple(curves[k].at(time) if (k := f"{node.name}_scale{a}") in curves else v
                       for a, v in zip(AXES, node.scale))
            transforms.append((p, r, sc))
        world = world_positions(nodes, transforms)
        R_head, p_head = world[head_idx]
        # +X axis of Bip01_Head points forward out of the snout
        head_fwd = unit((R_head[0][0], R_head[1][0], R_head[2][0]))

        # 1. Void Core charge (effect00): visible t=1.10..2.95s, anchored at p_head + R_head @ (28, 8.5, 0)
        orb_pos = _head_local_to_world(R_head, p_head, ORB_HEAD_LOCAL)
        if CHARGE_START <= time <= CHARGE_END:
            grow = smooth(CHARGE_START, 1.65, time)
            snap_off = 1.0 - smooth(2.85, CHARGE_END, time)
            orb_env = grow * snap_off
            orb_scale = max(0.0001, orb_env * (1.05 + 0.08 * math.sin(time * 22.0) + 0.12 * smooth(2.0, 2.80, time)))
        else:
            orb_scale = 0.0001
        orb_t = max(0.0, time - CHARGE_START)
        orb_rot = (0.55 * orb_t, 2.40 * orb_t, 3.80 * orb_t)

        # 2. Beam (effect01): strictly zero while head looks up (t < 2.95s), fires t=2.95..3.98s
        beam_pos = _head_local_to_world(R_head, p_head, BEAM_HEAD_LOCAL)
        # Aim from the real open mouth toward the arena target, blending in head_fwd so it stays collinear with the jaws.
        to_target = unit((0.0 - beam_pos[0], 45.0 - beam_pos[1], 420.0 - beam_pos[2]))
        # Clamp head_fwd.y <= -0.15 so the opening frame at t=2.95s never points upward into the sky.
        aim_head = unit((head_fwd[0], min(head_fwd[1], -0.15), max(head_fwd[2], 0.35)))
        beam_dir = unit((
            0.35 * aim_head[0] + 0.65 * to_target[0],
            0.35 * aim_head[1] + 0.65 * to_target[1],
            0.35 * aim_head[2] + 0.65 * to_target[2],
        ))
        horiz = max(1e-4, math.hypot(beam_dir[0], beam_dir[2]))
        # Keep rotateZ = 0 under Rz*Ry*Rx so pitched +Z shaft never sweeps sideways on subframes.
        pitch_x = -math.atan2(beam_dir[1], horiz)
        yaw_y = math.atan2(beam_dir[0], beam_dir[2])
        beam_rot = (pitch_x, yaw_y, 0.0)

        if BEAM_START <= time <= BEAM_END:
            fire_in = smooth(BEAM_START, 3.08, time)
            fire_out = 1.0 - smooth(BEAM_FADE, BEAM_END, time)
            beam_env = fire_in * fire_out
            throb = 1.0 + 0.08 * math.sin(time * 32.0)
            width = max(0.0001, beam_env * (0.45 + 0.65 * beam_env) * throb)
            # Reach ground cleanly along pitched ray
            reach = max(0.05, min(1.30, (beam_pos[1] + 60.0) / max(120.0, 760.0 * abs(beam_dir[1]))))
            length_sc = max(0.0001, reach * smooth(BEAM_START, 3.15, time) * fire_out)
            beam_sc = (width, width, length_sc)
        else:
            beam_sc = (0.0001, 0.0001, 0.0001)

        def push(node_name: str, pos, rot, sc):
            for attr, vals in (("translate", pos), ("rotate", rot), ("scale", sc)):
                for axis, val in zip(AXES, vals):
                    key = f"{node_name}_{attr}{axis}"
                    if key in drives:
                        if attr == "rotate" and drives[key]:
                            val = near(val, drives[key][-1])
                        drives[key].append(float(val))

        push("effect00", orb_pos, orb_rot, (orb_scale, orb_scale, orb_scale))
        push("effect01", beam_pos, beam_rot, beam_sc)

        for idx_t, tail_bone in enumerate(("Bip01_Tail6", "Bip01_Tail7")):
            for axis, amp, phase in (("Y", 0.14, idx_t * 0.7), ("Z", 0.10, idx_t * 0.5)):
                key = f"{tail_bone}_rotate{axis}"
                if key in drives:
                    base_val = curves[key].at(time)
                    val = base_val + amp * math.sin(math.tau * 2.0 * t - phase)
                    if drives[key]:
                        val = near(val, drives[key][-1])
                    drives[key].append(float(val))

    return rebuild_clip(clip, drives)


def apply_naga_attack_vfx_u1(u1_raw: bytes, u2_raw: bytes) -> bytes:
    """Update U_1 (815.bin) so slot 6 (and aliased attack slots 2..9) drives the Void Core
    charge + mouth-anchored purple beam, while hiding effect00/01 on all other slots."""
    from white_naga_cinematics import read_rig, read_slots

    nodes = read_rig(u2_raw)
    base, table = read_slots(u1_raw)
    data = bytearray(u1_raw[base : base + min(off for off, _ in table)])
    mapping = {}
    attack_slots = {2, 3, 4, 5, 6, 7, 8, 9}
    # Author the Void Core + beam clip from slot 6 (the 4.0s ranged attack clip),
    # not slot 2 (2.87s), so CHARGE_END=2.95s and BEAM_START..BEAM_END=2.95..3.98s fit.
    slot6_off, slot6_len = table[6]
    authored_beam = _author_attack_beam_clip(u1_raw[base + slot6_off : base + slot6_off + slot6_len], nodes)
    for slot, (offset, length) in enumerate(table):
        old = u1_raw[base + offset : base + offset + length]
        if slot in attack_slots:
            clip = authored_beam
            key = ("attack_beam",)
        else:
            clip = _hide_vfx_in_clip(old)
            key = ("hidden", offset, length)
        if key not in mapping:
            mapping[key] = (len(data), len(clip))
            data.extend(clip)
        struct.pack_into(">II", data, 4 + 8 * slot, *mapping[key])
    header = bytearray(u1_raw[:base])
    struct.pack_into(">II", header, 0x24, base, len(data))
    return bytes(header + data)
