"""Offline PME rasterizer. Uses the serialized position W, native palettes and clockwise faces."""
from pathlib import Path
from zipfile import ZipFile
import argparse
import json
import numpy as np
from PIL import Image

from build_female_mc_slots import members, Rig, Mesh, records, binding_for, decompress_segs
from female_mc_colors import par_textures, rgba, gtf_info
from female_mc_pose import motion_tracks, pose_world, window


def raster(size, draws, center, scale, angle=0, blend_texture=None):
    width, height = size
    frame = np.zeros((width*height, 4), np.uint8)
    depth = np.full(len(frame), -np.inf)
    c, s = np.cos(angle), np.sin(angle)
    basis = np.array([[c, 0, s], [0, -1, 0], [-s, 0, c]])
    for pos, uv, faces, texture in draws:
        projected = (pos-center) @ basis * scale + [width/2, height/2, 0]
        for start in range(0, len(faces), 256):
            f = faces[start:start+256]
            p = projected[f]
            a, b, d = p[:, 0], p[:, 1]-p[:, 0], p[:, 2]-p[:, 0]
            area = b[:, 0]*d[:, 1]-b[:, 1]*d[:, 0]
            lo = np.maximum(0, np.ceil(p[:, :, :2].min(1)).astype(int))
            hi = np.minimum([width, height], np.floor(p[:, :, :2].max(1)).astype(int)+1)
            w, h = np.maximum(0, hi-lo).T
            count = w*h*(area > 1e-7)
            if not count.any():
                continue
            i = np.repeat(np.arange(len(f)), count)
            off = np.arange(len(i))-(np.cumsum(count)-count)[i]
            x = lo[i, 0]+off%w[i]
            y = lo[i, 1]+off//w[i]
            u = ((x-a[i, 0])*d[i, 1]-(y-a[i, 1])*d[i, 0])/area[i]
            v = ((y-a[i, 1])*b[i, 0]-(x-a[i, 0])*b[i, 1])/area[i]
            z = a[i, 2]+u*b[i, 2]+v*d[i, 2]
            idx = y*width+x
            mask = (u >= -1e-7) & (v >= -1e-7) & (u+v <= 1.0000001) & (z > depth[idx])
            if not mask.any():
                continue
            idx, z, i, u, v = (q[mask] for q in (idx, z, i, u, v))
            if texture is None:
                color = np.tile([24, 17, 22, 255], (len(i), 1))
            else:
                st = np.einsum("ni,nij->nj", np.stack([1-u-v, u, v], 1), uv[f[i]])
                tx, ty = np.minimum((st % 1)*texture.shape[1::-1],
                                    np.array(texture.shape[1::-1])-1).astype(int).T
                color = texture[ty, tx].copy()
                n = np.cross(b[i], d[i])
                light = n @ [-.3, -.5, .81] / np.linalg.norm(n, axis=1)
                color[:, :3] = color[:, :3]*np.where(light[:, None] < .16, .78, 1.)
            if texture is not None and texture is blend_texture:
                # For eyebrow diagnostics show coverage over the skin, instead
                # of treating all partially transparent texels as alpha-tested.
                alpha = color[:, 3:4].astype(float)/255
                keep = alpha[:, 0] > 0
                color[:, :3] = np.rint(color[:, :3]*alpha+frame[idx, :3]*(1-alpha))
                color[:, 3] = 255
            else:
                keep = color[:, 3] >= 128
            idx, z, color = idx[keep], z[keep], color[keep]
            np.maximum.at(depth, idx, z)
            front = depth[idx] == z
            frame[idx[front]] = color[front]
    return Image.fromarray(frame.reshape(height, width, 4))


def geometry(raw, textures, tracks=None):
    pmd = members(raw)[0]
    sec = records(pmd)
    rig = Rig(pmd)
    skin = pose_world(rig, *tracks) @ rig.inverse if tracks else None
    for record in sec[b"PME\x01"]:
        m = Mesh(record, rig)
        pos = m.vertices[:, :16].copy().view(">f4").astype(float)
        if tracks:
            mat = skin[m.palette[m.indices]]
            pos = np.einsum("nvij,nj,nv->ni", mat, pos, m.weights)
        xyz = pos[:, :3]
        uv = m.vertices[:, 24:32].copy().view(">f4")
        for material, faces in m.draws:
            name = binding_for(sec[b"PMA\x01"][material], sec[b"PTE\x01"])
            tex = None if name == "outline" else textures[name]
            yield xyz, uv, faces, tex


