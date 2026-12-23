"""Build native PAR color banks for the retargeted female player textures."""

import argparse
from functools import lru_cache
import hashlib
import json
import struct
from pathlib import Path

import numpy as np

from audit_female_mc import resources
from build_button_prompts import decode_rsx_level0
from build_naga_assets import (decompress_segs, parse_d00_bin, read_d00_entry,
                               recolor_dxt1_inplace, recolor_dxt35_inplace)
from build_female_mc_assets import DONORS, record_name, u32


def par_textures(par):
    if not par.startswith(b"PAR\x02"):
        raise ValueError("Expected PAR texture container")
    count = u32(par, 8)
    name_base = (16 + 4*count + 15) & ~15
    offsets = [u32(par, 16+4*i) for i in range(count)] + [len(par)]
    if offsets != sorted(offsets) or offsets[0] < name_base + 32*count:
        raise ValueError("Unexpected PAR texture offsets")
    return {record_name(par, name_base+32*i).lower(): par[offsets[i]:offsets[i+1]]
            for i in range(count)}


def build_par(template, textures):
    names = list(textures)
    name_base = (16 + 4*len(names) + 15) & ~15
    result = bytearray(template[:16])
    struct.pack_into(">I", result, 8, len(names))
    result.extend(b"\0" * (name_base + 32*len(names) - len(result)))
    for i, name in enumerate(names):
        encoded = name.encode("ascii")
        if len(encoded) >= 32:
            raise ValueError(f"PAR texture name too long: {name}")
        result[name_base+32*i:name_base+32*(i+1)] = encoded.ljust(32, b"\0")
        result.extend(b"\0" * (-len(result) % 16))
        struct.pack_into(">I", result, 16 + i*4, len(result))
        result.extend(textures[name])
    if list(par_textures(result)) != names:
        raise ValueError("Failed PAR roundtrip")
    return bytes(result)


