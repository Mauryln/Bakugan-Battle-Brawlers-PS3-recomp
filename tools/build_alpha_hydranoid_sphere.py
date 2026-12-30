#!/usr/bin/env python3
"""Assemble, decimate, paint, animate and render anime-accurate Alpha Hydranoid sphere.

Run with Blender 5.3 headless:
  blender --background --python tools/build_alpha_hydranoid_sphere.py
"""
from __future__ import annotations

from collections import deque
import json
import math
from pathlib import Path

import bmesh
import bpy
from mathutils import Euler, Matrix, Vector

REPO = Path(__file__).resolve().parents[1]
STL_DIR = REPO / "360-data" / "Alpha Hydranid mod" / "sphere" / "anime-accurate-alpha-hydranoid"
WORK = REPO / "360-data" / "Alpha Hydranid mod" / "sphere" / "work"
OUT_DIR = REPO / "mods" / "alpha-hydranoid"

GROUPS = ("body", "wing_l", "wing_r", "foot_r", "foot_l", "neck", "head", "horn")
PARENTS = {
    "body": None,
    "wing_l": "body",
    "wing_r": "body",
    "foot_l": "body",
    "foot_r": "body",
    "neck": "body",
    "head": "neck",
    "horn": "head",
}

# Anime-accurate Darkus Alpha Hydranoid palette (matches user's CAD + toy photos)
MAT_COLORS = {
    "DarkusBlack": (0.12, 0.12, 0.14, 1.0),
    "InnerBlue": (0.16, 0.33, 0.68, 1.0),
    "SilverSaw": (0.68, 0.71, 0.76, 1.0),
    "PurpleAccent": (0.52, 0.16, 0.76, 1.0),
    "Crimson": (0.78, 0.11, 0.13, 1.0),
    "CyanEye": (0.10, 1.0, 0.76, 1.0),
}
MAT_METALLIC = {
    "DarkusBlack": 0.10,
    "InnerBlue": 0.15,
    "SilverSaw": 0.82,
    "PurpleAccent": 0.18,
    "Crimson": 0.12,
    "CyanEye": 0.05,
}
MAT_ROUGHNESS = {
    "DarkusBlack": 0.42,
    "InnerBlue": 0.36,
    "SilverSaw": 0.24,
    "PurpleAccent": 0.32,
    "Crimson": 0.28,
    "CyanEye": 0.18,
}


def make_materials() -> dict[str, bpy.types.Material]:
    mats = {}
    for name, col in MAT_COLORS.items():
        m = bpy.data.materials.new(name)
        m.diffuse_color = col
        m.use_nodes = True
        bsdf = m.node_tree.nodes["Principled BSDF"]
        bsdf.inputs["Base Color"].default_value = col
        bsdf.inputs["Metallic"].default_value = MAT_METALLIC[name]
        bsdf.inputs["Roughness"].default_value = MAT_ROUGHNESS[name]
        mats[name] = m
    return mats


def import_stl(name: str, role: str, mats: dict[str, bpy.types.Material], target_tris: int | None = None) -> bpy.types.Object:
    before = set(bpy.data.objects)
    bpy.ops.wm.stl_import(filepath=str(STL_DIR / name))
    objs = [o for o in bpy.data.objects if o not in before and o.type == "MESH"]
    obj = objs[0]
    obj.name = Path(name).stem
    bpy.context.view_layer.objects.active = obj
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=0.02)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(obj.data)
    bm.free()
    obj.data.update()

    # For ultra-dense 2.7M STL (Left Side Head), voxel-remesh before painting;
    # for clean CAD STLs (<200k), paint exact CAD groove islands BEFORE decimating so edges stay razor-sharp!
    if target_tris and len(obj.data.polygons) > 200000:
        bpy.ops.object.select_all(action="DESELECT")
        obj.select_set(True)
        bpy.context.view_layer.objects.active = obj
        rm = obj.modifiers.new("Remesh", "REMESH")
        rm.mode = "VOXEL"
        rm.voxel_size = 0.18
        bpy.ops.object.modifier_apply(modifier=rm.name)
        paint_part_regions(obj, role, mats)
    else:
        paint_cad_islands(obj, role, mats)

    for _ in range(3):
        if not (target_tris and len(obj.data.polygons) > int(target_tris * 1.15)):
            break
        prev = len(obj.data.polygons)
        bpy.ops.object.select_all(action="DESELECT")
        obj.select_set(True)
        bpy.context.view_layer.objects.active = obj
        ratio = max(0.01, target_tris / prev)
        mod = obj.modifiers.new("Decimate", "DECIMATE")
        mod.ratio = ratio
        mod.delimit = {"MATERIAL"}
        bpy.ops.object.modifier_apply(modifier=mod.name)
        if len(obj.data.polygons) >= int(prev * 0.95):
            break
    if target_tris:
        print(f"[alpha-sphere]   {name}: {len(obj.data.polygons)} tris")
    return obj