def garment(load, slot, style, color, accent=None):
    raw = load((2593, 2671, 2764)[slot]+style)
    if slot == 2:
        textures = {"shoes_color": rgba(par_textures(members(raw)[4])[f"shoes_color{color:02}.gtf"])}
    else:
        name = ("top", "bottom")[slot]
        base = (2599, 2677)[slot]+6*style
        textures = {name+suffix: rgba(next(iter(par_textures(load(key)).values())))
                    for suffix, key in (("", base+color), ("_e", base+36+(color if accent is None else accent)))}
    return raw, textures


def scene(load, styles, color=0, hair=0, nose=0, face_only=False, omit_face=False, eye=0, iris=0, mouth=0, hair_color=0):
    base = load(2577)
    hair_data = load(2770+hair*6)
    hair_bank = par_textures(members(hair_data)[4])
    textures = {k[:-4]: rgba(v) for k, v in par_textures(members(base)[4]).items()}
    for slot, name, variant in [(2578+eye, "eye_color", iris), (2582+eye, "eye_shape_color", 0),
                                (2591+mouth, "mouth_color", 0)]:
        textures[name] = rgba(par_textures(load(slot))[f"{name}{variant:02}.gtf"])
    textures["skin_color"] = rgba(par_textures(members(base)[6])["skin_color00.gtf"])
    for name in ["eyebrow_color", "hair_color"]:
        textures[name] = rgba(hair_bank[f"{name}{hair_color:02}.gtf"])
    textures["hair"] = textures["hair_color"]
    clip = load(3338)
    tracks = None if face_only else (motion_tracks(clip, Rig(members(base)[0])), window(clip)[0])
    draws = list(geometry(base, textures, tracks))
    if not omit_face:
        draws.extend(geometry(load(2586+nose), textures, tracks))
    draws.extend(geometry(hair_data, textures, tracks))
    if not face_only:
        for slot, style in enumerate(styles):
            choice = color[slot] if isinstance(color, tuple) else (color, None)
            draws.extend(geometry(*garment(load, slot, style, *choice), tracks))
    return draws


def sheet(images):
    out = Image.new("RGB", (sum(im.width for im in images), max(im.height for im in images)), "#55748c")
    x = 0
    for im in images:
        out.paste(im, (x, 0), im.getchannel("A"))
        x += im.width
    return out


