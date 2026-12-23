"""Render the complete wardrobe and both mouth options from the shipped ZIP."""
from pathlib import Path
from zipfile import ZipFile

import numpy as np
from PIL import Image, ImageDraw, ImageFont

from female_mc_preview import decompress_segs, raster, scene, garment, geometry, Rig, members
from female_mc_pose import motion_tracks, window


def contact(load, out):
    w, h = 340, 380
    report = Image.new("RGB", (6*w, 5*h+100), "#132637")
    label = ImageDraw.Draw(report)
    try:
        title = ImageFont.truetype("arialbd.ttf", 34)
        small = ImageFont.truetype("arial.ttf", 23)
    except OSError:
        title = small = ImageFont.load_default()
    label.text((26, 24), "PROTAGONISTA FEMENINA    /    VESTUARIO", font=title, fill="#eef6fa")
    label.text((2010, 30), "BLES00758    •    Vista offline del ZIP", font=small, anchor="ra", fill="#94d9df")

    def cell(i, j, image, name, span=1):
        x, y = w*i, 90+h*j
        label.rectangle((x+5, y, x+w*span-5, y+h-8), fill="#617e91")
        report.paste(image, (x+(w*span-image.width)//2, y+2), image.getchannel("A"))
        label.rectangle((x+5, y+h-48, x+w*span-5, y+h-8), fill="#253c50")
        label.text((x+span*w//2, y+h-29), name, anchor="mm", font=small, fill="#f8fafc")

    clip = load(3338)
    tracks = motion_tracks(clip, Rig(members(load(2577))[0])), window(clip)[0]
    for i in range(6):
        draws = scene(load, [i]*3, hair=1)
        for j, angle in enumerate((0, np.pi/2)):
            cell(i, j, raster((330, 330), draws, [0, 100, -19], 7.25, angle),
                 f"top_{i:02}   /   " + ("frente" if j == 0 else "perfil"))
        cell(i, 2, raster((330, 330), draws, [0, 60, -19], 4.75), f"bottom_{i:02}")
        # Isolate one complete boot so a turned foot cannot obscure the heel.
        shoe = [d for d in geometry(*garment(load, 2, i, 0), tracks) if d[0][:, 0].mean() > 0]
        xyz = np.concatenate([p[np.unique(f)] for p, _, f, _ in shoe])
        center = (xyz.max(0)+xyz.min(0))/2
        cell(i, 3, raster((330, 330), shoe, center, 8, 1.24), f"shoes_{i:02}")
    mouths = [raster((640, 330), scene(load, (), face_only=True, mouth=m),
                     [0, 126.5, 0], 28) for m in range(2)]
    if mouths[0].tobytes() == mouths[1].tobytes():
        raise ValueError("Mouth selector has no visible effect")
    for i, mouth in enumerate(mouths):
        cell(3*i, 4, mouth, ("01   /   Natural", "02   /   Pintalabios rojo")[i], 3)
    out.parent.mkdir(parents=True, exist_ok=True)
    report.save(out)


if __name__ == "__main__":
    with ZipFile("dist/mods/bakugan-female-mc-1.0.zip") as archive:
        contact(lambda i: decompress_segs(archive.read(f"female_mc/d00/{i}.bin")),
                Path("analysis/female_mc/final/vestuario.png"))
