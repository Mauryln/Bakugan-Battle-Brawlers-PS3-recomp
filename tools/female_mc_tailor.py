"""Shared PAL bind-space tailoring for interchangeable player slots."""
from types import SimpleNamespace
import numpy as np

from build_female_mc_assets import Mesh, Rig, records, binding_for
from female_mc_colors import rgba


def put_xyz(vertices, xyz):
    vertices[:, :12] = np.ascontiguousarray(xyz, dtype=">f4").view(np.uint8).reshape(-1, 12)


def smoothstep(edge0, edge1, value):
    t = np.clip((np.asarray(value, dtype=float) - edge0) / (edge1 - edge0), 0., 1.)
    return t*t*(3.-2.*t)


def feminize_shoulders(xyz):
    """Narrow the shoulder line and round the slope from neck base to arm."""
    x, y = xyz[:, 0], xyz[:, 1]
    ax = np.abs(x)
    vertical = smoothstep(103.5, 108.0, y)*(1.-smoothstep(116.0, 119.2, y))
    horizontal = smoothstep(5.0, 9.5, ax)*(1.-smoothstep(20.0, 25.0, ax))
    xyz[:, 0] -= np.sign(x)*0.075*ax*horizontal*vertical
    slope = (smoothstep(6.5, 15.0, ax)*smoothstep(109.0, 114.5, y)
             * (1.-smoothstep(116.5, 119.0, y)))
    xyz[:, 1] -= 1.05*slope
    return xyz


def recompute_normals(vertices, faces):
    """Recompute area-weighted outward vertex normals for a surface group."""
    xyz = vertices[:, :12].copy().view(">f4").astype(float)
    normals = np.zeros_like(xyz)
    a, b, c = xyz[faces[:, 0]], xyz[faces[:, 1]], xyz[faces[:, 2]]
    directions = np.cross(b-a, c-a)
    for column in range(3):
        np.add.at(normals, faces[:, column], directions)
    old = vertices[:, 16:22].copy().view(">i2").astype(float)/32767
    if float(np.sum(normals*old)) < 0:
        normals = -normals
    lengths = np.linalg.norm(normals, axis=1)
    valid = lengths > 1e-8
    normals[valid] /= lengths[valid, None]
    normals[~valid] = (0, 0, 1)
    vertices[:, 16:24] = np.ascontiguousarray(
        np.rint(np.clip(normals[:, [0, 1, 2, 2]], -1, 1)*32767),
        dtype=">i2").view(np.uint8).reshape(-1, 8)


def boundary_loops(pos, faces):
    """Ordered position loops after welding coincident UV seams."""
    keys = np.round(pos, 3)
    _, weld = np.unique(keys, axis=0, return_inverse=True)
    representative = {}
    for index, value in enumerate(weld):
        representative.setdefault(int(value), index)
    mapped = weld[faces]
    valid = ((mapped[:, 0] != mapped[:, 1]) & (mapped[:, 1] != mapped[:, 2])
             & (mapped[:, 0] != mapped[:, 2]))
    mapped = mapped[valid]
    edges = np.sort(np.concatenate((mapped[:, [0, 1]], mapped[:, [1, 2]],
                                    mapped[:, [2, 0]])), axis=1)
    unique, counts = np.unique(edges, axis=0, return_counts=True)
    boundary = unique[counts == 1]
    adjacency = {}
    for first, second in boundary:
        first, second = int(first), int(second)
        adjacency.setdefault(first, []).append(second)
        adjacency.setdefault(second, []).append(first)
    seen, loops = set(), []
    for start in sorted(adjacency):
        if start in seen:
            continue
        component, stack = [], [start]
        while stack:
            node = stack.pop()
            if node in component:
                continue
            component.append(node)
            stack.extend(other for other in adjacency[node] if other not in component)
        seen.update(component)
        if len(component) < 3:
            continue
        # Walk the cycle in its geometric order.
        ordered = [min(component)]
        previous = None
        while True:
            neighbours = [item for item in adjacency[ordered[-1]] if item != previous]
            nxt = next((item for item in neighbours if item not in ordered), None)
            if nxt is None:
                break
            ordered.append(nxt)
            previous, current = ordered[-2], nxt
        points = pos[[representative[item] for item in ordered]]
        loops.append(points)
    return loops


