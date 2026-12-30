#!/usr/bin/env python3
"""Build Alpha Hydranoid (sp=67, store slot 39) D00 overlay from Alpha.obj + Dual Hydranoid rig.

Run with Blender 5.3 headless:
  blender --background --python tools/build_alpha_hydranoid.py
  Append -- --sphere-json <alpha_hydranoid_sphere_export.json> to refresh
  the head and foot colors of an Alpha sphere. Add --sphere-only to skip combat.
"""
from __future__ import annotations

import hashlib
import json
import math
import struct
import sys
from pathlib import Path

import bpy
from mathutils import Vector
from mathutils.kdtree import KDTree

REPO = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO / "tools"))
sys.path.insert(0, str(REPO / "tools" / "female_mc_v2"))

from build_naga_assets import (  # noqa: E402
    compress_segs,
    decompress_segs,
    encode_dxt5_rgba,
    parse_d00_bin,
    read_d00_entry,
)
import export_mc_base as base  # noqa: E402
import export_v2_overlay as evo  # noqa: E402
import alpha_hydranoid_motion as motion

SRC_DIR = REPO / "360-data" / "Alpha Hydranid mod"
USRDIR = REPO / "game" / "PS3_GAME" / "USRDIR"
OUT_DIR = REPO / "mods" / "alpha-hydranoid"

# Dual Hydranoid (sp=14) source entries -> unused Manion_DA (5385..5390) target entries for sp=67
DUAL_TO_ALPHA_MODELS = [
    (127, 5385, "bakugan/56_Manion_DA_1.bin"),
    (128, 5386, "bakugan/56_Manion_DA_2.bin"),
    (129, 5387, "bakugan/56_Manion_DA_P_1.bin"),
    (130, 5388, "bakugan/56_Manion_DA_P_2.bin"),
    (131, 5389, "bakugan/56_Manion_DA_U_1.bin"),
    (132, 5390, "bakugan/56_Manion_DA_U_2.bin"),
]

# Attribute order in game: FI=0(Pyrus), WA=1(Aquos), EA=2(Subterra), LI=3(Haos), DA=4(Darkus), WI=5(Ventus)
ATTRS = [
    (0, "FI", "pyrus.webp", 4018),
    (1, "WA", "aquos.webp", 4019),
    (2, "EA", "subterra.webp", 4020),
    (3, "LI", "haos.webp", 4021),
    (4, "DA", "darkus.webp", 4022),
    (5, "WI", "ventus.webp", 4023),
]
PACK_67_IDX = 3600

ALPHA_SCALE = 14.0


def load_image_rgba(path: Path, dst_w: int, dst_h: int) -> bytearray:
    """Load any image via Blender Image API and resize to (dst_w, dst_h) top-to-bottom RGBA."""
    img = bpy.data.images.load(str(path), check_existing=False)
    img.scale(dst_w, dst_h)
    # Blender stores pixels bottom-to-top as float RGBA
    px = list(img.pixels)
    bpy.data.images.remove(img)
    out = bytearray(dst_w * dst_h * 4)
    for y in range(dst_h):
        src_row = (dst_h - 1 - y) * dst_w * 4
        dst_row = y * dst_w * 4
        for x in range(dst_w * 4):
            v = px[src_row + x]
            out[dst_row + x] = 0 if v <= 0.0 else (255 if v >= 1.0 else int(v * 255.0 + 0.5))
    return out


def load_dual_reference(d00_entries: list) -> tuple[list[dict], list[tuple[float, float, float]], list[list[tuple[str, float]]]]:
    """Extract Dual Hydranoid's 81-bone PTR and rest-pose skinned vertices from 132."""
    dec = decompress_segs(read_d00_entry(USRDIR / "D00.ARC", d00_entries, 132))
    o6, _ = struct.unpack_from(">II", dec, 4 + 8 * 6)
    secs = base.read_sections(dec, o6)
    ptr = base.parse_ptr(secs[b"PTR\x01"])
    res = base.visible_surfaces(secs)
    surfs = res[0] if isinstance(res, tuple) else res
    canon = {n["name"]: i for i, n in enumerate(ptr)}

    ref_pos: list[tuple[float, float, float]] = []
    ref_weights: list[list[tuple[str, float]]] = []
    for s in surfs:
        if "line" in s["name"].lower():
            continue
        positions, _normals, _uvs, weights, joints, _pnames, _pcanon = base.parse_surface_vertices(s, ptr, canon, len(ptr))
        for p, j4, w4 in zip(positions, joints, weights):
            wl = []
            for j, w in zip(j4, w4):
                if w > 1e-4 and 0 <= j < len(ptr) and ptr[j]["name"]:
                    wl.append((ptr[j]["name"], float(w)))
            if wl:
                ref_pos.append((float(p[0]), float(p[1]), float(p[2])))
                ref_weights.append(wl)
    return ptr, ref_pos, ref_weights


WING_OBJECTS = {"Plane.001", "Plane.002", "Plane.003", "Plane.004", "Plane.005", "Plane.006"}


def make_wing_texture_rgba(out_png: Path, size: int = 512) -> bytearray:
    """Paint the creator's clean Darkus wing texture (slate-navy + stepped mecha seam + magenta trapezoid)."""
    from PIL import Image, ImageDraw

    ss = size * 2
    img = Image.new("RGBA", (ss, ss), (44, 58, 99, 255))  # dark slate-navy armor matching body
    draw = ImageDraw.Draw(img)

    # Helper: convert OBJ/Blender UV (u, v_bot) -> top-down pixel coords
    def pt(u: float, v_bot: float) -> tuple[float, float]:
        return (u * (ss - 1), (1.0 - v_bot) * (ss - 1))

    # Subtle darker navy armor bevel along the top/outer leading edge
    draw.polygon(
        [pt(0.0, 0.50), pt(0.50, 0.80), pt(0.86, 0.68), pt(1.0, 0.22),
         pt(0.95, 0.22), pt(0.82, 0.62), pt(0.49, 0.74), pt(0.0, 0.47)],
        fill=(34, 46, 82, 255),
    )

    # Magenta-purple trapezoid accent along outer leading region (matches creator's render)
    trap = [pt(0.60, 0.68), pt(0.87, 0.59), pt(0.98, 0.23), pt(0.75, 0.44)]
    draw.polygon(trap, fill=(130, 52, 134, 255), outline=(168, 76, 168, 255), width=6)

    # Crisp black stepped mechanical panel line running across the wing plate
    seam = [
        pt(0.46, 0.80),
        pt(0.36, 0.56),
        pt(0.42, 0.52),
        pt(0.33, 0.36),
        pt(0.24, 0.32),
    ]
    draw.line(seam, fill=(16, 20, 32, 255), width=10, joint="curve")
    # Secondary inner shoulder panel line
    draw.line([pt(0.0, 0.48), pt(0.36, 0.56)], fill=(20, 26, 44, 255), width=6)

    img = img.resize((size, size), Image.Resampling.LANCZOS)
    img.save(out_png)
    return bytearray(img.tobytes())


