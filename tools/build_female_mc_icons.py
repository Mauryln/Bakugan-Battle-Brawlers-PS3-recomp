"""Replace only the clothing cells of the PAL edit2 BC3 atlas."""
import numpy as np
from PIL import Image
from build_naga_assets import (parse_d00_bin, read_d00_entry, compress_segs,
                               decompress_segs, encode_dxt5_rgba)
from female_mc_preview import (garment, geometry, raster, members, Rig, motion_tracks,
                               window, par_textures, rgba, gtf_info)

IDS = range(2401, 2409)


def atlas_texture(data):
    return par_textures(data[32:int.from_bytes(data[4:8], "big")])["edit_icon_256.gtf"]


def principal_shape(image):
    """Keep the torso or shoe, removing disconnected wrist and ankle details."""
    pixels = np.array(image)
    mask = pixels[:, :, 3] > 0
    best = []
    for y, x in zip(*np.nonzero(mask)):
        if not mask[y, x]:
            continue
        region = [(int(y), int(x))]
        mask[y, x] = False
        for row, col in region:
            for i, j in ((row-1, col), (row+1, col), (row, col-1), (row, col+1)):
                if 0 <= i < image.height and 0 <= j < image.width and mask[i, j]:
                    mask[i, j] = False
                    region.append((i, j))
        if len(region) > len(best):
            best = region
    if not best:
        raise ValueError("Empty icon")
    mask[tuple(np.array(best).T)] = True
    pixels[~mask] = 0
    return Image.fromarray(pixels)


def build_icons(load, usrdir):
    entries = parse_d00_bin(usrdir / "D00.BIN")
    clip = load(3338)
    tracks = (motion_tracks(clip, Rig(members(load(2577))[0])), window(clip)[0])
    cache = {}
    for index in IDS:
        if entries[index][1] != "spani/edit2/edit2.dat":
            raise ValueError("Expected PAL edit2 table")
        raw = read_d00_entry(usrdir / "D00.ARC", entries, index)
        data = decompress_segs(raw)
        old = atlas_texture(data)
        if old not in cache:
            offset, size, fmt, levels, width, height, _ = gtf_info(old)
            if (fmt, width, height, levels) != (0x88, 1024, 1024, 11):
                raise ValueError("Unexpected icon atlas")
            atlas = Image.fromarray(rgba(old))
            for style in range(6):
                for slot, x in enumerate([140, 268, 1]):
                    draws = list(geometry(*garment(load, slot, style, 0), tracks))
                    if slot == 0:
                        # Exclude hair ribbons and wrist accessories.
                        draws = [(p, uv, f[(p[f, 1].mean(1) < 117) &
                                          (np.abs(p[f, 0].mean(1)) < 21)], tex)
                                 for p, uv, f, tex in draws]
                    if slot == 1:
                        draws = [(p, uv, f[p[f, 1].mean(1) > 37], tex) for p, uv, f, tex in draws]
                    if slot == 2:
                        # Show one boot in profile.
                        draws = [(p, uv, f, tex) for p, uv, f, tex in draws if p[:, 0].mean() > 0]
                        im = raster((420, 420), draws, [8, 18, -17], 9, 1.24)
                    else:
                        im = raster((720, 620), draws, [0, (97, 49)[slot], -19], 6)
                    if slot != 1:
                        im = principal_shape(im)
                    im = im.crop(im.getbbox())
                    im.thumbnail((96, 80), Image.Resampling.LANCZOS)
                    left = x + (4 if style == 5 else 0)
                    top = style*104
                    atlas.paste((0, 0, 0, 0), (left, top, left+116, top+98))
                    atlas.paste(im, (left+(116-im.width)//2, top+(96-im.height)//2))
            result = bytearray(old)
            end = offset+size
            for level in range(levels):
                side = width >> level
                mip = atlas.resize((side, side), Image.Resampling.LANCZOS)
                if side < 4:
                    mip = mip.resize((4, 4))
                encoded = encode_dxt5_rgba(mip)
                n = max(1, side//4)
                # Preserve unrelated BC3 blocks exactly.
                before = np.frombuffer(result, np.uint8, len(encoded), offset).reshape(n, n, 16)
                after = np.frombuffer(encoded, np.uint8).reshape(n, n, 16)
                rows, cols = (624*n+1023)//1024, (388*n+1023)//1024
                before[:rows, :cols] = after[:rows, :cols]
                offset += len(encoded)
            if offset != end:
                raise ValueError("Icon mip size mismatch")
            cache[old] = bytes(result)
        if data.count(old) != 1:
            raise ValueError("Ambiguous atlas location")
        patched = data.replace(old, cache[old])
        yield index, compress_segs(patched) if raw.startswith(b"segs") else patched