def surface(vertices, palette, triangles, material, line, accent=None, width=.115):
    """Compact used vertices and derive the line shell from the same weights."""
    used, indices = np.unique(triangles, return_inverse=True)
    faces = indices.reshape(-1, 3)
    v = vertices[used].copy()
    weights = v[:, -20:-4].copy().view(">f4").astype(float)
    weights /= weights.sum(axis=1, keepdims=True)
    v[:, -20:-4] = np.asarray(weights, dtype=">f4").view(np.uint8).reshape(-1, 16)
    xyz = v[:, :12].copy().view(">f4").astype(float)
    mesh = SimpleNamespace(kind=0x187, positions=xyz, vertices=v, accent=accent)
    output = [(mesh, v, palette, [(material, faces)])]
    if width:
        normals = v[:, 16:22].copy().view(">i2").astype(float)/32767
        shell = np.concatenate([v[:, :16], v[:, -20:]], axis=1)
        outer = xyz + normals*width
        put_xyz(shell, outer)
        output.append((SimpleNamespace(kind=0x181, positions=outer), shell, palette,
                       [(line, faces[:, ::-1])]))
    return output


def rings(rig, names, rows, material, line, uv=(.34, .65), sides=24, skirt=None, width=.115):
    # Rows ascend along Y. Skin and trim share positions and interpolation.
    theta = np.arange(sides)*2*np.pi/sides
    sin, cos = np.sin(theta), np.cos(theta)
    points, weights, faces, accent = [], [], [], []
    for i, (y, x, z, rx, rz, blend) in enumerate(rows):
        t = np.clip((83-y)/26, 0, 1)
        fold = 1.
        height = np.full(sides, float(y))
        if skirt is not None:
            fold = 1 + t*(.055 if skirt == 2 else .025)*np.cos(12*theta)
            if skirt == 0:
                height += 1.3*t*np.cos(4*theta)
                fold += .085*t*np.cos(12*theta)
            if skirt == 3:
                height -= t*7*(1-cos)
            if skirt == 4:
                # One pleated wrap instead of two intersecting flounce shells.
                height += t*10*sin
                fold += t*(.045*np.cos(12*theta) + .02*np.cos(6*theta))
            if skirt == 5:
                height += t*4*sin
        points.extend(np.stack([x+rx*sin*fold, height, z+rz*cos*fold], axis=1))
        weights.extend([blend]*sides)
        if i:
            for k in range(sides):
                a = (i-1)*sides+k
                b = (i-1)*sides+(k+1)%sides
                faces.extend([(a, a+sides, b), (b, a+sides, b+sides)])
                stripe = (i in (2, len(rows)-2)
                          or (skirt == 3 and k in (6, 7, sides-8, sides-7))
                          or (skirt == 2 and i < 7 and k % 6 == 3)
                          or (skirt == 0 and k % 12 == 0 and i < 7)
                          or (skirt == 4 and i in (4, 6)) or (skirt == 5 and i == 4))
                accent.extend([stripe]*2)
    xyz = np.asarray(points)
    grid = xyz.reshape(-1, sides, 3)
    n = np.cross(np.roll(grid, -1, 1)-np.roll(grid, 1, 1), np.gradient(grid, axis=0)).reshape(-1, 3)
    n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-8)
    v = np.zeros((len(xyz), 52), np.uint8)
    put_xyz(v, xyz)
    v[:, 12] = 0x3f
    v[:, 13] = 0x80
    v[:, 16:24] = np.ascontiguousarray(np.rint(n[:, [0, 1, 2, 2]]*32767), dtype=">i2").view(np.uint8).reshape(-1, 8)
    v[:, 24:32] = np.asarray(uv, dtype=">f4").view(np.uint8)
    v[:, 32:32+4*len(names)] = np.asarray(weights, dtype=">f4").view(np.uint8).reshape(len(v), -1)
    v[:, 48:48+len(names)] = np.arange(len(names))
    palette = np.array([rig.by_name[name] for name in names])
    if skirt is not None:
        # Follow both thighs below the hip instead of pinning the hem to the pelvis.
        side = np.clip(.5+xyz[:, 0]/22, 0, 1)
        amount = np.clip((77-xyz[:, 1])/40, 0, .65)
        weights = np.array(weights)
        weights[:, 0] -= amount
        weights[:, 2] = amount*side
        weights[:, 3] = amount*(1-side)
        v[:, 32:48] = np.asarray(weights, dtype=">f4").view(np.uint8).reshape(-1, 16)
    return surface(v, palette, np.asarray(faces), material, line,
                   np.array(accent) if skirt is not None else None, width=width)