def _round_wing_plane(
    obj_name: str,
    polys: list[list[tuple[int, int, int]]],
    raw_v: list[tuple[float, float, float]],
    raw_vt: list[tuple[float, float]],
    cx: float,
    ymin: float,
    verts: list[dict],
    tris: list[tuple[int, int, int, int]],
) -> None:
    """Keep creator's exact Plane.001..006 wing, rounding its top arch & beveling the flat rim into a sleek oval."""
    import bmesh

    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.new("UVMap")
    bm_v: dict[int, bmesh.types.BMVert] = {}

    def get_bv(vi: int) -> bmesh.types.BMVert:
        v = bm_v.get(vi)
        if v is None:
            x, y, z = raw_v[vi]
            v = bm.verts.new(((x - cx) * ALPHA_SCALE, (y - ymin) * ALPHA_SCALE, z * ALPHA_SCALE))
            bm_v[vi] = v
        return v

    for poly in polys:
        bvs = [get_bv(vi) for vi, _, _ in poly]
        try:
            f = bm.faces.new(bvs)
            for lp, (_, ti, _) in zip(f.loops, poly):
                lp[uv_layer].uv = raw_vt[ti] if 0 <= ti < len(raw_vt) else (0.5, 0.5)
        except ValueError:
            pass

    bm.verts.ensure_lookup_table()
    bm.edges.ensure_lookup_table()
    bm.faces.ensure_lookup_table()

    # Broaden each plate across its chord, preserving the shoulder attachment.
    tier = (int(obj_name[-1]) - 1) % 3
    for v in bm.verts:
        span = max(0., (abs(v.co.x) - 18.) / 105.)
        mid = 91. + (46., 10., -31.)[tier] * span
        v.co.y += .22 * (v.co.y - mid) + (7., 0., -4.)[tier] * span
    bm.normal_update()
    # 1. Round the sharp top-arch vertical corner edges (connecting front/back faces at the upper bend)
    # The two large faces (6-gons) are front & back; short edges connecting them are the rim struts.
    big_faces = sorted(bm.faces, key=lambda f: f.calc_area(), reverse=True)[:2]
    big_verts = [set(f.verts) for f in big_faces]
    strut_edges = [
        e for e in bm.edges
        if (e.verts[0] in big_verts[0] and e.verts[1] in big_verts[1])
        or (e.verts[1] in big_verts[0] and e.verts[0] in big_verts[1])
    ]
    # Round the 2 upper-arch struts (highest average Y) into a smooth semicircular curve
    arch_struts = sorted(strut_edges, key=lambda e: 0.5 * (e.verts[0].co.y + e.verts[1].co.y), reverse=True)[:2]
    if arch_struts:
        bmesh.ops.bevel(
            bm,
            geom=arch_struts,
            offset=16.0,
            offset_type="OFFSET",
            segments=4,
            profile=0.5,
            affect="EDGES",
            clamp_overlap=True,
        )

    # 2. Give the wing plate real 3D convex armored volume (domed front & back shell + thick rounded oval rim)
    bm.faces.ensure_lookup_table()
    big_faces = sorted(bm.faces, key=lambda f: f.calc_area(), reverse=True)[:2]
    # Thicken the core slab (tapering to 0 at the outer wingtip so the tip stays razor-sharp)
    max_abs_x = max(abs(v.co.x) for v in bm.verts) or 1.0
    for f in big_faces:
        fn = f.normal.copy()
        for v in f.verts:
            taper = max(0.05, 1.0 - max(0.0, (abs(v.co.x) / max_abs_x - 0.55) / 0.45))
            v.co += fn * (4.7 * taper)

    # Inset front & back faces with outward depth to create a bold convex domed 3D surface
    inset_res = bmesh.ops.inset_individual(
        bm,
        faces=big_faces,
        thickness=12.0,
        depth=7.5,
        use_even_offset=True,
        use_interpolate=True,
    )
    # Soften the inner dome ridge + round the outer perimeter into a smooth oval cross-section
    bm.faces.ensure_lookup_table()
    big_faces = sorted(bm.faces, key=lambda f: f.calc_area(), reverse=True)[:2]
    dome_edges = list({e for f in big_faces for e in f.edges})
    rim_edges = list({e for f in inset_res["faces"] for e in f.edges if e not in dome_edges})
    if dome_edges:
        bmesh.ops.bevel(
            bm, geom=dome_edges, offset=5.0, offset_type="OFFSET",
            segments=3, profile=0.5, affect="EDGES", clamp_overlap=True,
        )
    rim_edges = [e for e in rim_edges if e.is_valid]
    if rim_edges:
        bmesh.ops.bevel(
            bm, geom=rim_edges, offset=3.8, offset_type="OFFSET",
            segments=3, profile=0.5, affect="EDGES", clamp_overlap=True,
        )

    bmesh.ops.triangulate(bm, faces=bm.faces)
    bm.normal_update()

    # Export with smooth vertex normals so the oval rim and curved arch shade cleanly
    base_idx = len(verts)
    for f in bm.faces:
        tri_idx = []
        for lp in f.loops:
            v = lp.vert
            n = v.normal if v.normal.length > 1e-6 else f.normal
            u, vv = lp[uv_layer].uv
            tri_idx.append(len(verts))
            verts.append({
                "pos": (float(v.co.x), float(v.co.y), float(v.co.z)),
                "norm": (float(n.x), float(n.y), float(n.z)),
                "uv": (float(u), float(vv)),
                "weights": [],
                "obj": obj_name,
            })
        if len(tri_idx) == 3:
            tris.append((tri_idx[0], tri_idx[1], tri_idx[2], 1))
    bm.free()