def closeups(load, out):
    """Render offline close-ups for neck/shoulders/lips and all six shoes."""
    from PIL import ImageDraw, ImageFont
    out.mkdir(exist_ok=True, parents=True)
    try:
        font = ImageFont.truetype("arial.ttf", 22)
    except OSError:
        font = ImageFont.load_default()
    base = load(2577)
    rig = Rig(members(base)[0])
    clip = load(3338)
    tracks = (motion_tracks(clip, rig), window(clip)[0])
    textures = {k[:-4]: rgba(v) for k, v in par_textures(members(base)[4]).items()}
    for slot, name in [(2578, "eye_color"), (2582, "eye_shape_color"), (2591, "mouth_color")]:
        raw = load(slot)
        par = raw if raw.startswith(b"PAR\x02") else next(
            member for member in members(raw) if member.startswith(b"PAR\x02"))
        textures[name] = rgba(par_textures(par)[name + "00.gtf"])
    textures["skin_color"] = rgba(par_textures(members(base)[6])["skin_color00.gtf"])

    def top_draws(style):
        raw, tex = garment(load, 0, style, 0, None)
        all_tex = {**textures, **tex}
        draws = list(geometry(base, all_tex, tracks))
        draws.extend(geometry(load(2586), all_tex, tracks))
        draws.extend(geometry(raw, all_tex, tracks))
        return draws

    sheet_image = Image.new("RGB", (1680, 720), "#55748c")
    painter = ImageDraw.Draw(sheet_image)
    for index, (style, angle, label) in enumerate([
            (4, 0, "top_04 front - neck/shoulders"),
            (4, np.pi, "top_04 back - neck/shoulders"),
            (0, 0, "top_00 front - neck/shoulders"),
            (0, np.pi, "top_00 back - neck/shoulders")]):
        image = raster((420, 420), top_draws(style), [0, 116, 0], 11, angle)
        sheet_image.paste(image, (index*420, 0), image.getchannel("A"))
        painter.text((index*420 + 10, 8), label, fill=(255, 255, 255), font=font)
    for nose in range(5):
        draws = list(geometry(base, textures, tracks))
        draws.extend(geometry(load(2586 + nose), textures, tracks))
        image = raster((336, 300), draws, [0, 124.5, 10], 17, 0)
        sheet_image.paste(image, (nose*336, 420), image.getchannel("A"))
        painter.text((nose*336 + 10, 426), f"face_{nose:02d} lips", fill=(255, 255, 255), font=font)
    sheet_image.save(out / "closeup_neck_shoulders_lips.png")

    shoes_image = Image.new("RGB", (1680, 1260), "#55748c")
    painter = ImageDraw.Draw(shoes_image)
    for style in range(6):
        raw, tex = garment(load, 2, style, 0)
        all_tex = {**textures, **tex}
        draws = list(geometry(base, all_tex, tracks))
        draws.extend(geometry(raw, all_tex, tracks))
        column, row = style % 2, style // 2
        x0, y0 = column*840, row*420
        for offset, angle in enumerate((0, 0.8)):
            image = raster((420, 420), draws, [0, 15, 5], 9.5, angle)
            shoes_image.paste(image, (x0 + offset*420, y0), image.getchannel("A"))
        painter.text((x0 + 10, y0 + 8), f"shoes_{style:02d} front / 3-4", fill=(255, 255, 255), font=font)
    shoes_image.save(out / "shoes_pairs.png")


def preview(load, out):
    out.mkdir(exist_ok=True, parents=True)
    audit = {}
    for i in range(2577, 2593):
        data = load(i)
        bank = members(data)[4] if i == 2577 or 2586 <= i <= 2590 else data
        for name, t in par_textures(bank).items():
            img = rgba(t)
            key = f"{i}_{name}"
            Image.fromarray(img).save(out/(key+".png"))
            audit[key] = [hex(gtf_info(t)[2]), t[28:32].hex(), int(img[:, :, 3].min()), int(img[:, :, 3].max())]
    (out/"channels.json").write_text(json.dumps(audit, indent=2))
    faces = [raster((520, 520), scene(load, (), face_only=True, omit_face=skip), [0, 130, 0], 16)
             for skip in (False, True)]
    sheet(faces).save(out/"face.png")
    sheet([raster((245, 550), scene(load, [k]*3, k, k), [0, 74, -19], 3.4)
           for k in range(6)]).save(out/"styles.png")
    mixed = scene(load, (3, 4, 4), ((4, 5), (1, 4), (1, None)), hair=1)
    sheet([raster((460, 900), mixed, [0, 74, -19], 5.7, angle)
           for angle in (0, np.pi/2)]).save(out/"mixed.png")
    for name, angle in (("editor", 0), ("rear", np.pi)):
        views = []
        for style in range(6):
            colors = ((0, 1), (0, 1), (0, None))
            draws = scene(load, (style, style, style), colors, style)
            views.append(raster((330, 760), draws, [0, 74, -19], 4.8, angle))
        sheet(views).save(out/(name+".png"))
    images = []
    for styles, hair in [((5, 5, 0), 0), ((1, 5, 2), 1), ((0, 0, 0), 0)]:
        draws = scene(load, styles, hair=hair)
        for angle in (0, np.pi/2):
            images.append(raster((360, 760), draws, [0, 74, -19], 4.8, angle))
    sheet(images).save(out/"body.png")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("archive", type=Path)
    parser.add_argument("out", type=Path)
    args = parser.parse_args()
    with ZipFile(args.archive) as archive:
        preview(lambda i: decompress_segs(archive.read(f"female_mc/d00/{i}.bin")), args.out)