def body(original, rig, skin, line):
    native = Rig(original)
    mesh = Mesh(records(original)[b"PME\x01"][0], native)
    triangles = next(t for j, t in mesh.draws if j == 1)
    centers = mesh.positions[triangles].mean(1)
    # Use a single articulated shoulder-elbow-wrist surface, including the
    # original twist bones and the fingers used by the throw and the watch.
    keep = (centers[:, 1] > 99) & (centers[:, 1] < 118.2)
    v = mesh.vertices.copy()
    xyz = mesh.positions.copy()
    radius = np.interp(abs(xyz[:, 0]), [0, 8, 12, 16, 24, 31], [.84, .84, .95, 1, 1, 1])
    xyz[:, 2] = 1.5+(xyz[:, 2]-1.5)*radius
    # Narrow the material hidden beneath the fitted bodices. Keep original
    # wrist and finger positions to preserve attachment points.
    ax = abs(xyz[:, 0])
    torso = np.interp(ax, [0, 10, 14], [1, 1, 0])*np.interp(xyz[:, 1], [100, 105, 110], [1, .95, 0])
    xyz[:, 0] *= 1-.18*torso
    arm = np.interp(ax, [8, 14, 21, 28], [0, 1, 1, 0])
    xyz[:, 1] += (110-xyz[:, 1])*.11*arm
    xyz[:, 2] += (1.3-xyz[:, 2])*.12*arm
    # Recess the continuous underarm panel without moving the arm socket.
    hide = (1-smoothstep(8., 13., ax))*(1-smoothstep(104., 111., xyz[:, 1]))
    xyz[:, 0] *= 1-.065*hide
    xyz[:, 2] += (1.5-xyz[:, 2])*.07*hide
    feminize_shoulders(xyz)
    put_xyz(v, xyz)
    v[:, 24:32] = np.asarray([.34, .65], dtype=">f4").view(np.uint8)
    palette = np.array([rig.by_name[native.names[j]] for j in mesh.palette])
    output = surface(v, palette, triangles[keep], skin, line)
    spine = ["Bip01_Pelvis", "Bip01_Spine", "Bip01_Spine1", "Bip01_Spine2"]
    rows = []
    for y, rx, rz in [(75, 7.3, 3.15), (76, 8.65, 4.15), (78, 9.35, 4.8), (80, 9.2, 5.15),
                      (84, 8.6, 5.2), (88, 8, 4.95), (92, 7.8, 4.75), (96, 7.6, 4.45),
                      (101, 8.2, 5.05), (105, 8.75, 5.25), (108, 9.15, 5.15),
                      (110, 9.6, 4.75), (112, 8.3, 3.85), (114, 5.4, 2.55), (115, 3., 1.5)]:
        weights = [np.interp(y, [76, 82, 95, 107], w) for w in np.eye(4)]
        rows.append((y, 0, 2, rx, rz, weights))
    output += rings(rig, spine, rows, skin, line)
    for side, sign in (("L", 1), ("R", -1)):
        names = [f"Bip01_{side}_{s}" for s in ("Foot", "Calf", "Thigh")] + ["Bip01_Pelvis"]
        rows = []
        for y, x, z, rx, rz in [
                (6, 11, .5, 1.8, 1.8), (10, 11, .3, 2.1, 2.1),
                (14, 10.8, .4, 2.55, 2.9), (19, 10.5, .8, 2.9, 3.2),
                (25, 10.3, 1.1, 3.5, 3.8), (30, 10, 1.7, 3.75, 4.1),
                (35, 9.8, 2.7, 3.6, 3.9), (39, 9.6, 3.6, 3.45, 3.85),
                (42, 9.5, 4, 3.65, 4.2), (45, 9.3, 3.9, 3.8, 4.3),
                (50, 9, 3.4, 4.1, 4.65), (56, 8.6, 2.9, 4.6, 5),
                (62, 8.1, 2.6, 5.1, 5.55), (67, 7.4, 2.1, 5.3, 5.8),
                (71, 6.7, 2, 5.4, 5.75), (75, 6, 2, 5, 5.2), (78, 5, 2, 4, 4)]:
            foot = np.clip((14-y)/8, 0, 1)
            upper = np.clip((y-37)/9, 0, 1)
            hip = np.clip((y-65)/13, 0, 1)
            # Keep the hidden shin slightly slimmer inside boots/socks so skin
            # cannot poke through the shoe uppers.
            clearance = 0.85 + 0.15*float(smoothstep(16., 20., y))
            # All six garments cover the upper thigh. Taper the hidden
            # transition into the pelvis inside the donor shorts.
            clearance *= 1-.12*float(smoothstep(55, 66, y))
            clearance *= 1-.42*float(smoothstep(65., 74., y))
            rows.append((y, sign*x, z, rx*clearance, rz*clearance,
                         [foot, 1-upper-foot, upper-hip, hip]))
        output += rings(rig, names, rows, skin, line)
    return output