def parse_alpha_obj(obj_path: Path) -> tuple[list[dict], list[tuple[int, int, int, int]]]:
    """Parse Alpha.obj directly in Y-up game space, scale and center to Dual Hydranoid."""
    raw_v: list[tuple[float, float, float]] = []
    raw_vt: list[tuple[float, float]] = []
    raw_vn: list[tuple[float, float, float]] = []
    faces: list[tuple[str, list[tuple[int, int, int]]]] = []
    cur_obj = "default"

    with obj_path.open("r", encoding="utf-8", errors="ignore") as f:
        for line in f:
            if line.startswith("o "):
                cur_obj = line[2:].strip()
            elif line.startswith("v "):
                p = line.split()
                raw_v.append((float(p[1]), float(p[2]), float(p[3])))
            elif line.startswith("vt "):
                p = line.split()
                raw_vt.append((float(p[1]), float(p[2])))
            elif line.startswith("vn "):
                p = line.split()
                raw_vn.append((float(p[1]), float(p[2]), float(p[3])))
            elif line.startswith("f "):
                toks = line.split()[1:]
                poly = []
                for t in toks:
                    parts = t.split("/")
                    vi = int(parts[0]) - 1
                    ti = int(parts[1]) - 1 if len(parts) > 1 and parts[1] else -1
                    ni = int(parts[2]) - 1 if len(parts) > 2 and parts[2] else -1
                    poly.append((vi, ti, ni))
                if len(poly) >= 3:
                    faces.append((cur_obj, poly))

    xs = [p[0] for p in raw_v]
    ys = [p[1] for p in raw_v]
    cx = 0.5 * (min(xs) + max(xs))
    ymin = min(ys)

    # Deduplicate (obj, vi, ti, ni) corners into indexed vertex list
    vmap: dict[tuple[str, int, int, int], int] = {}
    verts: list[dict] = []
    tris: list[tuple[int, int, int, int]] = []

    def get_vert(obj_name: str, key: tuple[int, int, int]) -> int:
        full_key = (obj_name, key[0], key[1], key[2])
        idx = vmap.get(full_key)
        if idx is not None:
            return idx
        vi, ti, ni = key
        x, y, z = raw_v[vi]
        px = (x - cx) * ALPHA_SCALE
        py = (y - ymin) * ALPHA_SCALE
        pz = z * ALPHA_SCALE
        if 0 <= ni < len(raw_vn):
            nx, ny, nz = raw_vn[ni]
            ln = math.sqrt(nx * nx + ny * ny + nz * nz)
            if ln > 1e-6:
                nx, ny, nz = nx / ln, ny / ln, nz / ln
            else:
                nx, ny, nz = 0.0, 1.0, 0.0
        else:
            nx, ny, nz = 0.0, 1.0, 0.0
        if 0 <= ti < len(raw_vt):
            u, v = raw_vt[ti]
        else:
            u, v = 0.5, 0.5
        idx = len(verts)
        vmap[full_key] = idx
        verts.append({"pos": (px, py, pz), "norm": (nx, ny, nz), "uv": (u, v), "weights": [], "obj": obj_name})
        return idx

    wing_polys: dict[str, list[list[tuple[int, int, int]]]] = {}
    for obj_name, poly in faces:
        if obj_name in WING_OBJECTS:
            wing_polys.setdefault(obj_name, []).append(poly)
            continue
        i0 = get_vert(obj_name, poly[0])
        for k in range(1, len(poly) - 1):
            i1 = get_vert(obj_name, poly[k])
            i2 = get_vert(obj_name, poly[k + 1])
            if i0 != i1 and i1 != i2 and i2 != i0:
                tris.append((i0, i1, i2, 0))

    for wname in sorted(wing_polys):
        _round_wing_plane(wname, wing_polys[wname], raw_v, raw_vt, cx, ymin, verts, tris)

    return verts, tris


def _chain_weights(chain: list[str], t: float) -> list[tuple[str, float]]:
    t = max(0.0, min(1.0, t)) * (len(chain) - 1)
    i = min(len(chain) - 2, int(t))
    f = t - i
    if f < 1e-3:
        return [(chain[i], 1.0)]
    if f > 1.0 - 1e-3:
        return [(chain[i + 1], 1.0)]
    return [(chain[i], 1.0 - f), (chain[i + 1], f)]