def gtf_info(gtf):
    if gtf[:4] != b"\x01\x04\x00\x00" or u32(gtf, 8) != 1:
        raise ValueError("Expected single texture GTF")
    offset, size = struct.unpack_from(">II", gtf, 16)
    fmt, levels = gtf[24:26]
    width, height = struct.unpack_from(">HH", gtf, 32)
    block = {0x86: 8, 0x87: 16, 0x88: 16}.get(fmt)
    if block is None or not width or not height or not levels or offset + size > len(gtf):
        raise ValueError("Unsupported GTF layout")
    expected = sum(max(1, ((width >> level) + 3)//4) * max(1, ((height >> level) + 3)//4) * block
                   for level in range(levels))
    if expected != size:
        raise ValueError(f"GTF mip payload {size} != {expected}")
    return offset, size, fmt, levels, width, height, block


def rgba(gtf):
    offset, _, fmt, _, width, height, block = gtf_info(gtf)
    length = ((width+3)//4) * ((height+3)//4) * block
    return np.asarray(decode_rsx_level0(gtf[offset:offset+length], width, height, fmt))


def _dxt5_alpha(block):
    a0, a1 = block[0], block[1]
    bits = int.from_bytes(block[2:8], "little")
    if a0 > a1:
        table = [a0, a1] + [((7 - i) * a0 + i * a1) // 7 for i in range(1, 7)]
    else:
        table = [a0, a1] + [((5 - i) * a0 + i * a1) // 5 for i in range(1, 5)] + [0, 255]
    return [table[(bits >> (3 * pixel)) & 7] for pixel in range(16)]


def _to_dxt3_block(src, fmt):
    color = src if fmt == 0x86 else src[8:16]
    if fmt == 0x86:
        return bytes([0xFF] * 8) + color
    if fmt == 0x88:
        values = [max(0, min(15, round(v * 15 / 255))) for v in _dxt5_alpha(src)]
        packed = bytearray(8)
        for i in range(8):
            packed[i] = (values[2 * i] & 15) | ((values[2 * i + 1] & 15) << 4)
        return bytes(packed) + color
    raise ValueError("Unsupported source texture format")


def _to_dxt5_block(src, fmt):
    if fmt == 0x86:
        return bytes([255, 255]) + bytes(6) + src
    if fmt == 0x87:
        nibbles = []
        for i in range(8):
            nibbles.extend((src[i] & 15, src[i] >> 4))
        return bytes([255, 255]) + bytes(6) + src[8:16]
    raise ValueError("Unsupported source texture format")


def convert_gtf_format(gtf, target):
    if gtf[:4] != b"\x01\x04\x00\x00":
        raise ValueError("Expected single texture GTF")
    offset, _, fmt, levels, width, height, _ = gtf_info(gtf)
    if fmt == target:
        return gtf
    block = 8 if fmt == 0x86 else 16
    payload = bytearray()
    cursor = offset
    for level in range(levels):
        lw = max(1, width >> level)
        lh = max(1, height >> level)
        bw = (lw + 3) // 4
        bh = (lh + 3) // 4
        for _ in range(bw * bh):
            src = gtf[cursor:cursor + block]
            cursor += block
            if target == 0x87:
                payload.extend(_to_dxt3_block(src, fmt))
            elif target == 0x88:
                payload.extend(_to_dxt5_block(src, fmt))
            else:
                raise ValueError(f"Unsupported target texture format 0x{target:02x}")
    if cursor != offset + gtf_info(gtf)[1]:
        raise ValueError("Source mip layout disagrees with GTF header")
    result = bytearray(gtf[:offset])
    result[0x18] = target
    struct.pack_into(">I", result, 0x14, len(payload))
    result.extend(payload)
    if gtf_info(result)[2] != target:
        raise ValueError("GTF format conversion failed")
    return bytes(result)


def _modify_gtf_pixels(gtf, transform):
    """Apply a per-level RGBA transform while preserving the GTF block layout."""
    from PIL import Image
    from build_naga_assets import encode_dxt5_rgba

    offset, size, fmt, levels, width, height, block = gtf_info(gtf)
    if fmt not in (0x86, 0x87, 0x88):
        raise ValueError(f"Unsupported lip texture format {fmt:#x}")
    payload = bytearray()
    cursor = offset
    for level in range(levels):
        lw, lh = max(1, width >> level), max(1, height >> level)
        bw, bh = (lw + 3)//4, (lh + 3)//4
        level_size = bw*bh*block
        raw = gtf[cursor:cursor + level_size]
        cursor += level_size
        pixels = np.asarray(decode_rsx_level0(raw, lw, lh, fmt)).copy()
        pixels = transform(pixels)
        h4, w4 = ((lh + 3)//4)*4, ((lw + 3)//4)*4
        padded = np.pad(pixels, ((0, h4 - lh), (0, w4 - lw), (0, 0)), mode="edge")
        encoded = encode_dxt5_rgba(Image.fromarray(padded.astype(np.uint8), "RGBA"))
        if fmt == 0x88:
            payload.extend(encoded)
            continue
        for index in range(bw*bh):
            src = raw[index*block:(index + 1)*block]
            color = encoded[index*16 + 8:index*16 + 16]
            if fmt == 0x86:
                payload.extend(color)
            else:
                payload.extend(src[:8] + color)
    if cursor != offset + size or len(payload) != size:
        raise ValueError("Lip tint changed native GTF size")
    result = bytearray(gtf)
    result[offset:offset + size] = payload
    if gtf_info(result) != gtf_info(gtf):
        raise ValueError("Lip tint changed native GTF layout")
    return bytes(result)


def opaque_brow(gtf, color):
    """Keep the authored stroke and use the selected MC swatch in every cell."""
    red, green, blue = color
    rgb565 = (round(red*31/255) << 11) | (round(green*63/255) << 5) | round(blue*31/255)
    offset, size, fmt, levels, width, height, _ = gtf_info(gtf)
    if fmt != 0x88:
        raise ValueError(f"Unexpected eyebrow format {fmt:#x}")
    result = bytearray(gtf)
    cursor = offset
    for level in range(levels):
        w, h = max(1, width >> level), max(1, height >> level)
        bw, bh = (w+3)//4, (h+3)//4
        end = cursor + 16*bw*bh
        alpha = np.asarray(decode_rsx_level0(gtf[cursor:end], w, h, fmt))[:, :, 3]
        # Preserve the narrow tip as coverage falls in the smaller mips.
        mask = alpha >= max(2, 52 >> level)
        mask = np.pad(mask, ((0, bh*4-h), (0, bw*4-w)), mode="edge")
        blocks = mask.reshape(bh, 4, bw, 4).transpose(0, 2, 1, 3).reshape(-1, 16)
        # BC3 endpoints 255 and 0. Selector 0 is ink and 1 is background.
        selectors = (~blocks).astype(np.uint64) @ (1 << (3*np.arange(16, dtype=np.uint64)))
        raw = np.frombuffer(result, dtype=np.uint8, count=end-cursor, offset=cursor).reshape(-1, 16)
        # Some donors bake black RGB into the neutral-expression cell.
        # Extend the tint through transparent texels to avoid filtering halos.
        raw[:, 8:] = np.frombuffer(struct.pack("<HHI", rgb565, rgb565, 0), dtype=np.uint8)
        raw[:, :2] = [255, 0]
        raw[:, 2:8] = selectors.astype("<u8").view(np.uint8).reshape(-1, 8)[:, :6]
        cursor = end
    if cursor != offset+size:
        raise ValueError("Invalid eyebrow mip chain")
    return bytes(result)


def eye_variant(gtf, option, iris=False):
    """Remap the iris or each expression cell, including its eyelid alpha."""
    if option == 0:
        return gtf

    def reshape(a):
        h, w = a.shape[:2]
        width, height = (w, h) if iris else (w//4, h//2)
        if min(width, height) < 4:
            return a
        y, x = np.indices((h, w))
        u = (x % width + .5)/width - .5
        v = (y % height + .5)/height - .55
        if iris:
            sx, sy, tilt = [(1, 1, 0), (.82, .91, 0), (.94, .86, 0), (1.09, 1.04, 0)][option]
        else:
            sx, sy, tilt = [(1, 1, 0), (1.01, .70, -.29), (.91, .85, .26), (.87, 1.04, -.05)][option]
        ix = np.clip(((.5 + u/sx)*width).astype(int), 0, width-1)
        iy = np.clip(((.55 + (v-tilt*u)/sy)*height).astype(int), 0, height-1)
        return a[y-y%height+iy, x-x%width+ix]

    return _modify_gtf_pixels(gtf, reshape)


def lipstick(gtf, strong):
    """Trace both lips around the mouth line in each of the 16 speech cells."""
    def paint(a):
        h, w = a.shape[:2]
        if h < 64:
            return a
        result = a.copy()
        for tile in np.vsplit(result, 4):
            for cell in np.hsplit(tile, 4):
                rgb = cell[:, :, :3]
                luma = rgb @ [.299, .587, .114]
                ink = luma < min(107., np.median(luma)*.60)
                cols = np.where(ink.any(axis=0))[0]
                if len(cols) < 5:
                    continue
                top = ink.argmax(axis=0)[cols]
                bottom = len(cell)-1-ink[::-1].argmax(axis=0)[cols]
                t = np.linspace(-1., 1., len(cols))
                profile = np.maximum(0., 1.-t*t)
                size = (5 if strong else 2.8)*profile
                y = np.arange(len(cell))[:, None]
                upper = (y >= top-size*(1.-.4*np.exp(-80*t*t))) & (y <= top)
                lower = (y <= bottom+1.24*size) & (y >= bottom)
                color = np.where(upper[:, :, None], [164, 19, 44], [217, 39, 61])
                if not strong:
                    color = color*.64+np.array([245, 162, 152])*.36
                rgb[:, cols] = np.where((upper | lower)[:, :, None], color, rgb[:, cols])
        return result

    return _modify_gtf_pixels(gtf, paint)


def swatch(gtf, kind):
    pixels = rgba(gtf).reshape(-1, 4)
    pixels = pixels[pixels[:, 3] > 180, :3].astype(np.int32)
    if not len(pixels):
        raise ValueError("No opaque color samples")
    if kind == "eye":
        # Iris pixels are chromatic. This excludes sclera, black pupil and
        # the white specular highlight in the canonical eye atlas.
        saturation = pixels.max(axis=1) - pixels.min(axis=1)
        good = (saturation > 18) & (pixels.max(axis=1) > 28)
        if good.any():
            pixels = pixels[good]
    elif kind == "wear":
        chroma = pixels.max(axis=1) - pixels.min(axis=1)
        good = (chroma > 24) & (pixels.max(axis=1) > 40)
        if good.any():
            pixels = pixels[good]
    elif kind == "skin":
        good = ((pixels[:, 0] >= pixels[:, 1]) & (pixels[:, 1] >= pixels[:, 2])
                & (pixels[:, 0] > 50) & (pixels[:, 0]-pixels[:, 2] > 12))
        if good.any():
            pixels = pixels[good]
    else:
        good = (pixels.max(axis=1) > 22) & (pixels.min(axis=1) < 245)
        if good.any():
            pixels = pixels[good]
    # Dominant quantized color, stable against sparse details and antialiasing.
    quantized = ((pixels[:, 0]//8) << 10) | ((pixels[:, 1]//8) << 5) | (pixels[:, 2]//8)
    key = np.bincount(quantized, minlength=32768).argmax()
    return tuple(map(int, np.rint(np.median(pixels[quantized == key], axis=0))))


def varying_swatches(gtfs):
    """Read the region that actually changes between the original options."""
    images = np.stack([rgba(gtf) for gtf in gtfs]).astype(np.float32)
    rgb = images[..., :3]
    mask = (np.ptp(rgb, axis=0).max(axis=2) > 30) & (images[..., 3].min(axis=0) > 180)
    if not mask.any():
        raise ValueError("Original color alternatives have no visible difference")
    return [tuple(map(int, np.rint(np.median(image[mask], axis=0)))) for image in rgb]


@lru_cache(maxsize=160)
def color_lookup(source, target, mode):
    values = np.arange(65536, dtype=np.uint16)
    rgb = np.stack(((values >> 11)*255./31., ((values >> 5)&63)*255./63.,
                    (values&31)*255./31.), axis=1)
    src = np.asarray(source, dtype=np.float64)
    dst = np.asarray(target, dtype=np.float64)
    lum = rgb @ np.array([.299, .587, .114])
    ref = float(src @ np.array([.299, .587, .114]))
    if mode == "skin":
        # Retain the donor's UV painting and relative shadow/line colors.
        influence = np.clip(lum / max(35., ref*.65), 0., 1.)
        influence *= np.clip((rgb[:, 0]-rgb[:, 2]+10)/35, 0., 1.)
        mapped = rgb + (dst-src) * influence[:, None]
    else:
        # Match the reference hue of this selector and preserve tonal detail.
        # Dark lines approach black, bright highlights approach white.
        dark = lum / max(ref, 1.)
        bright = (lum-ref) / max(255-ref, 1.)
        mapped = np.where((lum <= ref)[:, None], dst * dark[:, None],
                          dst + (255-dst)*bright[:, None])
        if mode == "eye":
            chroma = rgb.max(axis=1)-rgb.min(axis=1)
            influence = np.clip((chroma-10)/30, 0, 1) * np.clip((lum-12)/30, 0, 1)
            mapped = rgb + (mapped-rgb)*influence[:, None]
        elif mode == "wear":
            # Neutral gloves, boots and white fabric also carry color.
            # Preserve ink and specular highlights at the tonal extremes.
            influence = np.clip((lum-8)/30, 0, 1)
            mid = np.clip(.48 + .52*lum/max(ref, 90.), .42, 1.06)
            mapped = dst*mid[:, None]
            highlights = np.clip((lum-212)/155, 0, .24)
            mapped += (255-mapped)*highlights[:, None]
            mapped = rgb + (mapped-rgb)*influence[:, None]
    mapped = np.clip(mapped, 0, 255)
    return (((np.rint(mapped[:, 0]*31/255).astype(np.uint16)) << 11)
            | (np.rint(mapped[:, 1]*63/255).astype(np.uint16) << 5)
            | np.rint(mapped[:, 2]*31/255).astype(np.uint16)).tolist()


def tint(gtf, reference, color, mode):
    offset, length, fmt, *_ = gtf_info(gtf)
    result = bytearray(gtf)
    pixels = bytearray(gtf[offset:offset+length])
    lookup = color_lookup(reference, color, mode)
    if fmt == 0x86:
        recolor_dxt1_inplace(pixels, lookup.__getitem__)
        # Three-color BC1 transparency is represented by endpoint ordering
        # and selector 3. Keep that mask exactly even if endpoints collapse.
        before = np.frombuffer(gtf[offset:offset+length], dtype="<u2").reshape(-1, 4)
        after = np.frombuffer(pixels, dtype="<u2").reshape(-1, 4)
        if not np.array_equal(before[:, 0] > before[:, 1], after[:, 0] > after[:, 1]):
            raise ValueError("BC1 tint changed alpha mode")
    else:
        recolor_dxt35_inplace(pixels, lookup.__getitem__)
        if not np.array_equal(np.frombuffer(pixels, dtype=np.uint8).reshape(-1, 16)[:, :8],
                              np.frombuffer(gtf[offset:offset+length], dtype=np.uint8).reshape(-1, 16)[:, :8]):
            raise ValueError("Tint changed donor alpha blocks")
    result[offset:offset+length] = pixels
    if gtf_info(result) != gtf_info(gtf):
        raise ValueError("Tint changed native GTF layout")
    return bytes(result)


def make_variants(gtf, reference, colors, mode, prefix):
    return {f"{prefix}{i:02}.gtf": tint(gtf, reference, color, mode)
            for i, color in enumerate(colors)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--usrdir", type=Path, default=Path("game/PS3_GAME/USRDIR"))
    parser.add_argument("--out", type=Path, default=Path("mods/female-mc/work"))
    parser.add_argument("--actors", nargs="+", choices=[actor for actor, _ in DONORS],
                        default=[actor for actor, _ in DONORS])
    args = parser.parse_args()
    entries = parse_d00_bin(args.usrdir / "D00.BIN")
    arc = args.usrdir / "D00.ARC"

    def load_par(index, last=False):
        data = decompress_segs(read_d00_entry(arc, entries, index))
        pars = [raw for _, raw in resources(data) if raw.startswith(b"PAR\x02")]
        return pars[-1 if last else 0]

    mc_skin = par_textures(load_par(2577, last=True))
    mc_hair = par_textures(load_par(2770))
    mc_eye = par_textures(load_par(2578))
    mc_shoes = par_textures(load_par(2764))
    skin_colors = [swatch(mc_skin[f"skin_color{i:02}.gtf"], "skin") for i in range(5)]
    hair_colors = [swatch(mc_hair[f"hair_color{i:02}.gtf"], "hair") for i in range(6)]
    eyebrow_colors = [swatch(mc_hair[f"eyebrow_color{i:02}.gtf"], "hair") for i in range(6)]
    eye_colors = [swatch(mc_eye[f"eye_color{i:02}.gtf"], "eye") for i in range(6)]
    shoe_colors = varying_swatches([mc_shoes[f"shoes_color{i:02}.gtf"] for i in range(6)])
    cloth_colors = {}
    for prefix, base in (("top_color", 2599), ("top_e_color", 2635),
                         ("bottom_color", 2677), ("bottom_e_color", 2713)):
        cloth_colors[prefix] = varying_swatches([next(iter(par_textures(load_par(base+i)).values()))
                                               for i in range(6)])

    for actor, index in DONORS:
        if actor not in args.actors:
            continue
        par = load_par(index)
        textures = par_textures(par)

        def texture(suffix):
            matches = [(name, data) for name, data in textures.items() if name.endswith(f"_{suffix}.gtf")]
            if len(matches) != 1:
                raise ValueError(f"Expected one {actor} {suffix} texture")
            return matches[0]

        skin_name, skin = texture("skin")
        skin_reference = swatch(skin, "skin")
        colors = args.out / actor / "colors"
        colors.mkdir(parents=True, exist_ok=True)
        manifest = {"source_id": index, "skin_reference": skin_reference, "banks": {}}

        def write_bank(filename, suffix, prefix, palette, mode, reference=None, extra=None):
            source_name, source = texture(suffix)
            source_color = reference or swatch(source, mode)
            variants = make_variants(source, source_color, palette, mode, prefix)
            if extra:
                variants.update(extra)
            bank = build_par(par, variants)
            (colors / filename).write_bytes(bank)
            manifest["banks"][filename] = {"source_texture": source_name, "binding": prefix,
                                           "colors": palette, "names": list(variants),
                                           "sha256": hashlib.sha256(bank).hexdigest()}
            return variants

        toon = {"toontex2.gtf": textures["toontex2.gtf"]}
        write_bank("skin.par", "skin", "skin_color", skin_colors, "skin", skin_reference, toon)
        write_bank("eye.par", "eye", "eye_color", eye_colors, "eye")
        write_bank("eye_shape.par", "face", "eye_shape_color", skin_colors, "skin", skin_reference)
        write_bank("mouth.par", "mouth", "mouth_color", skin_colors, "skin", skin_reference, toon)
        brows = write_bank("eyebrow.par", "mayu", "eyebrow_color", eyebrow_colors, "hair")
        hair = write_bank("hair.par", "hair", "hair_color", hair_colors, "hair", extra=toon)
        (colors / "hair_combined.par").write_bytes(build_par(par, {**brows, **hair}))
        for prefix, palette in cloth_colors.items():
            # The donor has a single authored clothing atlas. Generate both
            # color banks with identical UVs so materials can be assigned to
            # the independent MC channels after the seam review.
            write_bank(prefix + ".par", "wear", prefix, palette, "wear")
        write_bank("shoes.par", "wear", "shoes_color", shoe_colors, "wear", extra=toon)
        (colors / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
        print(f"{actor}: {len(manifest['banks'])} color banks", flush=True)


if __name__ == "__main__":
    main()