def donor_shoes(vertices, palette, faces, style, wear, line):
    """Seat each complete donor shoe, including the native heel and shaft."""
    v = vertices.copy()
    xyz = v[:, :12].copy().view(">f4").astype(float)
    for sign in (-1, 1):
        used = np.unique(faces)
        ids = used[xyz[used, 0]*sign > 0]
        p = xyz[ids].copy()
        p[:, 1] -= p[:, 1].min()
        y = p[:, 1]
        # Only the flexible ankle and calf need clearance. The entire sole,
        # arch and toe retain their donor contours and texture coordinates.
        cuff = smoothstep(5., 11., y)
        xc = sign*np.interp(y, [6, 14, 25, 35], [11, 10.8, 10.3, 9.8])
        zc = np.interp(y, [6, 14, 25, 35], [.5, .4, 1.1, 2.7])
        scale = cuff*(.22 if style == 0 else .13)
        p[:, 0] += (p[:, 0]-xc)*scale
        p[:, 2] += (p[:, 2]-zc)*scale
        if style == 2:
            # Keep the low shoe open, with the ankle inside its rim.
            p[:, 1] += 1.12*smoothstep(3., 6., y)
        xyz[ids] = p
    put_xyz(v, xyz)
    return surface(v, palette, faces, wear, line, width=.085)


def donor_bottom(vertices, palette, chunks, style, wear, line, rig):
    """Keep the pleats, seams, split panels and trim of the authored outfits."""
    v = vertices.copy()
    f = np.concatenate(chunks)
    if style in (2, 3, 5):
        # Separate the skirt from the shared dress at a closed waist loop.
        y = v[:, :12].copy().view(">f4")[:, 1]
        v, f, keep = split_trim(v, f, 82.4-y)
        f = f[keep]
    if style == 2:
        # Chan Lee's leggings continue down to her shoe. End them above
        # the boot selector while preserving the long front and back tabs.
        xyz = v[:, :12].copy().view(">f4")
        v, f, keep = split_trim(v, f, xyz[:, 1]-38.5)
        f = f[keep]
    xyz = v[:, :12].copy().view(">f4").astype(float)
    x, y, z = xyz.T
    if style == 4:
        y -= np.maximum(y-77., 0.)*.62
    if style in (3, 5):
        y += (38.5-(22. if style == 3 else 31.5))*(1-smoothstep(23., 76., y))
    if style == 1:
        scale = np.interp(y, [39, 60, 70, 81, 86], [1, 1.08, 1.14, 1.12, 1.08])
    else:
        scale = np.interp(y, [39, 60, 70, 81, 86], [1., 1.07, 1.12, 1.09, 1.04])
        if style in (4, 5):
            # Leave the hem asymmetric. Bring only the wide hip under the hands.
            scale -= (.16 if style == 5 else .11)*smoothstep(53., 69., y)
        if style == 2:
            scale += .035
    if style in (3, 5):
        # Retain the original under-shorts behind the open front panels.
        inset = smoothstep(58., 67., y)*(1-smoothstep(71., 79., y))
        scale += .075*inset
        z += .65*inset*smoothstep(2., 6., z)
    x *= scale
    z += (z-2)*(scale-1)
    if style != 1:
        belt = smoothstep(74., 82., y)
        radius = np.hypot(x/11.2, (z-2)/7.8)
        factor = 1 + belt*(1/np.maximum(.75, radius)-1)*.86
        x *= factor
        z += (z-2)*(factor-1)
        waist = y >= 78
        mix = np.clip((y[waist]-76)/6, 0., 1.)
        v[waist, 32:52] = 0
        v[waist, 32:40] = np.stack([1-mix, mix], axis=1).astype(">f4").view(np.uint8)
        palette = list(palette)
        for lane, name in enumerate(("Bip01_Pelvis", "Bip01_Spine")):
            bone = rig.by_name[name]
            if bone not in palette:
                palette.append(bone)
            v[waist, 48+lane] = palette.index(bone)
        palette = np.asarray(palette)
    put_xyz(v, xyz)
    if style == 1:
        accent = np.concatenate([np.full(len(chunk), y[chunk].min() > 70) for chunk in chunks])
    elif style == 4:
        accent = v[:, 24:32].copy().view(">f4")[f, 1].mean(1) < .39
    else:
        v, f, accent = split_trim(v, f, y-77.5)
    return surface(v, palette, f, wear, line, accent, width=.065)


def islands(xyz, faces):
    """Weld coincident vertices for grouping only. Retain the donor UV seams."""
    _, ids = np.unique(np.round(xyz, 3), axis=0, return_inverse=True)
    parent = list(range(len(ids)))

    def find(i):
        while i != parent[i]:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i

    for a, b, c in ids[faces]:
        parent[find(a)] = find(b)
        parent[find(c)] = find(b)
    groups = {}
    for f in faces:
        groups.setdefault(find(ids[f[0]]), []).append(f)
    for group in groups.values():
        yield np.asarray(group)