def assign_weights(
    verts: list[dict],
    ref_pos: list[tuple[float, float, float]],
    ref_weights: list[list[tuple[str, float]]],
) -> None:
    """Anatomical per-object skinning on Dual Hydranoid's 81-bone rig (zero wing/neck/tail tearing)."""
    # Build body/arm/leg-only KDTree (exclude heads, necks, jaws, throats, tails so they never bleed into torso/arms)
    excl_tokens = ("Neck", "Head", "jaw", "Throat", "Tail")
    body_ref_pos: list[tuple[float, float, float]] = []
    body_ref_w: list[list[tuple[str, float]]] = []
    for p, wl in zip(ref_pos, ref_weights):
        filt = [(b, w) for b, w in wl if not any(tok in b for tok in excl_tokens)]
        if filt:
            s = sum(w for _, w in filt)
            body_ref_pos.append(p)
            body_ref_w.append([(b, w / s) for b, w in filt])

    kd = KDTree(len(body_ref_pos))
    for i, p in enumerate(body_ref_pos):
        kd.insert(Vector(p), i)
    kd.balance()

    left_wing = {"Plane.001", "Plane.002", "Plane.003"}
    right_wing = {"Plane.004", "Plane.005", "Plane.006"}
    head_c = {"Mesh_0055.rip.018", "Mesh_0057.rip.009", "Mesh_0059.rip.007"}
    neck_c = {"Mesh_0055.rip.015", "Mesh_0057.rip.006"}
    head_l = {"Mesh_0055.rip.016", "Mesh_0057.rip.007", "Mesh_0059.rip.005"}
    neck_l = {"Mesh_0055.rip.013", "Mesh_0057.rip.004"}
    head_r = {"Mesh_0055.rip.020", "Mesh_0057.rip.011", "Mesh_0059.rip.010"}
    neck_r = {"Mesh_0055.rip.014", "Mesh_0057.rip.005"}
    chest_saw = {"Mesh_0055.rip.004", "Mesh_0055.rip.005", "Mesh_0055.rip.006"}
    shoulder_spikes = {"Mesh_0055.rip.008", "Mesh_0055.rip.009", "Mesh_0055.rip.010"}
    tail_l_chain = ["Bip01_Tail_L", "Bip01_Tail_L02", "Bip01_Tail_L03", "Bip01_Tail_L04", "Bip01_Tail_L05", "Bip01_Tail_L06"]
    tail_r_chain = ["Bip01_Tail_R", "Bip01_Tail_R02", "Bip01_Tail_R03", "Bip01_Tail_R04", "Bip01_Tail_R05", "Bip01_Tail_R06"]

    for vd in verts:
        px, py, pz = vd["pos"]
        obj = vd.get("obj", "")

        if obj in left_wing:
            vd["weights"] = [("Bip01_Spine1", 0.65), ("Bip01_L_Clavicle", 0.35)]
            continue
        if obj in right_wing:
            vd["weights"] = [("Bip01_Spine1", 0.65), ("Bip01_R_Clavicle", 0.35)]
            continue
        if obj in head_c:
            vd["weights"] = [("Bip01_Head", 1.0)]
            continue
        if obj in neck_c:
            vd["weights"] = _chain_weights(["Bip01_Spine1", "Bip01_Neck", "Bip01_Head"], (py - 84.0) / 42.0)
            continue
        if obj in head_l:
            vd["weights"] = [("Bip01_Head_L", 1.0)]
            continue
        if obj in neck_l:
            vd["weights"] = _chain_weights(["Bip01_Neck_L", "Bip01_Neck_L02", "Bip01_Neck_L03", "Bip01_Head_L"], (pz - 18.0) / 37.0)
            continue
        if obj in head_r:
            vd["weights"] = [("Bip01_Head_R", 1.0)]
            continue
        if obj in neck_r:
            vd["weights"] = _chain_weights(["Bip01_Neck_R", "Bip01_Neck_R02", "Bip01_Neck_R03", "Bip01_Head_R"], (pz - 18.0) / 35.0)
            continue
        if obj in chest_saw:
            t = max(0.0, min(1.0, (py - 45.0) / 35.0))
            vd["weights"] = [("Bip01_Spine1", 0.3 + 0.7 * t), ("Bip01_Spine", 0.7 * (1.0 - t))]
            continue
        if obj in shoulder_spikes:
            vd["weights"] = [("Bip01_Spine1", 1.0)]
            continue
        if obj == "Mesh_0055.rip.011":
            vd["weights"] = [("Bip01_R_Foot", 1.0)]
            continue
        if obj == "Mesh_0055.rip.012":
            vd["weights"] = [("Bip01_L_Foot", 1.0)]
            continue
        if obj in ("Mesh_0055.rip.003", "Mesh_0057.rip.002", "Mesh_0057.rip.003") or pz < -24.0:
            # Smooth tail curve along distance from pelvis (0, 35, -15) so tail blades stay welded
            d = math.sqrt((py - 35.0) ** 2 + (pz + 15.0) ** 2)
            chain = tail_l_chain if px >= 0.0 else tail_r_chain
            vd["weights"] = _chain_weights(chain, (d - 10.0) / 135.0)
            continue

        # Body, arms, and legs: KDTree against body/arm/leg-only Dual Hydranoid vertices
        agg: dict[str, float] = {}
        for _co, idx, dist in kd.find_n(Vector((px, py, pz)), 4):
            inv = 1.0 / (dist + 1.0)
            for bname, w in body_ref_w[idx]:
                agg[bname] = agg.get(bname, 0.0) + w * inv
        top = sorted(agg.items(), key=lambda x: -x[1])[:4]
        tot = sum(w for _, w in top) or 1.0
        vd["weights"] = [(b, w / tot) for b, w in top]


def split_tris_by_bone_limit(
    verts: list[dict],
    tris: list[tuple[int, int, int, int]],
    max_bones: int = 26,
) -> list[list[tuple[int, int, int, int]]]:
    """Partition triangles into groups whose bone palette never exceeds PS3 RSX's ~32-bone limit."""
    upper_tokens = ("Neck", "Head", "Arm", "Hand", "Finger", "jaw", "Throat")
    buckets: list[list[tuple[int, int, int, int]]] = [[], []]
    for tri in tris:
        bset = {b for vi in tri[:3] for b, _ in verts[vi]["weights"]}
        is_upper = any(any(tok in b for tok in upper_tokens) for b in bset)
        buckets[1 if is_upper else 0].append(tri)

    groups: list[list[tuple[int, int, int, int]]] = []
    for btris in buckets:
        cur_tris: list[tuple[int, int, int, int]] = []
        cur_bones: set[str] = set()
        for tri in btris:
            tb = {b for vi in tri[:3] for b, _ in verts[vi]["weights"]}
            if cur_tris and len(cur_bones | tb) > max_bones:
                groups.append(cur_tris)
                cur_tris = [tri]
                cur_bones = set(tb)
            else:
                cur_tris.append(tri)
                cur_bones |= tb
        if cur_tris:
            groups.append(cur_tris)
    return groups


def _compact_subset(
    verts: list[dict], tris: list[tuple[int, int, int, int]]
) -> tuple[list[dict], dict[int, list[tuple[int, int, int]]], list[tuple[int, int, int]]]:
    """Remap triangle indices to only the vertices used by this PME group and flip V to PS3 top-down UV."""
    remap: dict[int, int] = {}
    sub_verts: list[dict] = []
    by_mat: dict[int, list[tuple[int, int, int]]] = {}
    all_t: list[tuple[int, int, int]] = []
    for a, b, c, m in tris:
        out = []
        for vi in (a, b, c):
            ni = remap.get(vi)
            if ni is None:
                ni = len(sub_verts)
                remap[vi] = ni
                vd = verts[vi]
                sub_verts.append({**vd, "uv": (vd["uv"][0], 1.0 - vd["uv"][1])})
            out.append(ni)
        t3 = (out[0], out[1], out[2])
        by_mat.setdefault(m, []).append(t3)
        all_t.append(t3)
    return sub_verts, by_mat, all_t