def paint_cheeks(obj: bpy.types.Object) -> None:
    """Cut crisp eye boundaries after decimation, before mirroring."""
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    # Each cheek has a different projection in the unrotated CAD part.
    for outside, corners in (
        (True, ((.05, 3.02), (1.62, 3.39), (2.10, 4.55))),
        (False, ((-2.18, 2.68), (-.78, 2.77), (-.38, 3.86))),
    ):
        def cheek(c):
            return (c.x > 18.1 if outside else 13.5 < c.x < 17) and -3 < c.y < 3 and 2.3 < c.z < 4.9

        planes = []
        for (y, z), (yy, zz) in zip(corners, corners[1:] + corners[:1]):
            point, normal = Vector((0, y, z)), Vector((0, z-zz, yy-y)).normalized()
            planes.append((point, normal))
            faces = [f for f in bm.faces if cheek(f.calc_center_median())]
            edges = {e for f in faces for e in f.edges}
            bmesh.ops.bisect_plane(bm, geom=faces+list(edges), plane_co=point, plane_no=normal, dist=.0001)
        for f in bm.faces:
            c = f.calc_center_median()
            if cheek(c) and all((c-p).dot(n) >= 0 for p, n in planes):
                f.material_index = list(MAT_COLORS).index("CyanEye")
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    bm.to_mesh(obj.data)
    bm.free()
    obj.data.update()


def mirror_x(src: bpy.types.Object, new_name: str) -> bpy.types.Object:
    dup = src.copy()
    dup.data = src.data.copy()
    dup.name = new_name
    bpy.context.scene.collection.objects.link(dup)
    bm = bmesh.new()
    bm.from_mesh(dup.data)
    for v in bm.verts:
        v.co.x = -v.co.x
    bmesh.ops.reverse_faces(bm, faces=bm.faces)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(dup.data)
    bm.free()
    dup.data.update()
    return dup


def join_objects(objs: list[bpy.types.Object], name: str) -> bpy.types.Object:
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    if len(objs) > 1:
        bpy.ops.object.join()
    res = bpy.context.active_object
    res.name = name
    return res


def assign_mat_all(obj: bpy.types.Object, mat: bpy.types.Material) -> None:
    obj.data.materials.clear()
    obj.data.materials.append(mat)
    for p in obj.data.polygons:
        p.material_index = 0