def split_trim(vertices, triangles, distance):
    """Cut the panel at the trim line, sharing each new vertex between both colours."""
    added, cache, result, accent = [], {}, [], []

    def crossing(a, b):
        key = tuple(sorted((a, b)))
        if key in cache:
            return cache[key]
        t = distance[a]/(distance[a]-distance[b])
        if t < 1e-6 or t > 1-1e-6:
            return a if t < .5 else b
        v = vertices[a].copy()
        pair = vertices[[a, b]]
        for lo, hi, dtype in ((0, 12, ">f4"), (16, 24, ">i2"), (24, 32, ">f4")):
            values = pair[:, lo:hi].copy().view(dtype).astype(float)
            v[lo:hi] = ((1-t)*values[0]+t*values[1]).astype(dtype).view(np.uint8)
        weights = {}
        for row, scale in zip(pair, (1-t, t)):
            for j, w in zip(row[48:52], row[32:48].view(">f4")):
                weights[j] = weights.get(j, 0.)+scale*w
        bones = sorted(weights, key=lambda j: (-weights[j], j))[:4]
        v[32:52] = 0
        v[48:48+len(bones)] = bones
        values = np.array([weights[j] for j in bones])
        v[32:32+4*len(bones)] = (values/values.sum()).astype(">f4").view(np.uint8)
        cache[key] = len(vertices)+len(added)
        added.append(v)
        return cache[key]

    for tri in triangles:
        signs = distance[tri] > 0
        if signs.all() or not signs.any():
            result.append(tri)
            accent.append(signs[0])
            continue
        for side in (False, True):
            polygon = []
            for k, index in enumerate(tri):
                if signs[k] != signs[k-1]:
                    polygon.append(crossing(tri[k-1], index))
                if signs[k] == side:
                    polygon.append(index)
            polygon = list(dict.fromkeys(polygon))
            for k in range(2, len(polygon)):
                result.append([polygon[0], polygon[k-1], polygon[k]])
                accent.append(side)
    if added:
        vertices = np.vstack([vertices, added])
    return vertices, np.array(result), np.array(accent)


def crossings(a, b):
    # Segment-triangle tests, two-sided. Coplanar contact is not penetration.
    result = np.zeros(len(a), bool)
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
        result |= (valid & (u >= 0) & (v >= 0) & (u+v <= 1) & (t > 0) & (t < 1))
    return result


def fit_sleeves(v, palette, faces, base, skin, lined):
    """Project crossing panels outward in the editor pose, then invert LBS."""
    def transforms(rows, bones):
        weights = rows[:, 32:48].copy().view(">f4").astype(float)
        return np.einsum("nvij,nv->nij", skin[bones[rows[:, 48:52]]], weights)

    def posed(rows, matrices):
        return np.einsum("nij,nj->ni", matrices, rows[:, :16].copy().view(">f4"))[:, :3]

    arm, body, bones, draws = base
    tri = draws[0][1]
    c = arm.positions[tri].mean(1)
    tri = tri[(abs(c[:, 0]) > 5) & (abs(c[:, 0]) < 27) & (c[:, 2] < 9)]
    body_tri = posed(body, transforms(body, bones))[tri]
    low, high = body_tri.min(1), body_tri.max(1)
    a, b, c = body_tri.transpose(1, 0, 2)
    normals = np.cross(c-a, b-a)
    normals /= np.maximum(np.linalg.norm(normals, axis=1, keepdims=True), 1e-8)
    matrices = transforms(v, palette)
    p = posed(v, matrices)
    inv = np.linalg.pinv(matrices[:, :3, :3])
    xyz = v[:, :12].copy().view(">f4").astype(float)
    _, weld = np.unique(xyz.round(4), axis=0, return_inverse=True)
    delta = np.zeros_like(xyz)
    for step in range(20):
        cloth = p[faces]
        i, j = np.where(((cloth.max(1)[:, None] >= low) & (cloth.min(1)[:, None] <= high)).all(2))
        hit = crossings(cloth[i], body_tri[j]) | crossings(body_tri[j], cloth[i])
        i, j = i[hit], j[hit]
        # Some donors cap off the sleeve with faces passing through the
        # arm axis. The fitted sleeve replaces these internal partitions.
        if lined and step == 0:
            # Remove only transverse end caps buried in the replacement
            # sleeve, never the outside of the shoulder or the neckline.
            inner = np.unique(i)
            caps = abs(xyz[faces[inner], 0]).min(1) > 8.5
            faces = np.delete(faces, inner[caps], axis=0)
            continue
        if not len(i):
            break
        n = normals[j]
        gap = np.einsum("ijk,ik->ij", cloth[i]-a[j, None], n)
        push = np.clip(.15-gap, 0., .36)
        indices = faces[i].ravel()
        moves = np.einsum("nij,nj->ni", inv[indices], (push[:, :, None]*n[:, None]).reshape(-1, 3))
        summed = np.zeros_like(delta)
        np.add.at(summed, weld[indices], moves)
        count = np.bincount(weld[indices], minlength=len(delta))
        delta += (summed/np.maximum(count[:, None], 1))[weld]
        p = posed(v, matrices)+np.einsum("nij,nj->ni", matrices[:, :3, :3], delta)

    put_xyz(v, xyz+delta)
    return faces


