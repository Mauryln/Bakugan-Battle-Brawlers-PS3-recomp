"""Regression checks against the actual ZIP, independent of work manifests."""
from pathlib import Path
from zipfile import ZipFile
import argparse
import numpy as np
from PIL import Image

from build_female_mc_icons import atlas_texture, IDS
from female_mc_preview import (preview, closeups, members, records, Rig, Mesh, decompress_segs, scene,
                               raster, garment, geometry, sheet, rgba, motion_tracks, window)


def inspect_variants(load, out):
    from female_mc_colors import gtf_info, par_textures
    rows = []
    for eye in range(4):
        row = [raster((300, 215), scene(load, (), face_only=True, eye=eye, iris=i),
                      [0, 130, 0], 13) for i in range(6)]
        if len({im.tobytes() for im in row}) != 6:
            raise ValueError(f"Inactive iris color for eye {eye}")
        rows.append(sheet(row))
    if len({rgba(par_textures(load(i))["eye_shape_color00.gtf"]).tobytes()
            for i in range(2582, 2586)}) != 4:
        raise ValueError("Repeated eye shape")
    eyes = Image.new("RGB", (1800, 860))
    for i, row in enumerate(rows):
        eyes.paste(row, (0, i*215))
    eyes.save(out/"eyes.png")
    for bank in [members(load(2577))[4], load(2591), load(2592)]:
        for name, tex in par_textures(bank).items():
            if name.startswith("mouth_color") and gtf_info(tex)[2] != 0x87:
                raise ValueError("Expected DXT3 mouth")
    lips = [raster((510, 580), scene(load, [0]*3, hair=1, mouth=mouth),
                   [0, 123, -19], 14, angle) for mouth, angle in [(0, 0), (0, 1.57), (1, 0)]]
    if lips[0].tobytes() == lips[2].tobytes():
        raise ValueError("Inactive mouth selector")
    sheet(lips).save(out/"neck.png")
    garments = [scene(load, [i]*3, ((0, 1), (0, 1), (0, None)), hair=1) for i in range(6)]
    for name, y, z, scale in [("tops", 100, -19, 7), ("bottoms", 65, -19, 6), ("boots", 18, -18, 6.6)]:
        grid = Image.new("RGB", (1920, 1080))
        for j, angle in enumerate((0, np.pi/2, np.pi)):
            views = [raster((320, 360), draws, [0, y, z], scale, angle) for draws in garments]
            grid.paste(sheet(views), (0, 360*j))
        grid.save(out/(name+".png"))


def validate(load, out):
    out.mkdir(parents=True, exist_ok=True)
    base = load(2577)
    rig = Rig(members(base)[0])
    clip = load(3338)
    tracks = (motion_tracks(clip, rig), window(clip)[0])
    # Previous ZIP reproduced the U exactly when the face attachment was absent.
    for nose in [None, *range(5)]:
        draws = scene(load, (), face_only=True, omit_face=nose is None, nose=nose or 0)
        pixels = np.asarray(raster((520, 520), draws, [0, 130, 0], 16))
        region = pixels[244:324, 248:268]
        if (region[:, :, 0] < 85).mean() > .02:
            raise ValueError(f"Open or black nose region with attachment {nose}")
    for i in [2577, *range(2586, 2591), *range(2593, 2599), *range(2671, 2677), *range(2764, 2770)]:
        pmd = members(load(i))[0]
        sides = []
        for record in records(pmd)[b"PME\x01"]:
            mesh = Mesh(record, Rig(pmd))
            if not (mesh.vertices[:, 12:16].copy().view(">f4") == 1).all():
                raise ValueError(f"Invalid position W for {i}")
            if mesh.kind == 0x187:
                if 2593 <= i < 2599 and abs(mesh.positions[:, 0]).max() > 30:
                    raise ValueError(f"Hand or glove escaped into top {i}")
                if 2671 <= i < 2677 and mesh.positions[:, 1].min() < 37:
                    raise ValueError(f"Footwear escaped into bottom {i}")
                if 2593 <= i < 2599 or 2671 <= i < 2677:
                    if len({j for j, _ in mesh.draws}) != 2:
                        raise ValueError(f"Missing accent or primary material for {i}")
            if 2764 <= i < 2770 and mesh.kind == 0x187:
                sides.append(np.sign(mesh.positions[:, 0].mean()))
        if 2764 <= i < 2770 and sorted(sides) != [-1, 1]:
            raise ValueError(f"Missing or duplicate shoe side at {i}")

    # Test coverage in projection on the actual posed skin without garments.
    raw = list(geometry(base, {name: np.full((1, 1, 4), 255, np.uint8) for name in
                              ("skin_color", "eye_color", "eye_shape_color", "eyebrow_color", "mouth_color")},
                        tracks))
    skin = np.asarray(raster((480, 900), raw, [0, 75, -19], 6))
    for lo, hi, start, end in [(6, 17, 14, 37), (12, 29, 78, 105), (0, 9, 72, 109)]:
        for sign in (1, -1):
            x1, x2 = sorted([240+sign*6*lo, 240+sign*6*hi])
            rows = skin[900-end*6:900-start*6, x1:x2, 3]
            if not (rows > 0).any(axis=1).all():
                raise ValueError(f"Disconnected skin in {lo, hi, start, end, sign}")

    for i in IDS:
        atlas = rgba(atlas_texture(load(i)))
        for x in (1, 140, 268):
            for row in range(6):
                if np.count_nonzero(atlas[row*104:row*104+98, x:x+116, 3]) < 150:
                    raise ValueError(f"Empty icon at {i}, {x}, {row}")
    Image.fromarray(atlas[:624, :390]).save(out/"icons.png")
    chart = Image.new("RGB", (6*180, 6*370))
    for style in range(6):
        line = []
        for option in range(6):
            draws = scene(load, [style]*3, option, style)
            line.append(raster((180, 370), draws, [0, 74, -19], 2.3))
        chart.paste(sheet(line), (0, style*370))
        for slot in range(3):
            colors = []
            for option in range(6):
                draws = geometry(*garment(load, slot, style, option), tracks)
                im = raster((400, 420), draws, [0, (95, 45, 10)[slot], -19], 4.8)
                colors.append(np.asarray(im)[:, :, :3].astype(int))
            for j, pixels in enumerate(colors):
                for other in colors[:j]:
                    if np.count_nonzero(abs(pixels-other).max(axis=2) > 6) < 50:
                        raise ValueError(f"Indistinguishable garment colors {style, slot, j}")
    # Vary the accent only. A changing base could otherwise conceal a dead selector.
    for style in range(6):
        for slot in (0, 1):
            views = []
            for accent in (0, 1):
                draws = geometry(*garment(load, slot, style, 0, accent), tracks)
                im = raster((400, 420), draws, [0, (95, 60)[slot], -19], 5)
                views.append(np.asarray(im).astype(int))
            if np.count_nonzero(abs(views[0]-views[1]).max(axis=2) > 6) < 30:
                raise ValueError(f"Inactive accent at {style, slot}")
    chart.save(out/"palette.png")
    preview(load, out)
    closeups(load, out)
    inspect_variants(load, out)
    print("PASS: ZIP nose fallback, W, posed limb coverage, shoes, icons, close-ups and 108 garment renders")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--zip", type=Path, default=Path("dist/mods/bakugan-female-mc-1.0.zip"))
    parser.add_argument("--out", type=Path, default=Path("analysis/female_mc/final"))
    args = parser.parse_args()
    with ZipFile(args.zip) as archive:
        validate(lambda i: decompress_segs(archive.read(f"female_mc/d00/{i}.bin")), args.out)