def rebuild_alpha_main_pmd(template_pmd: bytes, verts: list[dict], tris: list[tuple[int, int, int, int]], bone_parents: dict[str, str | None]) -> bytes:
    """Replace Dual Hydranoid's monster PME records with Alpha Hydranoid (<=26 bones per PME record)."""
    secs = list(evo.pmd_sections(template_pmd))
    ptr_recs = next(recs for _, m, recs, _ in secs if m == b"PTR\x01")
    pma_recs = next(recs for _, m, recs, _ in secs if m == b"PMA\x01")
    ptr_names = [r[12:44].split(b"\0", 1)[0].decode("ascii", "replace") for r in ptr_recs]
    ptr_by_name = {n: i for i, n in enumerate(ptr_names) if n}
    fallback_idx = ptr_by_name.get("Bip01_Spine1", 9)
    out_mat_idx = len(pma_recs) - 1  # paMaterial4 = toon outline

    used_bones: set[int] = set()
    built_pme_table = None
    tri_groups = split_tris_by_bone_limit(verts, tris, max_bones=26)

    for p, magic, recs, _ in secs:
        if magic != b"PME\x01":
            continue
        surf_tpls = [r for r in recs if evo.u32(r, 0x40) == 0x187]
        out_tpls = [r for r in recs if evo.u32(r, 0x40) == 0x181]
        new_recs = []
        pal_sizes = []
        for gi, gtris in enumerate(tri_groups):
            sub_v, sub_by_mat, sub_all = _compact_subset(verts, gtris)
            s_tpl = surf_tpls[min(gi, len(surf_tpls) - 1)]
            s_rec, s_pal = evo.build_pme_record(
                s_tpl, sub_v, sub_by_mat, ptr_by_name, bone_parents, fallback_idx, "surface"
            )
            assert len(s_pal) <= 28, f"PME surface group {gi} bone palette overflow: {len(s_pal)}"
            pal_sizes.append(len(s_pal))
            used_bones.update(s_pal)
            new_recs.append(s_rec)
            if out_tpls:
                o_tpl = out_tpls[min(gi, len(out_tpls) - 1)]
                o_rec, o_pal = evo.build_pme_record(
                    o_tpl, sub_v, {out_mat_idx: sub_all}, ptr_by_name, bone_parents, fallback_idx, "outline_181", 0.35
                )
                assert len(o_pal) <= 28, f"PME outline group {gi} bone palette overflow: {len(o_pal)}"
                used_bones.update(o_pal)
                new_recs.append(o_rec)
        print(f"[alpha] built {len(tri_groups)} PME groups (palettes={pal_sizes}, records={len(new_recs)}, total bones={len(used_bones)})")
        built_pme_table = evo.encode_table(template_pmd[p:p + 32], new_recs)

    patched_ptrs = evo.patch_ptr_inv_bind(ptr_recs, used_bones)
    result = bytearray(template_pmd[:evo.u32(template_pmd, 8)])
    for p, magic, _, end in secs:
        if magic == b"PTR\x01":
            result.extend(evo.encode_table(template_pmd[p:p + 32], patched_ptrs))
        elif magic == b"PME\x01":
            result.extend(built_pme_table)
        else:
            result.extend(template_pmd[p:end])
    while len(result) % 16:
        result.append(0)
    return bytes(result)


def rebuild_alpha_shadow_pmd(template_pmd: bytes, verts: list[dict], tris: list[tuple[int, int, int, int]], bone_parents: dict[str, str | None]) -> bytes:
    """Replace Dual Hydranoid's shadow PME (0x181) with Alpha Hydranoid (<=26 bones per PME record)."""
    secs = list(evo.pmd_sections(template_pmd))
    ptr_recs = next(recs for _, m, recs, _ in secs if m == b"PTR\x01")
    ptr_names = [r[12:44].split(b"\0", 1)[0].decode("ascii", "replace") for r in ptr_recs]
    ptr_by_name = {n: i for i, n in enumerate(ptr_names) if n}
    fallback_idx = ptr_by_name.get("Bip01_Spine1", 9)

    used_bones: set[int] = set()
    built_pme_table = None
    tri_groups = split_tris_by_bone_limit(verts, tris, max_bones=26)
    for p, magic, recs, _ in secs:
        if magic != b"PME\x01":
            continue
        desc = evo.u32(recs[0], 0x40)
        mode = "outline_181" if desc == 0x181 else "shadow_183"
        new_recs = []
        for gi, gtris in enumerate(tri_groups):
            sub_v, _sub_by_mat, sub_all = _compact_subset(verts, gtris)
            tpl = recs[min(gi, len(recs) - 1)]
            rec, pal = evo.build_pme_record(
                tpl, sub_v, {0: sub_all}, ptr_by_name, bone_parents, fallback_idx, mode, 0.0
            )
            assert len(pal) <= 28, f"Shadow PME group {gi} bone palette overflow: {len(pal)}"
            used_bones.update(pal)
            new_recs.append(rec)
        built_pme_table = evo.encode_table(template_pmd[p:p + 32], new_recs)

    patched_ptrs = evo.patch_ptr_inv_bind(ptr_recs, used_bones)
    result = bytearray(template_pmd[:evo.u32(template_pmd, 8)])
    for p, magic, _, end in secs:
        if magic == b"PTR\x01":
            result.extend(evo.encode_table(template_pmd[p:p + 32], patched_ptrs))
        elif magic == b"PME\x01":
            result.extend(built_pme_table)
        else:
            result.extend(template_pmd[p:end])
    while len(result) % 16:
        result.append(0)
    return bytes(result)