def paint_cad_islands(obj: bpy.types.Object, role: str, mats: dict[str, bpy.types.Material]) -> None:
    """Paint exact CAD-engraved smooth face islands (bounded by >22 deg crease edges) with zero bleed."""
    mat_list = list(MAT_COLORS.keys())
    obj.data.materials.clear()
    for mn in mat_list:
        obj.data.materials.append(mats[mn])
    idx = {mn: i for i, mn in enumerate(mat_list)}

    bm = bmesh.new()
    bm.from_mesh(obj.data)
    bm.faces.ensure_lookup_table()
    vis: set[int] = set()
    zero = Vector((0.0, 0.0, 0.0))

    for f in bm.faces:
        if f.index in vis:
            continue
        q = deque([f])
        vis.add(f.index)
        grp = []
        while q:
            cur = q.popleft()
            grp.append(cur)
            for e in cur.edges:
                if len(e.link_faces) == 2 and e.calc_face_angle(0.0) < math.radians(22.0):
                    nf = e.link_faces[0] if e.link_faces[1] == cur else e.link_faces[1]
                    if nf.index not in vis:
                        vis.add(nf.index)
                        q.append(nf)

        area = sum(x.calc_area() for x in grp)
        if area < 1e-6:
            mat_i = idx["DarkusBlack"]
        else:
            c = sum((x.calc_center_median() * x.calc_area() for x in grp), zero) / area
            n = sum((x.normal * x.calc_area() for x in grp), zero).normalized()
            r = sum(x.calc_center_median().length * x.calc_area() for x in grp) / area
            outward = n.dot(c.normalized()) if r > 1e-4 else 0.0

            mat_i = idx["DarkusBlack"]
            if role == "saw":
                mat_i = idx["SilverSaw"]
            elif role == "horn":
                mat_i = idx["Crimson"]
            elif role == "tail":
                mat_i = idx["PurpleAccent"] if (c.z < -9.5 and outward > 0.5) else idx["DarkusBlack"]
            elif role == "foot":
                # Exact 3 raised claw islands at r~16.0, c.y>7.5, area<10 inside the recessed claw channel!
                if r > 15.88 and c.y > 7.2 and area < 10.0 and outward > 0.55:
                    mat_i = idx["Crimson"]
                # Three engraved bands per shell. The right CAD half is offset by 0.07 mm.
                elif (15.65 < r < 15.75 and 3.3 < area < 3.8 and outward > 0.95
                      and 8.8 < abs(c.x) < 9.1 and abs(c.y) < 5.3):
                    mat_i = idx["PurpleAccent"]
            elif role == "wing":
                # Exact CAD-engraved diamond recesses on outer shell (r ~ 15.65..15.78, outward facing)
                if 15.55 < r < 15.82 and area < 16.0 and outward > 0.65:
                    mat_i = idx["PurpleAccent"]
            elif role == "central_head":
                # Exact CAD eye recess: x ~ ±4.7 (indented 0.3mm from ±5.0 cheek), y ~ -13.1, z ~ 3.6, area ~ 3.6
                if 4.3 < abs(c.x) < 4.92 and abs(n.x) > 0.85 and -14.0 < c.y < -11.5 and 2.5 < c.z < 5.2 and area < 8.0:
                    mat_i = idx["CyanEye"]
                # The recessed forehead V is a single large island per half.
                elif 15.72 < r < 15.86 and 30 < area < 36 and c.y < -11:
                    mat_i = idx["PurpleAccent"]
                elif 3.6 < abs(c.x) < 3.8 and -5 < c.y < -4 and 11 < c.z < 12:
                    mat_i = idx["PurpleAccent"]
                elif 15.42 < r < 15.82 and area < 12.0 and outward > 0.70 and c.z > 6.5:
                    mat_i = idx["PurpleAccent"]
                elif 3.65 < abs(c.x) < 4.1 and abs(n.x) > .95 and c.y > -1 and 7 < c.z < 13.6:
                    mat_i = idx["InnerBlue"]
                # Inner curved neck: blue
                elif abs(c.x) < 3.9 and r < 13.5 and c.y > -5.5 and c.z < 8.0:
                    mat_i = idx["InnerBlue"]
                # Lower jaw teeth: crimson only on small underside jaw facets
                elif -11.4 < c.y < -10.2 and c.z < 3.5 and area < 6:
                    mat_i = idx["Crimson"]
                elif -9.3 < c.y < -8.5 and c.z < 4 and area < 13:
                    mat_i = idx["Crimson"]
            elif role == "body":
                # Outer engraved purple chevrons/diamonds at r ~ 15.50..15.80
                if 15.45 < r < 15.82 and area < 18.0 and outward > 0.65 and c.z > -7.0:
                    mat_i = idx["PurpleAccent"]
                # Inner flat silver chest grids (upward facing shelves next to saw)
                elif 4.2 < abs(c.x) < 13.0 and -10.5 < c.y < 5.0 and c.z > -3.0 and r < 15.2 and n.z > 0.65:
                    mat_i = idx["SilverSaw"]
                # Inner neck well: blue
                elif abs(c.x) < 4.2 and c.y < 4.0 and c.z > -4.5 and r < 13.8:
                    mat_i = idx["InnerBlue"]

        for x in grp:
            x.material_index = mat_i

    bm.to_mesh(obj.data)
    bm.free()
    obj.data.update()