def wardrobe(full, style, atlas, base, skin):
    groups, rig, materials, bindings = full
    wear = next(i for i, mat in enumerate(materials) if binding_for(mat, bindings).endswith("_wear"))
    line = next(i for i, mat in enumerate(materials) if binding_for(mat, bindings) == "outline")
    mesh, vertices, palette, draws = groups[0]
    xyz = mesh.positions
    tops = []
    bottoms, shoes = [], []
    for faces in islands(xyz, np.concatenate([t for j, t in draws if j == wear])):
        points = xyz[faces]
        low, high = points[:, :, 1].min(), points[:, :, 1].max()
        if low > 123 or (np.abs(points[:, :, 0]).min() > 19 and low > 98):
            continue
        if high < 39 and low < 3:
            shoes.append(faces)
            continue
        if style in (2, 3, 5) and low < 80 and high > 96:
            bottoms.append(faces)
        if style == 3 and 21 < low < 24 and high < 26:
            bottoms.append(faces)
        if high > 96:
            threshold = [85, 90, 81, 81, 93, 81][style]
            tops.append(faces[points[:, :, 1].mean(1) >= threshold])
        elif style in (0, 1, 4) and high > 57:
            bottoms.append(faces)
    output = {}
    faces = np.concatenate(tops)
    v = vertices.copy()
    pos = xyz.copy()
    x, y, z = xyz.T
    scale = np.interp(y, [78, 87, 96, 105, 112, 117], [1.12, 1.23, 1.17, 1.11, 1.05, 1])
    if style in (0, 3):
        sleeve = np.interp(abs(x), [9, 14, 22, 28], [0, 1, 1, .5])
        scale = scale*(1-sleeve)+sleeve
        pos[:, 1] += ((y-110)*.18-.8)*sleeve
        pos[:, 2] += (z-1.4)*.26*sleeve
    if style in (2, 5):
        scale *= 1+np.interp(y, [80, 96, 103, 108, 115], [0, .04, .08, .045, 0])
    pos[:, 0] *= scale
    pos[:, 2] += (z-2)*(scale-1)
    if style == 0:
        pos[:, 2] -= np.clip((99-y)/7, 0, 1)*np.clip((1-z)/2, 0, 1)*1.7
    if style == 3:
        sleeve = np.interp(-x, [9, 13, 19, 23], [0, 1, 1, 0])
        pos[:, 2] += (z-1)*.45*sleeve
        pos[:, 1] += (y-110)*.34*sleeve
    if style in (2, 3, 5):
        # The waist is cut through shared dress topology. Flatten
        # the hem into a band so adjacent panels meet at one level.
        hem = np.maximum(pos[:, 1], 82.4)
        pos[:, 1] = hem + 4.5*(1-smoothstep(82.4, 98., hem))
    if style == 1:
        pos[:, 1] -= np.clip((y-114)/8, 0, 1)*2
    feminize_shoulders(pos)
    # Separate torso from lining with a smooth elliptical envelope.
    px, py, pz = pos.T
    rx = np.interp(py, [82, 87, 93, 99, 105, 109], [11.9, 10, 9.2, 9.8, 10.6, 11])
    rz = np.interp(py, [82, 87, 93, 99, 105, 109], [8.2, 6.7, 6, 6.8, 7.4, 7.5])
    radial = np.hypot(px/rx, (pz-2)/rz)
    amount = (1-smoothstep(105, 111, py))*smoothstep(.45, .85, radial)
    offset = np.maximum(0, 1.035/np.maximum(radial, .01)-1)*amount
    pos[:, 0] *= 1+offset
    pos[:, 2] += (pz-2)*offset
    if style in (2, 3, 5):
        # Roll the cut edge back toward the waist above every belt.
        hem = 1-smoothstep(89., 104., py) if style == 5 else 1-smoothstep(86.9, 96., py)
        radius = np.hypot(px/10., (pz-2)/6.45)
        fit = hem*(1/np.maximum(radius, .65)-1)
        pos[:, 0] += px*fit
        pos[:, 2] += (pz-2)*fit
        pos[:, 1] -= .8*hem
        # Replace donor skirt weights at the cut with the base
        # waist interpolation. Otherwise the hem follows the hip.
        waist = py <= 95
        mix = np.clip((py[waist]-82)/13, 0., 1.)
        w = np.stack([1-mix, mix], axis=1)
        v[waist, 32:52] = 0
        v[waist, 32:40] = w.astype(">f4").view(np.uint8)
        v[waist, 48:50] = [list(palette).index(rig.by_name[name])
                           for name in ("Bip01_Spine", "Bip01_Spine1")]
    # Seat high collars below the jaw and clear the animated neck.
    if style in (1, 2, 3, 5):
        dist = np.hypot(px-.06, pz-.68)
        collar = smoothstep(112., 116., py)*(1-smoothstep(4.5, 7., dist))
        gain = collar*np.maximum(0., 4.15/np.maximum(.5, dist)-1.)
        pos[:, 0] += (px-.06)*gain
        pos[:, 2] += (pz-.68)*gain
        pos[:, 1] -= np.maximum(0., py-116.)*.54
    if style in (1, 2, 3):
        # Blend the high neckline into the narrower player throat.
        r = np.hypot(px-.06, pz-.68)
        target = np.interp(py, [113., 115., 117., 120.], [7., 4.45, 3.38, 3.28])
        gain = smoothstep(112., 116., py)*(1-smoothstep(4.8, 8., abs(px)))
        gain *= np.minimum(0., target/np.maximum(r, .01)-1.)
        pos[:, 0] += (px-.06)*gain
        pos[:, 2] += (pz-.68)*gain
    # The native arms run along X in bind space. Open both sleeve
    # rims around that axis instead of scaling from the pelvis.
    if style == 3:
        pos[:, 0] -= np.sign(px)*np.maximum(0., abs(px)-16.)*.39
    opening = smoothstep(7., 10., abs(px))*(1-smoothstep(24, 26, abs(px)))
    axis = 109. if style == 3 else 110.
    sleeve_radius = np.hypot(py-axis, pz-1.25)
    give = opening*np.maximum(0., 4.45/np.maximum(sleeve_radius, .5)-1)
    pos[:, 1] += (py-axis)*give
    pos[:, 2] += (pz-1.25)*give
    if style in (3, 5):
        # Roll the donor shoulder seam down onto the actual arm.
        cap = smoothstep(6., 10., abs(px))*smoothstep(110., 115., py)
        pos[:, 1] -= cap*np.maximum(py-112.5, 0.)*.88
        pos[:, 2] -= cap*(pz-1.25)*.16
    put_xyz(v, pos)
    if style == 5:
        # The closed dress originally met a taller donor neck. Cut
        # a continuous shallow V instead of leaving the collar suspended.
        neckline = 112.7 + .22*np.minimum(abs(pos[:, 0]), 8)
        v, faces, keep = split_trim(v, faces, neckline-pos[:, 1])
        faces = faces[keep]
    if style in (3, 5):
        # The replacement sleeve owns the cuff and the entire
        # upper arm. Leave the skirted hem of long tops intact.
        q = v[:, :12].copy().view(">f4")
        # Keep the full side panel below the armpit. Only shorten
        # the loose strap on the crown, where the new sleeve meets it.
        reach = 13.-3.9*smoothstep(110., 113., q[:, 1])
        v, faces, keep = split_trim(v, faces, np.maximum(reach-abs(q[:, 0]), 99.-q[:, 1]))
        faces = faces[keep]
    if len(faces):
        faces = fit_sleeves(v, palette, faces, base[0], skin, style != 0)
    cx, cy, _ = v[:, :12].copy().view(">f4").T
    distance = [89-cy, cy-114, cy-113, abs(cx)-19, 97.5-cy, 89.5-cy][style]
    v, faces, accent = split_trim(v, faces, distance)
    output["top"] = surface(v, palette, faces, wear, line, accent, width=.075)
    image = rgba(atlas)
    light = image[:, :, :3].mean(2)
    def swatch_uv(level):
        # Prefer broad interior areas over filtering across an atlas seam.
        score = np.abs(light-level) + (image[:, :, 3] < 255)*255
        score = sum(np.roll(score, (dx, dy), (0, 1)) for dx in range(-2, 3) for dy in range(-2, 3))
        i, j = np.unravel_index(score.argmin(), score.shape)
        return ((j+.5)/image.shape[1], (i+.5)/image.shape[0])

    if style in (3, 5):
        arm, inner, bones, draws = base[0]
        length = 23.9 if style == 3 else 16.2
        lining = inner.copy()
        normals = inner[:, 16:22].copy().view(">i2").astype(float)/32767
        ax = abs(arm.positions[:, 0])
        flare = smoothstep(13, length, ax)*(1.9 if style == 3 else .65)
        crown = smoothstep(106., 112., arm.positions[:, 1])*smoothstep(5., 9., ax)
        crown *= 1-smoothstep(12., 16., ax)
        fitted = arm.positions+normals*(.58+flare[:, None])
        fitted[:, 1] += 1.25*crown
        put_xyz(lining, fitted)
        lining[:, 24:32] = np.asarray(swatch_uv(160), dtype=">f4").view(np.uint8)
        sleeve = draws[0][1]
        # The bent bind-pose fingers share X with the upper arm.
        sleeve = sleeve[arm.positions[sleeve, 2].max(1) < 10]
        lining, f, keep = split_trim(lining, sleeve, ax-5.7)
        x = abs(lining[:, :12].copy().view(">f4")[:, 0])
        lining, f, keep = split_trim(lining, f[keep], length-x)
        x = abs(lining[:, :12].copy().view(">f4")[:, 0])
        lining, f, accent = split_trim(lining, f[keep], x-(length-1.4))
        fit_sleeves(lining, bones, f, base[0], skin, False)
        output["top"] += surface(lining, bones, f, wear, line, accent, width=.05)
    output["shoes"] = donor_shoes(vertices, palette, np.concatenate(shoes), style, wear, line)
    output["bottom"] = donor_bottom(vertices, palette, bottoms, style, wear, line, rig)
    # The original outline shell is an inverted black hull. At open hems,
    # collars and sleeves give the inner face its own fabric instead.
    for mesh, _, _, draws in output["top"]:
        if mesh.kind != 0x187:
            continue
        material, faces = draws[0]
        draws[0] = (material, np.concatenate([faces, faces[:, ::-1]]))
        mesh.accent = np.tile(mesh.accent, 2)
    return output