def render_portraits_and_qa(verts: list[dict], tris: list[tuple[int, int, int, int]], out_dir: Path) -> dict[str, dict[str, bytearray]]:
    """Render clean transparent 3D portraits for all 6 attributes + a QA preview PNG."""
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_WORKBENCH"
    scene.display.shading.light = "STUDIO"
    scene.display.shading.color_type = "TEXTURE"
    scene.render.film_transparent = True
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"

    # Build Blender mesh in Z-up: (x, -z, y) from game Y-up
    mesh = bpy.data.meshes.new("AlphaHydranoid")
    b_verts = [(v["pos"][0], -v["pos"][2], v["pos"][1]) for v in verts]
    b_faces = [(a, b, c) for a, b, c, _ in tris]
    mesh.from_pydata(b_verts, [], b_faces)
    uv_layer = mesh.uv_layers.new(name="UVMap")
    for poly in mesh.polygons:
        for li in poly.loop_indices:
            vi = mesh.loops[li].vertex_index
            u, v = verts[vi]["uv"]
            uv_layer.data[li].uv = (u, v)
    mesh.update()

    obj = bpy.data.objects.new("AlphaHydranoid", mesh)
    scene.collection.objects.link(obj)
    mat = bpy.data.materials.new("AlphaMat")
    mat.use_nodes = True
    nt = mat.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    tex_node = nt.nodes.new("ShaderNodeTexImage")
    nt.links.new(tex_node.outputs["Color"], bsdf.inputs["Base Color"])
    obj.data.materials.append(mat)

    cam_data = bpy.data.cameras.new("Cam")
    cam_data.lens = 50.0
    cam = bpy.data.objects.new("Cam", cam_data)
    scene.collection.objects.link(cam)
    scene.camera = cam

    def aim_cam(loc: tuple[float, float, float], target: tuple[float, float, float]) -> None:
        cam.location = Vector(loc)
        direction = Vector(target) - cam.location
        cam.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()

    portraits: dict[str, dict[str, bytearray]] = {}
    tmp_png = out_dir / "_tmp_render.png"

    for _attr_i, code, webp_name, _d00_idx in ATTRS:
        img = bpy.data.images.load(str(SRC_DIR / webp_name), check_existing=False)
        tex_node.image = img
        portraits[code] = {}

        # 136x136 icon (3/4 heroic view of heads + chest)
        aim_cam((95.0, -240.0, 125.0), (0.0, -20.0, 95.0))
        scene.render.resolution_x, scene.render.resolution_y = 136, 136
        scene.render.filepath = str(tmp_png)
        bpy.ops.render.render(write_still=True)
        portraits[code]["icon"] = load_image_rgba(tmp_png, 136, 136)

        # 228x300 tall portrait (full body 3/4)
        aim_cam((110.0, -340.0, 115.0), (0.0, -10.0, 82.0))
        scene.render.resolution_x, scene.render.resolution_y = 228, 300
        bpy.ops.render.render(write_still=True)
        portraits[code]["tall"] = load_image_rgba(tmp_png, 228, 300)

        # 204x120 wide banner (close-up of all 3 heads)
        aim_cam((55.0, -210.0, 135.0), (0.0, -25.0, 118.0))
        scene.render.resolution_x, scene.render.resolution_y = 204, 120
        bpy.ops.render.render(write_still=True)
        portraits[code]["wide"] = load_image_rgba(tmp_png, 204, 120)

        if code == "DA":
            scene.render.film_transparent = False
            scene.render.resolution_x, scene.render.resolution_y = 512, 512
            aim_cam((120.0, -350.0, 120.0), (0.0, -10.0, 80.0))
            scene.render.filepath = str(out_dir / "qa_preview_darkus.png")
            bpy.ops.render.render(write_still=True)
            scene.render.film_transparent = True

        bpy.data.images.remove(img)

    if tmp_png.exists():
        tmp_png.unlink()
    return portraits


def patch_par_portraits(template_par: bytes, slots: dict[int, tuple[bytearray, int, int]]) -> bytes:
    """Replace linear DXT5 (0xA8) portrait slots inside a PAR\\x02 archive."""
    out = bytearray(template_par)
    count = struct.unpack_from(">I", out, 8)[0]
    for slot_idx, (rgba, w, h) in slots.items():
        if not 0 <= slot_idx < count:
            raise ValueError(f"Portrait slot {slot_idx} out of range {count}")
        po = struct.unpack_from(">I", out, 16 + slot_idx * 4)[0]
        pix_off, pix_sz = struct.unpack_from(">II", out, po + 0x10)
        tw, th = struct.unpack_from(">HH", out, po + 0x20)
        if (tw, th) != (w, h):
            raise ValueError(f"Slot {slot_idx} expected {tw}x{th}, got {w}x{h}")
        enc = evo.encode_dxt_mip(rgba, w, h, 0xA8)
        if len(enc) != pix_sz:
            raise ValueError(f"Encoded DXT5 size {len(enc)} != {pix_sz}")
        out[po + pix_off : po + pix_off + pix_sz] = enc
    return bytes(out)


def rewrite_bakugan_container(template: bytes, replacements: dict[int, bytes]) -> bytes:
    """Rewrite slots in a 12- or 24-word Bakugan D00 container, preserving 16-byte alignment."""
    n_words = struct.unpack_from(">I", template, 0)[0]
    n_slots = n_words // 2
    blobs = []
    for s in range(n_slots):
        o, sz = struct.unpack_from(">II", template, 4 + 8 * s)
        blobs.append(replacements[s] if s in replacements else (template[o : o + sz] if sz else b""))
    hdr_len = (4 + n_words * 4 + 15) & ~15
    out = bytearray(hdr_len)
    struct.pack_into(">I", out, 0, n_words)
    for s, blob in enumerate(blobs):
        if not blob:
            struct.pack_into(">II", out, 4 + 8 * s, 0, 0)
            continue
        while len(out) % 16:
            out.append(0)
        struct.pack_into(">II", out, 4 + 8 * s, len(out), len(blob))
        out.extend(blob)
    while len(out) % 16:
        out.append(0)
    return bytes(out)


def rename_par_gtf_entries(par: bytes, mapping: dict[str, str]) -> bytes:
    """Rename 32-byte GTF names inside a PAR\\x02 name table without touching pixel payloads."""
    out = bytearray(par)
    count = struct.unpack_from(">I", out, 8)[0]
    nt = (16 + count * 4 + 15) & ~15
    for i in range(count):
        off = nt + i * 32
        old = bytes(out[off : off + 32]).split(b"\0", 1)[0].decode("ascii", "replace")
        if old in mapping:
            nb = mapping[old].encode("ascii")
            assert len(nb) < 32
            out[off : off + 32] = nb + b"\0" * (32 - len(nb))
    return bytes(out)