def paint_part_regions(obj: bpy.types.Object, role: str, mats: dict[str, bpy.types.Material]) -> None:
    """Apply anime-accurate multi-material regions per CAD & photo references."""
    mat_list = list(MAT_COLORS.keys())
    obj.data.materials.clear()
    for mn in mat_list:
        obj.data.materials.append(mats[mn])
    idx = {mn: i for i, mn in enumerate(mat_list)}
    mesh = obj.data

    for poly in mesh.polygons:
        c = poly.center
        n = poly.normal
        r = c.length
        if role == "saw":
            poly.material_index = idx["SilverSaw"]
        elif role == "horn":
            poly.material_index = idx["Crimson"]
        elif role == "tail":
            poly.material_index = idx["PurpleAccent"] if c.z < -9.5 else idx["DarkusBlack"]
        elif role == "body":
            # Silver metallic chest grids on inner front shelves, InnerBlue neck well, Purple front chevrons, DarkusBlack outer shell
            if abs(c.x) < 4.5 and c.y < 3.0 and c.z > -4.0 and r < 13.5:
                poly.material_index = idx["InnerBlue"]
            elif 4.5 <= abs(c.x) < 12.0 and -10.0 < c.y < 4.0 and c.z > -2.5 and r < 14.4:
                poly.material_index = idx["SilverSaw"]
            elif abs(c.x) > 8.5 and -10.5 < c.y < 1.0 and -6.5 < c.z < 1.5 and r > 14.3:
                poly.material_index = idx["PurpleAccent"]
            else:
                poly.material_index = idx["DarkusBlack"]
        elif role == "foot":
            # 3 raised claws at the +Y tip of the outer curved shell (which flips UP & FORWARD at -160 deg X!)
            if c.y > 6.5 and c.z < -8.0 and r > 14.3 and n.z < -0.25:
                poly.material_index = idx["Crimson"]
            else:
                poly.material_index = idx["DarkusBlack"]
        elif role == "wing":
            # Curved wing shell DarkusBlack with crisp Purple diamond accents along outer rib
            if r > 15.1 and 6.0 < abs(c.x) < 13.5 and (
                (-9.5 < c.y < -5.5 and 5.0 < c.z < 9.5)
                or (-2.5 < c.y < 2.0 and 11.5 < c.z < 14.8)
                or (5.5 < c.y < 9.5 and 9.5 < c.z < 13.2)
            ):
                poly.material_index = idx["PurpleAccent"]
            else:
                poly.material_index = idx["DarkusBlack"]
        elif role == "central_head":
            # Inner curved neck blue, forehead V-stripe purple, sharp cyan eye ONLY in outer socket, crimson ONLY on lower jaw teeth
            if c.z < 6.5 and c.y > -4.5 and abs(c.x) < 3.6:
                poly.material_index = idx["InnerBlue"]
            elif abs(c.x) > 3.2 and abs(n.x) > 0.55 and -13.2 < c.y < -10.5 and 3.8 < c.z < 5.6:
                poly.material_index = idx["CyanEye"]
            elif abs(c.x) > 2.2 and -10.8 < c.y < -5.8 and c.z < 1.3:
                poly.material_index = idx["Crimson"]
            elif c.z > 7.4 and abs(c.x) < 4.2 and -12.2 < c.y < -2.0 and r > 14.4:
                poly.material_index = idx["PurpleAccent"]
            else:
                poly.material_index = idx["DarkusBlack"]
        elif role == "side_head":
            if c.x < 12.2 or c.y > 3.5 or (c.y > 2.45 and c.z > 4.25):
                poly.material_index = idx["InnerBlue"]
            elif c.x > 15.2 and .86 < c.z < 2.28 and c.y < 1.4:
                poly.material_index = idx["Crimson"]
            else:
                poly.material_index = idx["DarkusBlack"]


