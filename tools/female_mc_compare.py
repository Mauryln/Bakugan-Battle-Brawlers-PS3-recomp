"""Compare two packaged Female MC overlays with a shared floor and camera."""
from pathlib import Path
from zipfile import ZipFile
import argparse

import numpy as np
from PIL import Image, ImageDraw, ImageFont
from female_mc_preview import (decompress_segs, members, scene, raster, par_textures,
                               rgba, Rig, records, binding_for, Mesh)
from female_mc_pose import HEIGHT_SCALE, motion_tracks, pose_world, window


def compare(before, after, output):
    board = Image.new("RGB", (1620, 960), "#152636")
    pen = ImageDraw.Draw(board)
    font = ImageFont.truetype("arialbd.ttf", 31)
    small = ImageFont.truetype("arial.ttf", 23)
    tops = []
    for j, path in enumerate((before, after)):
        with ZipFile(path) as archive:
            def load(index):
                return decompress_segs(archive.read(f"female_mc/d00/{index}.bin"))

            x = 10 + 800*j
            pen.text((x+18, 20), ("ANTES", "DESPUÉS")[j], font=font, fill="white")
            body = scene(load, (0, 0, 0), hair=0)
            view = raster((410, 850), body, [0, 74, -19], 5.35)
            tops.append(view.getbbox()[1])
            pen.rectangle((x, 80, x+410, 930), fill="#55748c")
            board.paste(view, (x, 80), view)
            pmd = members(load(2577))[0]
            rig = Rig(pmd)
            scale = rig.world[rig.by_name["edit"], 1, 2]
            if abs(scale-(HEIGHT_SCALE if j else 1)) > 1e-5:
                raise ValueError("Unexpected player height")
            section = records(pmd)
            mesh = Mesh(section[b"PME\x01"][0], rig)
            eyebrows = [k for k, (material, _) in enumerate(mesh.draws)
                        if binding_for(section[b"PMA\x01"][material], section[b"PTE\x01"]) == "eyebrow_color"]
            assert len(eyebrows) == 2
            for row, color in enumerate((0, 3)):
                face = scene(load, (), hair=0, face_only=True, hair_color=color)
                ink = face[eyebrows[0]][3]
                if j and set(np.unique(ink[:, :, 3])) != {0, 255}:
                    raise ValueError("Partial eyebrow opacity")
                detail = raster((374, 350), face, [0, 132.4*scale, 0], 17, blend_texture=ink)
                y = 80+row*427
                pen.rectangle((x+415, y, x+789, y+350), fill="#55748c")
                board.paste(detail, (x+415, y), detail)
                pen.text((x+432, y+370), ("Cejas · castaño", "Cejas · cobrizo")[row],
                         font=small, fill="white")
            pen.text((x+780, 24), ("100 %", "93,75 %")[j], font=small, fill="#a6e8ee", anchor="ra")
    assert tops[1] > tops[0]
    for j in range(2):
        x = 10+800*j
        for y in (80+tops[0], 80+round(425+74*5.35)):
            pen.line((x, y, x+410, y), fill="#abdadd", width=1)
    output.parent.mkdir(parents=True, exist_ok=True)
    board.save(output)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("before", type=Path)
    args = parser.parse_args()
    compare(args.before, Path("dist/mods/bakugan-female-mc-1.0.zip"),
            Path("analysis/female_mc/final/altura_cejas.png"))