def rename_fixed_strings(blob: bytes, mapping: dict[str, str]) -> bytes:
    """Replace null-terminated ASCII strings in fixed-width 32-byte fields (e.g. PTE\\x01)."""
    out = bytearray(blob)
    for old_s, new_s in mapping.items():
        ob, nb = old_s.encode("ascii"), new_s.encode("ascii")
        assert len(nb) <= len(ob)
        padded = nb + b"\0" * (len(ob) - len(nb))
        pos = 0
        while True:
            idx = out.find(ob, pos)
            if idx < 0:
                break
            out[idx : idx + len(ob)] = padded
            pos = idx + len(ob)
    return bytes(out)


def painted_sphere(container: bytes, export: Path) -> dict[int, bytes]:
    """Side heads belong to body, the central head belongs to neck."""
    import white_naga_codec as codec

    model = json.loads(export.read_text(encoding="utf-8"))
    slots = codec.slots(container)
    meshes = {}
    for key in ("body", "neck", "foot_l", "foot_r"):
        mesh = model["meshes"][key]
        colors = {round(6*u-.5) for u, _ in mesh["uvs"]}
        required = {0, 3, 4} if key.startswith("foot") else {0, 1, 3, 4, 5}
        assert required <= colors <= set(range(6))
        meshes[codec.GROUPS.index(key)] = codec.prepare_mesh(mesh, model["pivots"][key])

    replacements = {}
    for slot in (0, 1):
        off, size = slots[slot]
        pmd = container[off:off+size]
        sections = list(codec.pmd_sections(pmd))
        start, _, records, end = next(s for s in sections if s[1] == b"PME\x01")
        assert len(records) == len(codec.GROUPS)
        for idx, data in meshes.items():
            records[idx] = codec.mesh_record(records[idx], *data, bool(slot))
        result = pmd[:start] + codec.encode_table(pmd[start:start+32], records) + pmd[end:sections[-1][3]]
        replacements[slot] = result + bytes(-len(result) % 16)

    # Each UV samples the center of one solid stripe. Keep the normal map intact.
    off, size = slots[2]
    par = bytearray(container[off:off+size])
    gtf = codec.u32(par, 16)
    rel, length = struct.unpack_from(">II", par, gtf+16)
    width, height = struct.unpack_from(">HH", par, gtf+32)
    assert par[gtf+24] == 0x86 and (width, height) == (1024, 1024)
    if "palette" not in model:
        return replacements
    blocks = [codec.constant_dxt1(rgb) for rgb in model["palette"]]
    assert len(blocks) == 6
    payload = bytearray()
    for level in range(par[gtf+25]):
        cols = max(1, width >> (level+2))
        row = b"".join(blocks[int((x+.5)*6/cols)] for x in range(cols))
        payload.extend(row * max(1, height >> (level+2)))
    assert len(payload) == length and gtf+rel+length <= len(par)
    par[gtf+rel:gtf+rel+length] = payload
    replacements[2] = bytes(par)
    return replacements