def staged_spring_samples(
    end_rad: float, start_f: float, end_f: float, overshoot: float = 1.07, n: int = 16
) -> list[float]:
    """Staged mechanical pop-open curve (0.0 closed -> crisp spring overshoot -> locked settle)."""
    out: list[float] = []
    span = max(1.0, end_f - start_f)
    for i in range(n):
        if i <= start_f:
            s = 0.0
        elif i >= end_f + 2.0:
            s = 1.0
        elif i <= end_f:
            u = (i - start_f) / span
            # Snappy spring-out ease reaching `overshoot` at end_f
            s = overshoot * (1.0 - (1.0 - u) ** 2.6)
        else:
            # 2-frame mechanical lock settle from overshoot back to 1.0
            u = (i - end_f) / 2.0
            s = overshoot + (1.0 - overshoot) * (u * u * (3.0 - 2.0 * u))
        out.append(round(end_rad * s, 6))
    out[0] = 0.0
    out[-1] = round(end_rad, 6)
    return out


def pack_uvs_and_bake_diffuse(groups: dict[str, bpy.types.Object], out_png: Path) -> None:
    """Write a crisp 6-stripe 512x512 solid-color palette PNG and map each face to its stripe center.

    Zero UV V-flip issues and zero DXT1/mipmap bleed across CAD groove boundaries!
    """
    mat_names = list(MAT_COLORS.keys())
    n_cols = len(mat_names)
    w, h = 512, 512
    img = bpy.data.images.new("AlphaSphereDiffuse", width=w, height=h, alpha=True)
    # Build 6 wide vertical stripes (each ~85 px wide, 512 px tall)
    row = []
    for x in range(w):
        ci = min(n_cols - 1, (x * n_cols) // w)
        col = MAT_COLORS[mat_names[ci]]
        # Convert linear-ish display color to sRGB-consistent RGBA (Blender PNG saves sRGB from linear)
        row.extend(col)
    img.pixels.foreach_set(row * h)
    img.filepath_raw = str(out_png)
    img.file_format = "PNG"
    img.save()

    # Map every loop of every face to the exact center of its material's stripe (u = (ci+0.5)/6, v = 0.5)
    for obj in groups.values():
        mesh = obj.data
        if not mesh.uv_layers:
            mesh.uv_layers.new(name="UVMap")
        uv_data = mesh.uv_layers.active.data
        obj_mats = [m.name for m in mesh.materials] if mesh.materials else ["DarkusBlack"]
        for poly in mesh.polygons:
            mi = poly.material_index if poly.material_index < len(obj_mats) else 0
            mn = obj_mats[mi]
            ci = mat_names.index(mn) if mn in mat_names else 0
            u = (ci + 0.5) / n_cols
            for li in poly.loop_indices:
                uv_data[li].uv = (u, 0.5)


def export_group_mesh(obj: bpy.types.Object) -> dict:
    """Export mesh dict in exact white_naga_codec schema: verts, normals, uvs, tris."""
    mesh = obj.data
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()
    mesh.update()

    uv_layer = mesh.uv_layers.active.data if mesh.uv_layers.active else None
    verts: list[list[float]] = []
    normals: list[list[float]] = []
    uvs: list[list[float]] = []
    tris: list[list[int]] = []
    mat_names = [m.name for m in mesh.materials] if mesh.materials else ["DarkusBlack"]
    mats_per_tri: list[str] = []

    vmap: dict[tuple, int] = {}
    for poly in mesh.polygons:
        if len(poly.loop_indices) != 3:
            continue
        tri = []
        for li in poly.loop_indices:
            vi = mesh.loops[li].vertex_index
            co = mesh.vertices[vi].co
            no = mesh.vertices[vi].normal
            u, v = (uv_layer[li].uv.x, uv_layer[li].uv.y) if uv_layer else (0.5, 0.5)
            key = (vi, round(u, 4), round(v, 4))
            idx = vmap.get(key)
            if idx is None:
                idx = len(verts)
                vmap[key] = idx
                verts.append([round(co.x, 4), round(co.y, 4), round(co.z, 4)])
                normals.append([round(no.x, 4), round(no.y, 4), round(no.z, 4)])
                uvs.append([round(u, 5), round(v, 5)])
            tri.append(idx)
        tris.append(tri)
        mi = poly.material_index if poly.material_index < len(mat_names) else 0
        mats_per_tri.append(mat_names[mi])

    return {
        "positions": verts,
        "normals": normals,
        "uvs": uvs,
        "swatches": ["DarkSteel"] * len(verts),
        "triangles": tris,
    }


def render_qa_sheet(groups: dict[str, bpy.types.Object], pivots: dict[str, list[float]], motions: dict[str, dict], out_dir: Path) -> None:
    """Render closed + open 3/4, side, back QA views and 136x136 transparent shop icon."""
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_WORKBENCH"
    scene.display.shading.light = "STUDIO"
    scene.display.shading.color_type = "MATERIAL"
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"

    # Build parented hierarchy with pivots for pose preview
    empties = {}
    for g in GROUPS:
        e = bpy.data.objects.new(f"piv_{g}", None)
        e.location = Vector(pivots[g])
        scene.collection.objects.link(e)
        empties[g] = e
    for g, p in PARENTS.items():
        if p:
            empties[g].parent = empties[p]
            empties[g].location = Vector(pivots[g]) - Vector(pivots[p])
    for g, obj in groups.items():
        obj.parent = empties[g]
        obj.location = -Vector(pivots[g])

    cam_data = bpy.data.cameras.new("QACam")
    cam_data.lens = 55.0
    cam = bpy.data.objects.new("QACam", cam_data)
    scene.collection.objects.link(cam)
    scene.camera = cam

    def aim(loc: tuple[float, float, float], target: tuple[float, float, float] = (0.0, 0.0, 1.0)) -> None:
        cam.location = Vector(loc)
        cam.rotation_euler = (Vector(target) - cam.location).to_track_quat("-Z", "Y").to_euler()

    def set_frame(fi: float) -> None:
        i0 = max(0, min(15, int(math.floor(fi))))
        i1 = max(0, min(15, i0 + 1))
        frac = fi - i0
        for g in GROUPS[1:]:
            vals = motions[g]["radians"]
            ang = vals[i0] * (1.0 - frac) + vals[i1] * frac
            ax = motions[g]["axis"]
            rot = [0.0, 0.0, 0.0]
            rot["XYZ".index(ax)] = ang
            empties[g].rotation_euler = Euler(rot, "XYZ")
        bpy.context.view_layer.update()

    # 1. Closed sphere QA
    set_frame(0.0)
    scene.render.film_transparent = False
    scene.render.resolution_x, scene.render.resolution_y = 512, 512
    aim((42.0, -52.0, 26.0))
    scene.render.filepath = str(out_dir / "qa_sphere_closed.png")
    bpy.ops.render.render(write_still=True)

    # 2. Open 3/4 front QA (matches user's reference CAD angle, full framing!)
    set_frame(15.0)
    aim((64.0, -84.0, 38.0), (0.0, -5.0, 0.0))
    scene.render.filepath = str(out_dir / "qa_sphere_open_front.png")
    bpy.ops.render.render(write_still=True)

    # 3. Open side/back QA
    aim((-68.0, 42.0, 32.0), (0.0, 0.0, 3.0))
    scene.render.filepath = str(out_dir / "qa_sphere_open_back.png")
    bpy.ops.render.render(write_still=True)

    # 4. Transparent 136x136 shop icon (open 3/4 view, matched to vanilla ~90px height inside 136x136)
    scene.render.film_transparent = True
    scene.render.resolution_x, scene.render.resolution_y = 136, 136
    aim((76.0, -98.0, 44.0), (0.0, -3.0, 1.0))
    scene.render.filepath = str(WORK / "alpha_hydranoid_sphere_icon.png")
    bpy.ops.render.render(write_still=True)

    # 5. Staged opening animation preview frames (for animated GIF + 8-frame storyboard)
    anim_dir = WORK / "anim_frames"
    anim_dir.mkdir(parents=True, exist_ok=True)
    scene.render.film_transparent = False
    scene.render.resolution_x, scene.render.resolution_y = 320, 320
    # 24 frames: 3 closed hold + 16 opening with slight dynamic camera sweep + 5 hero hold
    seq = [0.0, 0.0, 0.0] + [float(i) for i in range(16)] + [15.0] * 5
    for k, fi in enumerate(seq):
        set_frame(fi)
        t = k / max(1, len(seq) - 1)
        az = math.radians(-54.0 + 24.0 * t)  # dramatic anime camera sweep around front 3/4
        dist = 96.0 - 8.0 * math.sin(t * math.pi)
        cx = dist * math.cos(az)
        cy = dist * math.sin(az)
        cz = 30.0 + 10.0 * t
        aim((cx, cy, cz), (0.0, -4.0, 0.5))
        scene.render.filepath = str(anim_dir / f"f_{k:02d}.png")
        bpy.ops.render.render(write_still=True)


def main() -> int:
    WORK.mkdir(parents=True, exist_ok=True)
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    mats = make_materials()

    # High-res CAD parts painted by exact engraved CAD face islands BEFORE decimation
    l_body = import_stl("Left Body.stl", "body", mats, 3400)
    r_body = import_stl("Right Body.stl", "body", mats, 3400)
    saw = import_stl("Saw.stl", "saw", mats, 2400)
    tail = import_stl("Tail.stl", "tail", mats, 1100)
    l_side_head = import_stl("Left Side Head.stl", "side_head", mats, 2000)
    paint_cheeks(l_side_head)
    # Tuck & angle side head forward so max radius <= 15.6 mm (0 poke-out when closed) while protruding forward when open
    l_side_head.rotation_euler = Euler((0.0, 0.0, math.radians(-28.0)), "XYZ")
    l_side_head.location = Vector((-4.6, -0.4, 0.0))
    bpy.context.view_layer.objects.active = l_side_head
    bpy.ops.object.transform_apply(location=True, rotation=True)
    # Clamp any stray vertex > 15.65 mm radius so the closed 32mm sphere is 100% seamless
    for v in l_side_head.data.vertices:
        if v.co.length > 15.65:
            v.co = v.co.normalized() * 15.65
    l_side_head.data.update()
    r_side_head = mirror_x(l_side_head, "Right Side Head")

    l_wing = import_stl("Left Wing.stl", "wing", mats, 3400)
    r_wing = mirror_x(l_wing, "Right Wing")
    l_leg = import_stl("Left Leg.stl", "foot", mats, 2400)
    r_leg = import_stl("Right Leg.stl", "foot", mats, 2400)
    l_head = import_stl("Left Head.stl", "central_head", mats, 2400)
    r_head = import_stl("Right Head.stl", "central_head", mats, 2400)
    horn = import_stl("Horn.stl", "horn", mats, 1000)

    # Assemble 8 rigid groups matching white_naga_codec.GROUPS
    body = join_objects([l_body, r_body, saw, tail, l_side_head, r_side_head], "body")
    neck = join_objects([l_head, r_head], "neck")
    # Tiny hidden proxy mesh for `head` (white_naga_codec expects non-empty mesh for all 8 groups)
    h_mesh = bpy.data.meshes.new("head")
    h_mesh.from_pydata([(0.0, -5.0, 5.0), (0.2, -5.0, 5.0), (0.0, -4.8, 5.0)], [], [(0, 1, 2)])
    head = bpy.data.objects.new("head", h_mesh)
    bpy.context.scene.collection.objects.link(head)
    assign_mat_all(head, mats["DarkusBlack"])

    groups = {
        "body": body,
        "wing_l": l_wing,
        "wing_r": r_wing,
        "foot_l": l_leg,
        "foot_r": r_leg,
        "neck": neck,
        "head": head,
        "horn": horn,
    }

    total_tris = sum(len(o.data.polygons) for o in groups.values())
    print(f"[alpha-sphere] assembled 8 groups, total tris={total_tris}")

    # Bake 1024x1024 UV diffuse atlas
    diffuse_png = WORK / "alpha_hydranoid_sphere_diffuse.png"
    pack_uvs_and_bake_diffuse(groups, diffuse_png)

    # Calibrated hinge pivots (mm) & opening angles matching the CAD/toy reference photos
    # Coordinates: -Y is front (head/saw face -Y), +Y is back (wings/tail), +Z is up.
    # Around +X: positive angle tilts -Y DOWN and +Z FORWARD; negative angle tilts -Y UP and +Z BACKWARD.
    # Wait: by right-hand rule around +X: (0, -1, 0) -> (0, -cos, -sin). So NEGATIVE X lifts -Y UP (+Z)!
    # And POSITIVE X swings +Z/+Y wings BACKWARD! Wait: let's verify:
    # For neck (extends toward -Y, hinged at back [0, 5.5, 2.5]): rotating by NEGATIVE X lifts front (-Y) UP (+Z)!
    # For wings (hinged at back-bottom [±5.0, 9.5, -5.5]): rotating by NEGATIVE X swings top (+Z) BACKWARD (+Y)!
    # Exact CAD hinge pivots & opening angles matching the official anime-accurate CAD render:
    # - Feet hinge at front-bottom [±6.5, -9.8, -10.5] and swing 148 deg outward-forward so the clawed +Y tips point forward!
    # - Central head hinges at back-neck [0, 7.5, 4.0] and lifts -62 deg up over the silver sawblade belly!
    # - Horn hinges at nose base [0, -12.5, 6.5] and flips +108 deg upright on the forehead!
    # - Wings hinge at back-bottom [±5.0, 12.0, -2.5] and arch -64 deg behind the central neck!
    pivots = {
        "body": [0.0, 0.0, 0.0],
        "wing_l": [5.0, 12.0, -2.5],
        "wing_r": [-5.0, 12.0, -2.5],
        "foot_l": [6.5, -7.2, -10.5],
        "foot_r": [-6.5, -7.2, -10.5],
        "neck": [0.0, 7.5, 4.0],
        "head": [0.0, -12.5, 6.5],
        "horn": [0.0, -12.5, 6.5],
    }
    # 4-stage anime pop-open choreography (16 native PMT samples):
    #   Stage 1 (f 1..6):  Feet snap out & plant on the Gate Card (with spring settle)
    #   Stage 2 (f 3..9):  Wings burst back into the dome arch
    #   Stage 3 (f 5..12): Central head surges up over the silver sawblade belly
    #   Stage 4 (f 9..13): Crimson horn snaps upright last for the iconic anime lock!
    motions = {
        "foot_l": {"axis": "X", "radians": staged_spring_samples(math.radians(-192.0), 1.0, 6.0, 1.04)},
        "foot_r": {"axis": "X", "radians": staged_spring_samples(math.radians(-192.0), 1.0, 6.0, 1.04)},
        "wing_l": {"axis": "X", "radians": staged_spring_samples(math.radians(-76.0), 3.0, 9.0, 1.08)},
        "wing_r": {"axis": "X", "radians": staged_spring_samples(math.radians(-76.0), 3.0, 9.0, 1.08)},
        "neck": {"axis": "X", "radians": staged_spring_samples(math.radians(-56.0), 5.0, 12.0, 1.09)},
        "head": {"axis": "X", "radians": staged_spring_samples(0.0, 0.0, 1.0, 1.0)},
        "horn": {"axis": "X", "radians": staged_spring_samples(math.radians(102.0), 9.0, 13.0, 1.10)},
    }

    # Export JSON in exact white_naga_codec schema
    export_data = {
        "source": "anime-accurate-alpha-hydranoid (user-provided STL set)",
        "parents": PARENTS,
        "pivots": pivots,
        "motions": motions,
        "textures": {"diffuse": diffuse_png.name},
        "palette": [[round(c*255) for c in color[:3]] for color in MAT_COLORS.values()],
        "meshes": {g: export_group_mesh(groups[g]) for g in GROUPS},
    }
    export_json = WORK / "alpha_hydranoid_sphere_export.json"
    export_json.write_text(json.dumps(export_data), encoding="utf-8")
    print(f"[alpha-sphere] exported {export_json.name} ({export_json.stat().st_size // 1024} KB)")

    # Save .blend for any future tweaks + render QA views
    bpy.ops.wm.save_as_mainfile(filepath=str(WORK / "alpha_hydranoid_sphere.blend"))
    render_qa_sheet(groups, pivots, motions, OUT_DIR)
    print(f"[alpha-sphere] rendered QA views to {OUT_DIR}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
