"""Check the packed idle pose and motion, including real triangle intersections."""
from pathlib import Path
from zipfile import ZipFile

import numpy as np
from build_female_mc_slots import members, Mesh, Rig, records, decompress_segs
from female_mc_tailor import islands
from female_mc_preview import scene, raster, sheet, motion_tracks, pose_world, window
from build_female_mc_animations import extract_pmts


def mesh_data(load, index):
    pmd = members(load(index))[0]
    return Mesh(records(pmd)[b"PME\x01"][0], Rig(pmd)), Rig(pmd)


def posed(m, r, tracks, t):
    matrices = (pose_world(r, tracks, t) @ r.inverse)[m.palette[m.indices]]
    xyzw = m.vertices[:, :16].copy().view(">f4").astype(float)
    return np.einsum("nvij,nj,nv->ni", matrices, xyzw, m.weights)[:, :3]


def crosses(a, b):
    # Segment-triangle tests, two-sided. Coplanar contact is not penetration.
    e1, e2 = b[:, 1]-b[:, 0], b[:, 2]-b[:, 0]
    for i in range(3):
        direction = a[:, (i+1) % 3]-a[:, i]
        h = np.cross(direction, e2)
        det = (e1*h).sum(1)
        valid = abs(det) > 1e-9
        det[~valid] = 1
        s = a[:, i]-b[:, 0]
        u = (s*h).sum(1)/det
        q = np.cross(s, e1)
        v = (direction*q).sum(1)/det
        t = (e2*q).sum(1)/det
        if (valid & (u >= 0) & (v >= 0) & (u+v <= 1) & (t > 0) & (t < 1)).any():
            return True
    return False


def intersects(a, b):
    def near(tris, other):
        low, high = other.min((0, 1)), other.max((0, 1))
        return tris[((tris.max(1) >= low) & (tris.min(1) <= high)).all(1)]

    b = near(b, a)
    if not len(b):
        return False
    a = near(a, b)
    if not len(a):
        return False
    lo, hi = b.min(1), b.max(1)
    i, j = np.where(((a.max(1)[:, None] >= lo) & (a.min(1)[:, None] <= hi)).all(2))
    return len(i) > 0 and (crosses(a[i], b[j]) or crosses(b[j], a[i]))


def validate(load, ids=(3338, 958, 3388), samples=21):
    body, rig = mesh_data(load, 2577)
    skin = next(t for j, t in body.draws if j == 1)
    centers = body.positions[skin].mean(1)
    hands = [skin[(centers[:, 0]*side > 23) & (centers[:, 2] > 17)] for side in (1, -1)]
    assert all(len(f) > 200 for f in hands)
    garments = {i: mesh_data(load, i) for base in (2593, 2671) for i in range(base, base+6)}
    hair = {}
    for i in (2770, 2776):
        m, r = mesh_data(load, i)
        groups = sorted(islands(m.positions, np.concatenate([t for _, t in m.draws])), key=len, reverse=True)
        hair[i] = m, r, groups[0], [g for g in groups if 800 <= len(g) < 900]
        assert len(hair[i][3]) == (2 if i == 2770 else 1)
    errors = []
    count = 0
    for index in ids:
        for number, (_, _, clip) in enumerate(extract_pmts(load(index))):
            tracks = motion_tracks(clip, rig)
            for step, t in enumerate(np.linspace(*window(clip), samples)):
                count += 1
                p = posed(body, rig, tracks, t)
                reference = index == 3338 and number == 0 and step == 0
                panels = {}
                for i, (m, r) in garments.items():
                    v = posed(m, r, tracks, t)
                    triangles = v[np.concatenate([f for _, f in m.draws])]
                    # Inspect every skin triangle in the editor reference pose.
                    # A clean hand test alone misses the collar and underarms.
                    if reference:
                        panels[i] = triangles
                        if any(intersects(p[chunk], triangles) for chunk in np.array_split(skin, 48)):
                            errors.append((index, number, step, i, "skin"))
                    for side, f in enumerate(hands):
                        if intersects(p[f], triangles):
                            errors.append((index, number, step, i, side))
                if reference:
                    for top in range(2593, 2599):
                        for bottom in range(2671, 2677):
                            if intersects(panels[top], panels[bottom]):
                                errors.append((index, number, step, top, bottom))
                for i, (m, r, skull, tails) in hair.items():
                    v = posed(m, r, tracks, t)
                    for side, f in enumerate(tails):
                        if not intersects(v[skull], v[f]):
                            errors.append((index, number, step, i, side))
    print(count, "poses,", len(errors), "issues", errors[:16])
    return errors


if __name__ == "__main__":
    out = Path("analysis/female_mc/final")
    out.mkdir(exist_ok=True, parents=True)
    with ZipFile("dist/mods/bakugan-female-mc-1.0.zip") as archive:
        def load(i):
            return decompress_segs(archive.read(f"female_mc/d00/{i}.bin"))

        if validate(load):
            raise ValueError("Garment collision or detached ponytail")
        views = [raster((460, 440), scene(load, (), hair=k, face_only=True),
                        [0, 135, 0], 9, angle) for k in (0, 1) for angle in (0, 1.57, 3.14)]
        sheet(views).save(out/"ponytails.png")