def main() -> int:
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    d00_entries = parse_d00_bin(USRDIR / "D00.BIN")

    manifest_path = OUT_DIR / "manifest.json"
    manifest: dict[str, dict] = json.loads(manifest_path.read_text(encoding="utf-8")) if manifest_path.exists() else {}

    d00_out = OUT_DIR / "d00"
    d00_out.mkdir(parents=True, exist_ok=True)

    def emit(idx: int, payload: bytes, segs: int) -> None:
        if len(payload) > 0x400000:
            raise ValueError(f"D00 overlay stride exceeded for {idx}")
        (d00_out / f"{idx}.bin").write_bytes(payload)
        manifest[str(idx)] = {
            "file": f"d00/{idx}.bin",
            "d00_name": d00_entries[idx][1],
            "size": len(payload),
            "segs": segs,
            "sha256": hashlib.sha256(payload).hexdigest(),
        }

    paint = {}
    if "--sphere-json" in sys.argv:
        sphere = decompress_segs((d00_out / "5388.bin").read_bytes())
        paint = painted_sphere(sphere, Path(sys.argv[sys.argv.index("--sphere-json")+1]))
    if "--sphere-only" in sys.argv:
        if not paint:
            raise ValueError("--sphere-only requires --sphere-json")
        for idx in (5386, 5388):
            dec = decompress_segs((d00_out / f"{idx}.bin").read_bytes())
            emit(idx, compress_segs(rewrite_bakugan_container(dec, paint)), 1)
        manifest_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
        return 0

    ptr, ref_pos, ref_weights = load_dual_reference(d00_entries)
    bone_parents = {
        n["name"]: (ptr[n["parent"]]["name"] if 0 <= n["parent"] < len(ptr) else None)
        for n in ptr
        if n["name"]
    }
    verts, tris = parse_alpha_obj(SRC_DIR / "Alpha.obj")
    assign_weights(verts, ref_pos, ref_weights)
    print(f"[alpha] parsed Alpha.obj: {len(verts)} verts, {len(tris)} tris (ref {len(ref_pos)} verts, {len(ptr)} bones)")

    # Build monster PMD6 (main), PMD7 (shadow), PAR8 (texture from darkus.webp)
    dec_u2 = decompress_segs(read_d00_entry(USRDIR / "D00.ARC", d00_entries, 132))
    o6, s6 = struct.unpack_from(">II", dec_u2, 4 + 8 * 6)
    o7, s7 = struct.unpack_from(">II", dec_u2, 4 + 8 * 7)
    o8, s8 = struct.unpack_from(">II", dec_u2, 4 + 8 * 8)

    monster_tex_map = {
        "14_dualhydranoid_u_01_DA.gtf": "67_alphahydra_u_01_DA.gtf",
        "14_dualhydranoid_u_02_DA.gtf": "67_alphahydra_u_02_DA.gtf",
        "14_dualhydranoid_u_03_DA.gtf": "67_alphahydra_u_03_DA.gtf",
    }
    sphere_tex_map = {
        "66_Naga_P_FI.gtf": "67_AlphaHydra_P_DA.gtf",
        "66_Naga_P_n_FI.gtf": "67_AlphaHydra_P_n_DA.gtf",
    }

    new_pmd7 = rebuild_alpha_shadow_pmd(dec_u2[o7 : o7 + s7], verts, tris, bone_parents)
    darkus_512 = load_image_rgba(SRC_DIR / "darkus.webp", 512, 512)
    wing_png = SRC_DIR / "wing_darkus.png"
    wing_512 = load_image_rgba(wing_png, 512, 512) if wing_png.exists() else make_wing_texture_rgba(wing_png, 512)
    motion.paint_plasma(verts, tris, wing_512)
    new_pmd6 = rename_fixed_strings(
        rebuild_alpha_main_pmd(dec_u2[o6 : o6 + s6], verts, tris, bone_parents),
        {k[:-4]: v[:-4] for k, v in monster_tex_map.items()},
    )
    # The skinning verifier expects weighted streams, so verify before adding rigid FX.
    dummy12 = struct.pack(">III", 12, 64, len(new_pmd6)) + bytes(52) + new_pmd6
    mn_y, mx_y = evo.verify_pmd_skinning_bbox(dummy12, 0)
    print(f"[alpha] verified PMD6 skinning Y-range: [{mn_y:.2f}, {mx_y:.2f}]")
    sphere = decompress_segs((d00_out / "5388.bin").read_bytes())
    new_pmd6 = motion.attach_orbs(new_pmd6, sphere)
    u1 = decompress_segs(read_d00_entry(USRDIR / "D00.ARC", d00_entries, 131))
    bank = motion.motion_bank(u1, ptr)
    # Replace tex[0] (512x512 main body) and tex[2] (512x512 clean wings) while keeping tex[1] toon ramp intact
    new_par8 = rename_par_gtf_entries(
        evo.patch_par_gtfs(dec_u2[o8 : o8 + s8], {0: (darkus_512, 512, 512), 2: (wing_512, 512, 512)}),
        monster_tex_map,
    )

    for src_idx, dst_idx, expected_name in DUAL_TO_ALPHA_MODELS:
        assert d00_entries[dst_idx][1] == expected_name, f"D00 {dst_idx} mismatch: {d00_entries[dst_idx][1]}"
        existing = d00_out / f"{dst_idx}.bin"
        if dst_idx in (5385, 5389):
            raw = existing.read_bytes() if dst_idx == 5385 and existing.exists() else read_d00_entry(USRDIR / "D00.ARC", d00_entries, src_idx)
            emit(dst_idx, compress_segs(rewrite_bakugan_container(decompress_segs(raw), {4: bank})), 1)
            continue
        if dst_idx == 5387 and existing.exists():
            # Preserve custom 4-stage anime sphere PMT animation
            continue
        if dst_idx == 5388 and existing.exists():
            # Preserve custom anime sphere in 5388.bin and fix its PAR2 GTF name from _FI -> _DA
            dec = decompress_segs(existing.read_bytes())
            o2, s2 = struct.unpack_from(">II", dec, 4 + 8 * 2)
            if s2 and dec[o2 : o2 + 4] == b"PAR\x02":
                fixed_par2 = rename_par_gtf_entries(dec[o2 : o2 + s2], sphere_tex_map)
                emit(dst_idx, compress_segs(rewrite_bakugan_container(dec, {2: fixed_par2, **paint})), 1)
            continue
        if dst_idx == 5386:
            # Preserve custom anime sphere slots (0..5), fix sphere PAR2 _FI -> _DA, and replace monster slots (6..8)
            base_raw = existing.read_bytes() if existing.exists() else read_d00_entry(USRDIR / "D00.ARC", d00_entries, src_idx)
            dec = decompress_segs(base_raw)
            repl = {**paint, 6: new_pmd6, 7: new_pmd7, 8: new_par8}
            o2, s2 = struct.unpack_from(">II", dec, 4 + 8 * 2)
            if 2 not in paint and s2 and dec[o2 : o2 + 4] == b"PAR\x02":
                repl[2] = rename_par_gtf_entries(dec[o2 : o2 + s2], sphere_tex_map)
            emit(dst_idx, compress_segs(rewrite_bakugan_container(dec, repl)), 1)
            continue
        if dst_idx == 5390:
            dec = decompress_segs(read_d00_entry(USRDIR / "D00.ARC", d00_entries, src_idx))
            rebuilt = rewrite_bakugan_container(dec, {6: new_pmd6, 7: new_pmd7, 8: new_par8})
            emit(dst_idx, compress_segs(rebuilt), 1)
            continue
        if not existing.exists():
            raw = read_d00_entry(USRDIR / "D00.ARC", d00_entries, src_idx)
            emit(dst_idx, raw, 1 if raw[:4] == b"segs" else 0)

    # Render & pack 6-attribute portraits only when --portraits passed or missing
    need_portraits = ("--portraits" in sys.argv) or not (d00_out / f"{PACK_67_IDX}.bin").exists()
    if need_portraits:
        portraits = render_portraits_and_qa(verts, tris, OUT_DIR)
        pack67_raw = read_d00_entry(USRDIR / "D00.ARC", d00_entries, PACK_67_IDX)
        pack67_slots: dict[int, tuple[bytearray, int, int]] = {}
        for attr_i, code, _webp, d00_idx in ATTRS:
            p = portraits[code]
            attr_raw = read_d00_entry(USRDIR / "D00.ARC", d00_entries, d00_idx)
            attr_patched = patch_par_portraits(
                attr_raw,
                {0: (p["icon"], 136, 136), 1: (p["tall"], 228, 300), 2: (p["wide"], 204, 120)},
            )
            emit(d00_idx, attr_patched, 0)
            pack67_slots[attr_i] = (p["icon"], 136, 136)
            pack67_slots[6 + attr_i] = (p["tall"], 228, 300)
            pack67_slots[12 + attr_i] = (p["wide"], 204, 120)
        emit(PACK_67_IDX, patch_par_portraits(pack67_raw, pack67_slots), 0)

    manifest_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"[alpha] updated D00 entries in {OUT_DIR}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