def anchor_hair(actor, groups, full):
    """Embed the root into the scalp while leaving the outer swing untouched."""
    if actor not in ("runo", "julie"):
        return groups
    meshes, rig, materials, bindings = full
    hair = next(i for i, mat in enumerate(materials) if binding_for(mat, bindings).endswith("_hair"))
    line = next(i for i, mat in enumerate(materials) if binding_for(mat, bindings) == "outline")
    output = []
    for mesh, vertices, palette, draws in groups:
        xyz = mesh.positions.copy()
        for f in islands(xyz, np.concatenate([t for _, t in draws])):
            ids = np.unique(f)
            bones = {rig.names[i] for i in palette[mesh.indices[ids][mesh.weights[ids] > 0]]}
            if not bones.intersection({"Bip01_hair_L", "Bip01_hair_R", "Bip01_Ponytail_1"}):
                continue
            if xyz[ids, 1].max() < 137:
                continue
            side = np.sign(xyz[ids, 0].mean())
            if actor == "runo":
                pivot, delta = [side*12, 140, -7], [-side*3.6, -1.45, 2.25]
            else:
                pivot, delta = [6, 144, -7], [-2.4, -2.85, 2.7]
            distance = np.linalg.norm(xyz[ids]-pivot, axis=1)
            blend = np.clip((19-distance)/13, 0, 1)
            xyz[ids] += np.outer(blend*blend*(3-2*blend), delta)
        v = vertices.copy()
        put_xyz(v, xyz)
        output.append((mesh, v, palette, draws))
    # The authored hair bands were classified as clothing and discarded.
    # Retain their own weights, using an opaque dark swatch in the hair bank.
    mesh, v, palette, draws = meshes[0]
    for j, t in draws:
        if not binding_for(materials[j], bindings).endswith("_wear"):
            continue
        for f in islands(mesh.positions, t):
            points = mesh.positions[f]
            if points[:, :, 1].min() < 130:
                continue
            xyz = mesh.positions.copy()
            offset = ([-np.sign(points[:, :, 0].mean())*1.25, -.7, .9] if actor == "runo"
                      else [-1.1, -1.35, 1.35])
            xyz += offset
            band = v.copy()
            put_xyz(band, xyz)
            uv = (.811, .469) if actor == "runo" else (.907, .974)
            band[:, 24:32] = np.asarray(uv, dtype=">f4").view(np.uint8)
            output += surface(band, palette, f, hair, line, width=.08)
    return output
