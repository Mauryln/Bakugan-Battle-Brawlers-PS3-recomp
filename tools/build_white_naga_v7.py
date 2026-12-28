"""Build White Naga sphere v7 from v6:
- Trims lower-side quarters (|X|>4.2, Z<-3.8) of body.001 cleanly into a solid central keel.
- Builds full-quarter spherical shell feet (foot_l, foot_r) filling 100% of the lower-side
  hemisphere with ZERO gaps when closed (R=15.92 mm) and 3 sculpted metallic-blue claws on
  the front-outer face.
- Animates foot_l / foot_r opening OUTWARD TO THE SIDES around the Y axis, matching the
  real White Naga toy (De frente / De espalda / De lado / Modo Esfera Cerrado).
- Bakes a 1024x1024 UV diffuse (with AO & smooth Esmalte markings) + tangent-space normal map.
"""
from __future__ import annotations

import json
import math
from collections import Counter
from pathlib import Path

import bmesh
import bpy
import mathutils
import numpy as np

REPO = Path(__file__).resolve().parents[1]
WORK = REPO / "360-data" / "Whithe Naga References" / "work"
V7_BLEND = WORK / "white_naga_sphere_v7.blend"
EXPORT_JSON = WORK / "white_naga_export.json"
DIFFUSE_PNG = WORK / "white_naga_v7_diffuse.png"
NORMAL_PNG = WORK / "white_naga_v7_normal.png"
ICON_PNG = WORK / "white_naga_icon.png"

GROUPS = ("body", "wing_l", "wing_r", "foot_l", "foot_r", "neck", "head", "horn")
PALETTE = ("Ivory", "InnerIvory", "Slate", "DarkSteel", "Steel", "Red")
TARGETS = {
    "body": 2800,
    "wing_l": 2100,
    "wing_r": 2100,
    "foot_l": 1600,
    "foot_r": 1600,
    "neck": 350,
    "head": 2000,
    "horn": 420,
}

MAT_COLORS = {
    "Ivory": (0.87, 0.85, 0.78, 1.0),
    "InnerIvory": (0.74, 0.70, 0.62, 1.0),
    "Slate": (0.21, 0.28, 0.44, 1.0),
    "DarkSteel": (0.14, 0.18, 0.26, 1.0),
    "Steel": (0.56, 0.59, 0.64, 1.0),
    "Red": (0.76, 0.08, 0.13, 1.0),
}
MAT_METALLIC = {
    "Ivory": 0.04,
    "InnerIvory": 0.02,
    "Slate": 0.45,
    "DarkSteel": 0.55,
    "Steel": 0.78,
    "Red": 0.12,
}
MAT_ROUGHNESS = {
    "Ivory": 0.32,
    "InnerIvory": 0.46,
    "Slate": 0.28,
    "DarkSteel": 0.34,
    "Steel": 0.24,
    "Red": 0.22,
}

# Exact shared boundary: body trimmed strictly below -6.20, feet extend up to -5.35 to seal flush under the belt
KEEL_HALF_X = 4.25
WAIST_CUT_Z = -5.35
BODY_TRIM_Z = -6.20
SPHERE_R = 15.92


def get_group_objects() -> dict[str, bpy.types.Object]:
    objs = {}
    for o in bpy.context.scene.objects:
        if o.type == "MESH":
            grp = o.get("grupo_exportador", o.name.split(".")[0])
            if grp in GROUPS:
                objs[grp] = o
    missing = set(GROUPS) - set(objs)
    if missing:
        raise RuntimeError(f"Missing sphere groups: {missing}")
    return objs


def swatch_from_material(material: bpy.types.Material | None) -> str:
    if material is None:
        return "Ivory"
    name = material.name.casefold()
    if "carmín" in name or "carmin" in name or "red" in name:
        return "Red"
    if "interior" in name or "inner" in name:
        return "InnerIvory"
    if "sombra" in name or "grafito" in name or "profundo" in name or "surcos" in name or "dark" in name:
        return "DarkSteel"
    if "azul" in name or "slate" in name:
        return "Slate"
    if "acero" in name or "steel" in name:
        return "Steel"
    return "Ivory"


def get_or_create_v7_materials() -> dict[str, bpy.types.Material]:
    mats = {}
    for key in PALETTE:
        name = f"WN7_{key}"
        m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
        m.use_nodes = True
        nt = m.node_tree
        nt.nodes.clear()
        out = nt.nodes.new("ShaderNodeOutputMaterial")
        bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
        bsdf.inputs["Base Color"].default_value = MAT_COLORS[key]
        bsdf.inputs["Metallic"].default_value = MAT_METALLIC[key]
        bsdf.inputs["Roughness"].default_value = MAT_ROUGHNESS[key]
        nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
        mats[key] = m
    return mats


def trim_body_lower_quarters(body_obj: bpy.types.Object) -> None:
    """Safely remove ONLY the lower-side faces (|X|>KEEL_HALF_X, Z<WAIST_CUT_Z) from body.001
    without touching the equatorial belt (Z >= WAIST_CUT_Z) or central keel (|X| <= KEEL_HALF_X)."""
    # First evaluate any existing modifiers cleanly into a fresh mesh
    dg = bpy.context.evaluated_depsgraph_get()
    ev = body_obj.evaluated_get(dg)
    new_mesh = bpy.data.meshes.new_from_object(ev, preserve_all_data_layers=True, depsgraph=dg)
    body_obj.modifiers.clear()
    old_mesh = body_obj.data
    body_obj.data = new_mesh
    if old_mesh.users == 0:
        bpy.data.meshes.remove(old_mesh)

    bm = bmesh.new()
    bm.from_mesh(body_obj.data)
    # Remove only faces whose centroid sits strictly inside the lower-side foot pockets (well below belt)
    to_del = [
        f for f in bm.faces
        if f.calc_center_median().z < (BODY_TRIM_Z - 0.15)
        and abs(f.calc_center_median().x) > (KEEL_HALF_X + 0.10)
    ]
    if to_del:
        bmesh.ops.delete(bm, geom=to_del, context="FACES")
    # Clean any loose verts/edges
    loose_e = [e for e in bm.edges if not e.link_faces]
    if loose_e:
        bmesh.ops.delete(bm, geom=loose_e, context="EDGES")
    loose_v = [v for v in bm.verts if not v.link_faces]
    if loose_v:
        bmesh.ops.delete(bm, geom=loose_v, context="VERTS")
    bm.to_mesh(body_obj.data)
    bm.free()
    body_obj.data.update()


def build_full_quarter_foot_mesh(name: str, sign: float, pivot: mathutils.Vector,
                                 mats: dict[str, bpy.types.Material]) -> bpy.types.Mesh:
    """Build a solid, seamless full-quarter lower spherical shell foot (filling 100% of
    |X| >= KEEL_HALF_X, Z <= WAIST_CUT_Z inside R=SPHERE_R) with 3 sculpted metallic-blue
    claws molded along the front-lower exterior face.

    In closed pose (Frame 1), this seals the lower sphere completely with ZERO gaps.
    In open pose (Frame 40), it hinges outward around the Y axis to the side!
    """
    bm = bmesh.new()
    # 1. Exact solid intersection of sphere (R=SPHERE_R) with half-spaces:
    #    sign*X >= KEEL_HALF_X + 0.05  AND  Z <= WAIST_CUT_Z - 0.05
    bmesh.ops.create_uvsphere(bm, u_segments=48, v_segments=32, radius=SPHERE_R)

    # Bisect with inner keel plane (sign*X >= KEEL_HALF_X + 0.04)
    geom = list(bm.verts) + list(bm.edges) + list(bm.faces)
    bmesh.ops.bisect_plane(
        bm,
        geom=geom,
        plane_co=mathutils.Vector((sign * (KEEL_HALF_X + 0.04), 0.0, 0.0)),
        plane_no=mathutils.Vector((-sign, 0.0, 0.0)),
        clear_outer=True,
        use_snap_center=False,
    )
    # Cap open boundary on keel plane
    open_edges = [e for e in bm.edges if e.is_boundary]
    if open_edges:
        bmesh.ops.contextual_create(bm, geom=open_edges)

    # Bisect with waist plane (Z <= WAIST_CUT_Z - 0.04)
    geom = list(bm.verts) + list(bm.edges) + list(bm.faces)
    bmesh.ops.bisect_plane(
        bm,
        geom=geom,
        plane_co=mathutils.Vector((0.0, 0.0, WAIST_CUT_Z - 0.04)),
        plane_no=mathutils.Vector((0.0, 0.0, 1.0)),
        clear_outer=True,
        use_snap_center=False,
    )
    open_edges = [e for e in bm.edges if e.is_boundary]
    if open_edges:
        bmesh.ops.contextual_create(bm, geom=open_edges)

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)

    # Assign materials:
    # - Flat top waist wall or flat inner keel wall -> InnerIvory (1)
    # - Front-corner triangular toe-cap sector -> SOLID Slate metallic blue (2), 1:1 with real toy!
    #   In closed pose (Frame 1), after ∓90 deg Y rotation:
    #     - Inner keel (|X|=4.25) becomes the FLOOR edge (z_new = -15.6)
    #     - Upper-front corner (Y < 0, Z near WAIST_CUT_Z = -5.35) becomes the FRONT-INNER SHARP TIP!
    #   So the solid blue triangular toe cap covers the front-lower wedge:
    #     Y < -6.2, and Z >= -10.8 + (|X| - 4.25) * 0.72 (forming a clean triangular peak from
    #     the front corner z=-5.35 to mid-foot z=-10.8 at the floor edge, tapering to a peak at |X|=10.8)!
    for f in bm.faces:
        c = f.calc_center_median()
        n = f.normal
        if abs(n.z) > 0.92 and c.z > WAIST_CUT_Z - 0.3:
            f.material_index = 1
            f.smooth = False
        elif abs(n.x) > 0.92 and abs(c.x) < KEEL_HALF_X + 0.3:
            f.material_index = 1
            f.smooth = False
        else:
            ax = abs(c.x)
            # Normalized height from floor (0 at |X|=4.25, 1 at top peak |X|=11.45)
            h_frac = (ax - KEEL_HALF_X) / 7.20
            # Exact swept-outward right-triangle wedge painted by user:
            # hugs inner keel edge (z=-5.35) at top peak, flares wide outward to z=-12.6 at floor!
            z_min_blue = -12.6 + 6.9 * max(0.0, h_frac)
            if c.y < -5.2 and 0.0 <= h_frac <= 1.02 and c.z >= z_min_blue:
                f.material_index = 2  # SOLID metallic blue toe cap (zero white gaps!)
            else:
                f.material_index = 0  # Ivory shell
            f.smooth = True

    # 2. Add 3 smooth, touching sculpted toe ridges matching the swept-outward triangle!
    claw_peak_specs = [
        # (z_top_at_peak, z_bot_at_floor, half_w_top, half_w_bot, x_top)
        (-5.90, -6.30, 0.45, 0.95, 10.6),  # inner claw (straight down next to keel)
        (-6.30, -8.35, 0.48, 1.05, 10.9),  # center claw (sweeps outward)
        (-6.80, -10.60, 0.45, 1.02, 10.0), # outer claw (bold outward diagonal sweep)
    ]
    n_seg = 12
    n_ring = 10
    for z_top, z_bot, hw_top, hw_bot, x_start in claw_peak_specs:
        rings = []
        for s in range(n_seg):
            t = s / (n_seg - 1)
            x_abs = x_start + (4.38 - x_start) * t
            z_c = z_top + (z_bot - z_top) * t
            rem = SPHERE_R * SPHERE_R - x_abs * x_abs - z_c * z_c
            if rem < 1.0:
                scale_xz = math.sqrt(max(0.1, (SPHERE_R * SPHERE_R - 1.5) / max(1e-4, x_abs * x_abs + z_c * z_c)))
                x_abs *= scale_xz
                z_c *= scale_xz
                rem = max(1.0, SPHERE_R * SPHERE_R - x_abs * x_abs - z_c * z_c)
            y_surf = -math.sqrt(rem)
            surf_p = mathutils.Vector((sign * x_abs, y_surf, z_c))
            surf_dir = surf_p.normalized()
            tan_w = mathutils.Vector((0.0, 0.0, 1.0))
            tan_w = (tan_w - surf_dir * tan_w.dot(surf_dir)).normalized()

            taper_h = math.sin(max(0.10, min(0.96, 0.14 + 0.86 * (1.0 - 0.25 * t))) * math.pi)
            rib_h = 0.54 * (0.40 + 0.60 * taper_h)
            rib_w = hw_top + (hw_bot - hw_top) * t
            center_p = surf_dir * (SPHERE_R - 0.14 + rib_h * 0.50)
            ring = []
            for k in range(n_ring):
                ang = (k / n_ring) * math.tau
                p = center_p + tan_w * (math.cos(ang) * rib_w) + surf_dir * (math.sin(ang) * rib_h * 0.65)
                if p.length > SPHERE_R + 0.08:
                    p = p.normalized() * (SPHERE_R + 0.08)
                if sign * p.x < KEEL_HALF_X + 0.06:
                    p.x = sign * (KEEL_HALF_X + 0.06)
                if p.z > WAIST_CUT_Z - 0.06:
                    p.z = WAIST_CUT_Z - 0.06
                ring.append(bm.verts.new(p))
            rings.append(ring)

        for s in range(n_seg - 1):
            for k in range(n_ring):
                kn = (k + 1) % n_ring
                try:
                    f = bm.faces.new(
                        (rings[s][k], rings[s][kn], rings[s + 1][kn], rings[s + 1][k])
                        if sign > 0 else
                        (rings[s][k], rings[s + 1][k], rings[s + 1][kn], rings[s][kn])
                    )
                    f.material_index = 2  # Slate metallic blue
                    f.smooth = True
                except ValueError:
                    pass
        for end_ring, flip in ((rings[0], True), (rings[-1], False)):
            cc = sum((v.co for v in end_ring), mathutils.Vector()) / len(end_ring)
            vc = bm.verts.new(cc)
            for k in range(n_ring):
                kn = (k + 1) % n_ring
                try:
                    tri = (end_ring[kn], end_ring[k], vc) if (flip ^ (sign < 0)) else (end_ring[k], end_ring[kn], vc)
                    f = bm.faces.new(tri)
                    f.material_index = 2
                    f.smooth = True
                except ValueError:
                    pass

    # Shift all vertices into local pivot space
    for v in bm.verts:
        v.co -= pivot
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)

    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    for key in ("Ivory", "InnerIvory", "Slate", "DarkSteel"):
        mesh.materials.append(mats[key])
    return mesh


def build_lightning_horn_mesh(name: str, pivot: mathutils.Vector,
                              mats: dict[str, bpy.types.Material]) -> bpy.types.Mesh:
    """Sculpt a bold, stepped lightning-bolt dorsal horn (deep metallic navy-slate)
    matching White Naga's signature zigzag horn while staying flush inside the closed sphere."""
    bm = bmesh.new()
    # Closed-pose world coordinates (pivot is around (0, 0.75, 14.45); horn extends forward along -Y)
    # Profile (y, z_bot, z_top, half_x) with crisp zigzag lightning-bolt notches along the dorsal spine!
    profile = [
        (  1.65, 12.60, 15.72, 1.55),  # rear hinge root
        (  0.20, 12.80, 15.92, 1.65),  # base block
        ( -1.10, 13.05, 15.95, 1.55),  # jag 1 peak
        ( -1.85, 13.25, 15.10, 1.38),  # jag 1 sharp lightning step-down
        ( -3.45, 13.40, 15.62, 1.48),  # jag 2 sharp peak
        ( -4.35, 13.30, 14.70, 1.28),  # jag 2 sharp lightning step-down
        ( -6.20, 13.00, 14.95, 1.35),  # jag 3 sharp peak
        ( -7.25, 12.60, 14.05, 1.10),  # jag 3 step-down
        ( -9.40, 11.75, 13.15, 0.78),  # tapering lightning blade
        (-10.85, 11.10, 11.75, 0.28),  # sharp forward lightning tip
    ]

    # Build beveled octagonal-ish cross-section rings along the profile
    rings = []
    for y, zb, zt, hx in profile:
        zm = 0.5 * (zb + zt)
        bh = 0.22 * (zt - zb)
        bx = 0.72 * hx
        pts = [
            (-bx, y, zt),
            ( bx, y, zt),
            ( hx, y, zt - bh),
            ( hx, y, zb + bh),
            ( bx, y, zb),
            (-bx, y, zb),
            (-hx, y, zb + bh),
            (-hx, y, zt - bh),
        ]
        ring = []
        for px, py, pz in pts:
            p = mathutils.Vector((px, py, pz))
            if p.length > SPHERE_R + 0.12:
                p = p.normalized() * (SPHERE_R + 0.12)
            ring.append(bm.verts.new(p - pivot))
        rings.append(ring)

    n_k = len(rings[0])
    for s in range(len(rings) - 1):
        for k in range(n_k):
            kn = (k + 1) % n_k
            f = bm.faces.new((rings[s][k], rings[s][kn], rings[s + 1][kn], rings[s + 1][k]))
            # Top ridge = Slate (2), angled flanks = DarkSteel (3) for sharp metallic lightning contrast
            f.material_index = 2 if k in (0, 1, 7) else 3
            f.smooth = False

    # Cap rear and sharp tip
    for end_ring, rev in ((rings[0], True), (rings[-1], False)):
        f = bm.faces.new(tuple(reversed(end_ring)) if rev else tuple(end_ring))
        f.material_index = 3
        f.smooth = False

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    for key in ("Ivory", "InnerIvory", "Slate", "DarkSteel"):
        mesh.materials.append(mats[key])
    return mesh


def add_lower_jaw_to_head(head_obj: bpy.types.Object) -> None:
    """Append the exact J-shaped lower jaw outlined in red by the user in Frame 40 open pose,
    anchored directly to head.001's actual front-bottom snout bounds (zero guessing!)."""
    sc = bpy.context.scene
    sc.frame_set(40)
    bpy.context.view_layer.update()
    mw40 = head_obj.matrix_world
    mw40_inv = mw40.inverted()

    # Measure exact Frame 40 snout front-most Y and bottom-most Z
    w_pts = [mw40 @ v.co for v in head_obj.data.vertices]
    y_snout = min(p.y for p in w_pts)  # front-most snout tip (~ -19.8)
    z_snout = min(p.z for p in w_pts)  # bottom-most snout tip (~ +6.8)
    print(f"  head F40 anchor: y_snout={y_snout:.2f}, z_snout={z_snout:.2f}")

    bm = bmesh.new()
    bm.from_mesh(head_obj.data)

    ivory_idx = 0
    for i, m in enumerate(head_obj.data.materials):
        if m and "ivory" in m.name.casefold() and "inner" not in m.name.casefold():
            ivory_idx = i
            break

    # Exact J-shaped lower jaw behind the cheek teeth (matching user's red outline):
    # Starts under neck arc behind cheek, curves down-back into rounded jaw elbow,
    # then sweeps forward-downward to a blunt chin tip right behind the snout bottom!
    # All offsets relative to (y_snout, z_snout) where +Y is BACK toward neck, +Z is UP.
    jaw_curve = [
        # (dy_back_from_snout, dz_up_from_snout, thickness_y, half_x)
        (6.4, 8.6, 1.4, 3.4),   # upper root attached under inner neck curve
        (8.6, 6.2, 1.8, 3.8),   # rear-lower rounded jaw elbow
        (7.8, 3.6, 1.8, 3.7),   # lower jaw curve sweeping forward
        (6.2, 1.4, 1.6, 3.4),   # forward lower jaw body
        (4.6, 0.3, 1.3, 2.8),   # blunt chin tip behind snout (aligned with snout bottom!)
    ]
    rings = []
    for i, (dy, dz, thick, hx) in enumerate(jaw_curve):
        yc = y_snout + dy
        zc = z_snout + dz
        # Tangent along curve in (Y, Z) plane
        if i == 0:
            ty, tz = jaw_curve[1][0] - dy, jaw_curve[1][1] - dz
        elif i == len(jaw_curve) - 1:
            ty, tz = dy - jaw_curve[i - 1][0], dz - jaw_curve[i - 1][1]
        else:
            ty, tz = jaw_curve[i + 1][0] - jaw_curve[i - 1][0], jaw_curve[i + 1][1] - jaw_curve[i - 1][1]
        tl = max(1e-4, math.hypot(ty, tz))
        # Normal in (Y, Z) plane (perpendicular to curve)
        ny, nz = -tz / tl, ty / tl
        pts = [
            (-hx * 0.85, yc + ny * thick, zc + nz * thick),
            ( hx * 0.85, yc + ny * thick, zc + nz * thick),
            ( hx,        yc,              zc),
            ( hx * 0.82, yc - ny * thick, zc - nz * thick),
            (-hx * 0.82, yc - ny * thick, zc - nz * thick),
            (-hx,        yc,              zc),
        ]
        rings.append([bm.verts.new(mw40_inv @ mathutils.Vector(p)) for p in pts])

    nk = len(rings[0])
    for s in range(len(rings) - 1):
        for k in range(nk):
            kn = (k + 1) % nk
            f = bm.faces.new((rings[s][k], rings[s][kn], rings[s + 1][kn], rings[s + 1][k]))
            f.material_index = ivory_idx
            f.smooth = False
    for end_ring, rev in ((rings[0], True), (rings[-1], False)):
        f = bm.faces.new(tuple(reversed(end_ring)) if rev else tuple(end_ring))
        f.material_index = ivory_idx
        f.smooth = False

    # 2 crisp triangular teeth along the front-upper biting edge facing the snout (as drawn in red!)
    for sign in (-1.0, 1.0):
        for dy, dz in ((5.8, 3.0), (5.0, 1.6)):
            x0, x1 = sign * 2.0, sign * 3.3
            yc, zc = y_snout + dy, z_snout + dz
            base_pts = [
                (x0, yc + 0.5, zc + 0.45),
                (x1, yc + 0.5, zc + 0.45),
                (x1, yc + 0.5, zc - 0.45),
                (x0, yc + 0.5, zc - 0.45),
            ]
            tip_pt = (0.5 * (x0 + x1), yc - 0.95, zc + 0.35)
            bvs = [bm.verts.new(mw40_inv @ mathutils.Vector(p)) for p in base_pts]
            tv = bm.verts.new(mw40_inv @ mathutils.Vector(tip_pt))
            for k in range(4):
                kn = (k + 1) % 4
                tri = (bvs[k], bvs[kn], tv) if sign > 0 else (bvs[kn], bvs[k], tv)
                try:
                    f = bm.faces.new(tri)
                    f.material_index = ivory_idx
                    f.smooth = False
                except ValueError:
                    pass

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(head_obj.data)
    bm.free()
    head_obj.data.update()
    sc.frame_set(1)
    bpy.context.view_layer.update()


def set_quaternion_opening(obj: bpy.types.Object, axis: str, open_angle: float) -> None:
    """Replace rotation_quaternion animation with a clean ease-in-out curve from Frame 1 to 40."""
    obj.rotation_mode = "QUATERNION"
    obj.animation_data_clear()
    ax_vec = {"X": (1, 0, 0), "Y": (0, 1, 0), "Z": (0, 0, 1)}[axis]
    for frame, frac in ((1, 0.0), (10, 0.15), (22, 0.60), (32, 0.92), (40, 1.0)):
        obj.rotation_quaternion = mathutils.Quaternion(ax_vec, open_angle * frac)
        obj.keyframe_insert(data_path="rotation_quaternion", frame=frame)


def convert_existing_mesh_materials(obj: bpy.types.Object, mats: dict[str, bpy.types.Material]) -> None:
    """Upgrade v6 materials to WN7 PBR materials while preserving polygon indices and smooth UV masks."""
    mesh = obj.data
    new_mats = []
    for i, m in enumerate(mesh.materials):
        if m is None:
            new_mats.append(mats["Ivory"])
            continue
        shader = m.node_tree if m.use_nodes else None
        tex = next((n for n in shader.nodes if n.type == "TEX_IMAGE" and n.image), None) if shader else None
        uvn = next((n for n in shader.nodes if n.type == "UVMAP"), None) if shader else None
        is_mask = tex and uvn and ("esmalte" in m.name.casefold() or "puntera" in m.name.casefold())
        if is_mask and mesh.uv_layers.get(uvn.uv_map):
            base_tag = swatch_from_material(m)
            nm = f"WN7_Mask_{obj.name}_{i}"
            mm = bpy.data.materials.get(nm) or bpy.data.materials.new(nm)
            mm.use_nodes = True
            nt = mm.node_tree
            nt.nodes.clear()
            out = nt.nodes.new("ShaderNodeOutputMaterial")
            bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
            mix_c = nt.nodes.new("ShaderNodeMix")
            mix_c.data_type = "RGBA"
            mix_c.inputs["A"].default_value = MAT_COLORS[base_tag]
            mix_c.inputs["B"].default_value = MAT_COLORS["Slate"]
            uv_node = nt.nodes.new("ShaderNodeUVMap")
            uv_node.uv_map = uvn.uv_map
            tex_node = nt.nodes.new("ShaderNodeTexImage")
            tex_node.image = tex.image
            nt.links.new(uv_node.outputs["UV"], tex_node.inputs["Vector"])
            nt.links.new(tex_node.outputs["Color"], mix_c.inputs["Factor"])
            nt.links.new(mix_c.outputs["Result"], bsdf.inputs["Base Color"])
            bsdf.inputs["Metallic"].default_value = 0.12
            bsdf.inputs["Roughness"].default_value = 0.30
            nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
            new_mats.append(mm)
        else:
            new_mats.append(mats[swatch_from_material(m)])

    old_indices = [p.material_index for p in mesh.polygons]
    mesh.materials.clear()
    for mm in new_mats:
        mesh.materials.append(mm)
    for p, idx in zip(mesh.polygons, old_indices):
        p.material_index = idx if idx < len(new_mats) else 0


def render_audit_views(prefix: str) -> None:
    """Render 5 clean views (frontal, lateral, tres_cuartos, espalda, cerrada) + 136x136 icon."""
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.samples = 24
    sc.cycles.use_denoising = False
    sc.render.resolution_x = 800
    sc.render.resolution_y = 680
    sc.render.film_transparent = False
    sc.render.image_settings.file_format = "PNG"
    sc.render.image_settings.color_mode = "RGBA"

    if not sc.world:
        sc.world = bpy.data.worlds.new("AuditWorld")
    sc.world.use_nodes = True
    nt = sc.world.node_tree
    nt.nodes.clear()
    bg = nt.nodes.new("ShaderNodeBackground")
    bg.inputs["Color"].default_value = (0.48, 0.50, 0.54, 1.0)
    bg.inputs["Strength"].default_value = 1.0
    out = nt.nodes.new("ShaderNodeOutputWorld")
    nt.links.new(bg.outputs["Background"], out.inputs["Surface"])

    for nm in ("WN7_Cam", "WN7_Key", "WN7_Fill", "WN7_Rim"):
        o = bpy.data.objects.get(nm)
        if o:
            bpy.data.objects.remove(o, do_unlink=True)

    def add_light(nm, loc, energy, size=25.0):
        ld = bpy.data.lights.new(nm, type="AREA")
        ld.energy = energy
        ld.size = size
        lo = bpy.data.objects.new(nm, ld)
        lo.location = loc
        direction = mathutils.Vector((0, 0, 2)) - mathutils.Vector(loc)
        lo.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
        sc.collection.objects.link(lo)
        return lo

    add_light("WN7_Key", (35, -55, 45), 9000.0, 28.0)
    add_light("WN7_Fill", (-45, -30, 15), 3500.0, 35.0)
    add_light("WN7_Rim", (0, 55, 40), 5000.0, 30.0)

    cam_d = bpy.data.cameras.new("WN7_Cam")
    cam_d.lens = 65.0
    cam = bpy.data.objects.new("WN7_Cam", cam_d)
    sc.collection.objects.link(cam)
    sc.camera = cam

    def aim(loc, target):
        cam.location = loc
        cam.rotation_euler = (mathutils.Vector(target) - mathutils.Vector(loc)).to_track_quat("-Z", "Y").to_euler()

    views = [
        ("frontal", 40, (0.0, -118.0, 4.0), (0.0, 0.0, 3.0)),
        ("lateral", 40, (-112.0, 0.0, 4.0), (0.0, 0.0, 3.0)),
        ("tres_cuartos", 40, (-82.0, -86.0, 24.0), (0.0, 0.0, 3.0)),
        ("espalda", 40, (0.0, 118.0, 10.0), (0.0, 0.0, 3.0)),
        ("cerrada", 1, (-48.0, -62.0, 12.0), (0.0, 0.0, 0.0)),
    ]
    for label, frame, loc, tgt in views:
        sc.frame_set(frame)
        aim(loc, tgt)
        sc.render.filepath = str(WORK / f"{prefix}_{label}.png")
        bpy.ops.render.render(write_still=True)

    sc.frame_set(40)
    sc.render.resolution_x = 136
    sc.render.resolution_y = 136
    sc.render.film_transparent = True
    cam_d.lens = 54.0
    aim((-78.0, -84.0, 24.0), (0.0, 0.0, 3.5))
    sc.render.filepath = str(ICON_PNG)
    bpy.ops.render.render(write_still=True)

    for nm in ("WN7_Cam", "WN7_Key", "WN7_Fill", "WN7_Rim"):
        o = bpy.data.objects.get(nm)
        if o:
            bpy.data.objects.remove(o, do_unlink=True)


def build_game_meshes_and_bake(objs: dict[str, bpy.types.Object],
                               mats: dict[str, bpy.types.Material]) -> tuple[dict, np.ndarray, np.ndarray]:
    """Decimate each group to game budget, pack a shared 1024x1024 UV atlas,
    and bake high-res diffuse + AO + tangent-space normal map via Cycles."""
    sc = bpy.context.scene
    sc.frame_set(1)
    dg = bpy.context.evaluated_depsgraph_get()

    game_objs: dict[str, bpy.types.Object] = {}
    high_objs: dict[str, bpy.types.Object] = {}

    for grp in GROUPS:
        src = objs[grp]
        eval_src = src.evaluated_get(dg)

        hi_mesh = bpy.data.meshes.new_from_object(eval_src, preserve_all_data_layers=True, depsgraph=dg)
        hi_obj = bpy.data.objects.new(f"WN7_HI_{grp}", hi_mesh)
        hi_obj.matrix_world = src.matrix_world.copy()
        sc.collection.objects.link(hi_obj)
        high_objs[grp] = hi_obj

        lo_mesh = bpy.data.meshes.new_from_object(eval_src, preserve_all_data_layers=True, depsgraph=dg)
        lo_obj = bpy.data.objects.new(f"WN7_LO_{grp}", lo_mesh)
        lo_obj.matrix_world = src.matrix_world.copy()
        sc.collection.objects.link(lo_obj)

        lo_mesh.calc_loop_triangles()
        num_tris = len(lo_mesh.loop_triangles)
        if num_tris > TARGETS[grp]:
            dec = lo_obj.modifiers.new("GameDecimate", "DECIMATE")
            dec.decimate_type = "COLLAPSE"
            dec.ratio = TARGETS[grp] / num_tris
            dec.use_collapse_triangulate = True
            vg = lo_obj.vertex_groups.new(name="BorderKeep")
            border = set()
            eface = {}
            for f in lo_mesh.polygons:
                for e in f.edge_keys:
                    if e in eface and eface[e] != f.material_index:
                        border.update(e)
                    else:
                        eface[e] = f.material_index
            if border and not grp.startswith("wing"):
                vg.add(list(border), 1.0, "REPLACE")
                dec.vertex_group = vg.name
                dec.invert_vertex_group = True
                dec.vertex_group_factor = 0.12
            bpy.context.view_layer.update()
            bpy.ops.object.select_all(action="DESELECT")
            lo_obj.select_set(True)
            bpy.context.view_layer.objects.active = lo_obj
            bpy.ops.object.modifier_apply(modifier=dec.name)

        while lo_obj.data.uv_layers:
            lo_obj.data.uv_layers.remove(lo_obj.data.uv_layers[0])
        uv_layer = lo_obj.data.uv_layers.new(name="AtlasUV")
        lo_obj.data.uv_layers.active = uv_layer
        game_objs[grp] = lo_obj

    bpy.ops.object.select_all(action="DESELECT")
    for grp in GROUPS:
        game_objs[grp].select_set(True)
    bpy.context.view_layer.objects.active = game_objs["body"]
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(60.0), island_margin=0.006, area_weight=0.0)
    bpy.ops.uv.pack_islands(margin=0.008, rotate=True, scale=True)
    bpy.ops.object.mode_set(mode="OBJECT")

    TEX_SIZE = 1024
    img_diff = bpy.data.images.new("WN7_BakeDiffuse", width=TEX_SIZE, height=TEX_SIZE, alpha=True)
    img_ao = bpy.data.images.new("WN7_BakeAO", width=TEX_SIZE, height=TEX_SIZE, alpha=False)
    img_norm = bpy.data.images.new("WN7_BakeNormal", width=TEX_SIZE, height=TEX_SIZE, alpha=False)
    img_norm.colorspace_settings.name = "Non-Color"

    bake_mat = bpy.data.materials.new("WN7_BakeTarget")
    bake_mat.use_nodes = True
    nt = bake_mat.node_tree
    nt.nodes.clear()
    out_n = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf_n = nt.nodes.new("ShaderNodeBsdfPrincipled")
    tex_n = nt.nodes.new("ShaderNodeTexImage")
    nt.links.new(bsdf_n.outputs["BSDF"], out_n.inputs["Surface"])
    nt.nodes.active = tex_n

    orig_mats = {}
    for grp in GROUPS:
        lo = game_objs[grp]
        orig_mats[grp] = ([m.name if m else "WN7_Ivory" for m in lo.data.materials],
                          [p.material_index for p in lo.data.polygons])
        lo.data.materials.clear()
        lo.data.materials.append(bake_mat)

    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.samples = 16
    sc.render.bake.use_selected_to_active = True
    sc.render.bake.cage_extrusion = 0.65
    sc.render.bake.max_ray_distance = 1.6
    sc.render.bake.margin = 12
    sc.render.bake.use_clear = False

    img_diff.pixels.foreach_set(np.full(TEX_SIZE * TEX_SIZE * 4, 0.85, dtype=np.float32))
    img_ao.pixels.foreach_set(np.full(TEX_SIZE * TEX_SIZE * 4, 1.0, dtype=np.float32))
    norm_init = np.zeros((TEX_SIZE, TEX_SIZE, 4), dtype=np.float32)
    norm_init[:, :, 0] = 0.5
    norm_init[:, :, 1] = 0.5
    norm_init[:, :, 2] = 1.0
    norm_init[:, :, 3] = 1.0
    img_norm.pixels.foreach_set(norm_init.ravel())

    for o in sc.objects:
        o.hide_render = True

    for grp in GROUPS:
        hi = high_objs[grp]
        lo = game_objs[grp]
        hi.hide_render = False
        lo.hide_render = False
        bpy.ops.object.select_all(action="DESELECT")
        hi.select_set(True)
        lo.select_set(True)
        bpy.context.view_layer.objects.active = lo

        tex_n.image = img_diff
        sc.render.bake.use_pass_direct = False
        sc.render.bake.use_pass_indirect = False
        sc.render.bake.use_pass_color = True
        bpy.ops.object.bake(type="DIFFUSE")

        tex_n.image = img_ao
        bpy.ops.object.bake(type="AO")

        tex_n.image = img_norm
        bpy.ops.object.bake(type="NORMAL")

        hi.hide_render = True
        lo.hide_render = True

    for grp in GROUPS:
        objs[grp].hide_render = False

    diff_px = np.empty(TEX_SIZE * TEX_SIZE * 4, dtype=np.float32)
    ao_px = np.empty(TEX_SIZE * TEX_SIZE * 4, dtype=np.float32)
    norm_px = np.empty(TEX_SIZE * TEX_SIZE * 4, dtype=np.float32)
    img_diff.pixels.foreach_get(diff_px)
    img_ao.pixels.foreach_get(ao_px)
    img_norm.pixels.foreach_get(norm_px)

    diff_px = diff_px.reshape((TEX_SIZE, TEX_SIZE, 4))
    ao_px = ao_px.reshape((TEX_SIZE, TEX_SIZE, 4))[:, :, 0:1]
    norm_px = norm_px.reshape((TEX_SIZE, TEX_SIZE, 4))

    ao_factor = 0.66 + 0.36 * np.clip(ao_px, 0.0, 1.0)
    lin = np.clip(diff_px[:, :, :3] * ao_factor, 0.0, 1.0)
    srgb = np.where(lin <= 0.0031308, lin * 12.92, 1.055 * np.power(lin, 1.0 / 2.4) - 0.055)
    diff_u8 = np.zeros((TEX_SIZE, TEX_SIZE, 4), dtype=np.uint8)
    diff_u8[:, :, :3] = np.round(np.clip(srgb, 0.0, 1.0) * 255.0).astype(np.uint8)
    diff_u8[:, :, 3] = 255
    diff_u8 = np.flipud(diff_u8)

    norm_u8 = np.round(np.clip(norm_px[:, :, :3], 0.0, 1.0) * 255.0).astype(np.uint8)
    norm_u8 = np.flipud(norm_u8)

    exported_meshes = {}
    for grp in GROUPS:
        lo = game_objs[grp]
        mat_names, poly_mats = orig_mats[grp]
        mesh = lo.data
        mesh.calc_loop_triangles()
        corner_normals = mesh.corner_normals
        uv_layer = mesh.uv_layers["AtlasUV"].data
        world = lo.matrix_world
        nmat = world.to_3x3().inverted().transposed()

        positions, normals, uvs, swatches, triangles, face_swatches = [], [], [], [], [], []
        lookup = {}
        for tri in mesh.loop_triangles:
            mname = mat_names[poly_mats[tri.polygon_index]] if poly_mats[tri.polygon_index] < len(mat_names) else "WN7_Ivory"
            tag = swatch_from_material(bpy.data.materials.get(mname))
            ids = []
            for v_idx, l_idx in zip(tri.vertices, tri.loops):
                pos = world @ mesh.vertices[v_idx].co
                nrm = (nmat @ corner_normals[l_idx].vector).normalized()
                uv_co = uv_layer[l_idx].uv
                u_val = float(max(0.0005, min(0.9995, uv_co.x)))
                v_val = float(max(0.0005, min(0.9995, 1.0 - uv_co.y)))
                key = (v_idx, tuple(round(q, 5) for q in nrm), round(u_val, 5), round(v_val, 5))
                idx = lookup.get(key)
                if idx is None:
                    idx = len(positions)
                    lookup[key] = idx
                    positions.append([round(float(q), 6) for q in pos])
                    normals.append([round(float(q), 7) for q in nrm])
                    uvs.append([round(u_val, 6), round(v_val, 6)])
                    swatches.append(tag)
                ids.append(idx)
            if len(set(ids)) < 3:
                continue
            a, b, c = (np.array(positions[i]) for i in ids)
            if np.linalg.norm(np.cross(b - a, c - a)) < 1e-8:
                continue
            triangles.append(ids)
            face_swatches.append(tag)
        assert positions and triangles, grp
        assert len(positions) < 32766, grp
        print(f"  {grp}: {len(triangles)} tris, {len(positions)} verts, swatches={dict(Counter(face_swatches))}")
        exported_meshes[grp] = dict(
            positions=positions,
            normals=normals,
            uvs=uvs,
            triangles=triangles,
            swatches=swatches,
            face_swatches=face_swatches,
        )

    for grp in GROUPS:
        bpy.data.objects.remove(high_objs[grp], do_unlink=True)
        bpy.data.objects.remove(game_objs[grp], do_unlink=True)
    bpy.data.materials.remove(bake_mat)
    for im in (img_diff, img_ao, img_norm):
        bpy.data.images.remove(im)

    return exported_meshes, diff_u8, norm_u8


def signed_angle(quaternion, axis: str) -> float:
    return 2.0 * math.atan2(getattr(quaternion, axis.lower()), quaternion.w)


def main() -> None:
    sc = bpy.context.scene
    objs = get_group_objects()
    mats = get_or_create_v7_materials()

    # 1. Convert existing non-foot parts to clean WN7 PBR materials (preserving smooth Esmalte UV masks)
    for grp in ("body", "wing_l", "wing_r", "neck", "head", "horn"):
        convert_existing_mesh_materials(objs[grp], mats)

    # 2. Cleanly carve the lower-side quarters out of body.001 so central keel is solid and seamless
    sc.frame_set(1)
    trim_body_lower_quarters(objs["body"])

    # 3. Build full-quarter spherical shell feet (filling 100% of |X|>=4.25, Z<=-5.35 with ZERO gaps!)
    #    Pivot at (±9.50, 0, -10.35), rotating ∓90 deg around Y so:
    #    - Inner flat keel wall rotates to Z = -15.6 mm (FLAT ON THE FLOOR)
    #    - Top flat waist wall rotates to X = ±4.5 mm (FLUSH & HIDDEN AGAINST KEEL)
    #    - Outer curved shell with 3 blue claws faces UP & OUTWARD (zero flat face outside!)
    foot_pivot_l = mathutils.Vector((9.50, 0.0, -10.35))
    foot_pivot_r = mathutils.Vector((-9.50, 0.0, -10.35))
    for grp, sign, piv, angle in (
        ("foot_l", 1.0, foot_pivot_l, -1.5708),  # -90 deg around +Y
        ("foot_r", -1.0, foot_pivot_r, 1.5708),  # +90 deg around +Y
    ):
        o = objs[grp]
        o.location = piv
        old_mesh = o.data
        new_mesh = build_full_quarter_foot_mesh(f"WN7_{grp}_mesh", sign, piv, mats)
        o.data = new_mesh
        if old_mesh.users == 0:
            bpy.data.meshes.remove(old_mesh)
        set_quaternion_opening(o, "Y", angle)

    # 4. Sculpt bold lightning-bolt dorsal horn (horn.001), set neck/head opening first,
    #    then add prominent lower jaw in Frame 40 coordinates!
    sc.frame_set(1)
    horn_obj = objs["horn"]
    horn_piv = horn_obj.matrix_world.translation.copy()
    old_horn_mesh = horn_obj.data
    horn_obj.data = build_lightning_horn_mesh("WN7_horn_lightning", horn_piv, mats)
    if old_horn_mesh.users == 0:
        bpy.data.meshes.remove(old_horn_mesh)
    set_quaternion_opening(horn_obj, "X", -0.82)

    set_quaternion_opening(objs["neck"], "X", 0.96)
    set_quaternion_opening(objs["head"], "X", -0.92)
    add_lower_jaw_to_head(objs["head"])

    bpy.ops.wm.save_as_mainfile(filepath=str(V7_BLEND))
    print(f"Saved {V7_BLEND}")

    # 5. Render 5 audit views (frontal, lateral, tres_cuartos, espalda, cerrada) + 136x136 icon
    render_audit_views("white_naga_v7")

    # 6. Bake 1024x1024 diffuse (with AO) + normal map and export game JSON
    meshes, diff_u8, norm_u8 = build_game_meshes_and_bake(objs, mats)

    def save_rgba_png(arr_u8: np.ndarray, path: Path) -> None:
        h, w = arr_u8.shape[:2]
        if arr_u8.shape[2] == 3:
            rgba = np.full((h, w, 4), 255, dtype=np.uint8)
            rgba[:, :, :3] = arr_u8
        else:
            rgba = arr_u8
        f32 = (np.flipud(rgba).astype(np.float32) / 255.0).ravel()
        im = bpy.data.images.new("TMP_SAVE", width=w, height=h, alpha=True)
        im.pixels.foreach_set(f32)
        im.filepath_raw = str(path)
        im.file_format = "PNG"
        im.save()
        bpy.data.images.remove(im)

    save_rgba_png(diff_u8, DIFFUSE_PNG)
    save_rgba_png(norm_u8, NORMAL_PNG)
    print(f"Saved baked textures: {DIFFUSE_PNG.name}, {NORMAL_PNG.name}")

    # Sample 16 motion frames (NOTE: foot_l / foot_r now open around Y axis!)
    sc.frame_set(1)
    pivots = {k: [float(x) for x in objs[k].matrix_world.translation] for k in GROUPS}
    parents = {k: (objs[k].parent.get("grupo_exportador", objs[k].parent.name) if objs[k].parent else None) for k in GROUPS}
    axes = {
        "wing_l": "Z",
        "wing_r": "Z",
        "foot_l": "Y",
        "foot_r": "Y",
        "neck": "X",
        "head": "X",
        "horn": "X",
    }
    motions = {k: {"axis": axes[k], "radians": []} for k in GROUPS[1:]}
    for f in np.linspace(1, 40, 16):
        sc.frame_set(int(f), subframe=float(f - int(f)))
        for k in GROUPS[1:]:
            motions[k]["radians"].append(round(signed_angle(objs[k].rotation_quaternion, axes[k]), 8))

    doc = dict(
        meshes=meshes,
        pivots=pivots,
        motions=motions,
        parents=parents,
        textures={
            "diffuse": DIFFUSE_PNG.name,
            "normal": NORMAL_PNG.name,
        },
        axis_convention="Blender +Z up, -Y front; global closed-bind millimetres; local motion radians",
        frames={"closed": 1, "open": 40, "samples": 16},
        source="White Naga v7; full-quarter side-opening 3-claw feet & baked UV/normal atlas; base Infinity Dragonoid V2, NoShayminFeeding",
        source_url="https://printables.com/model/832791-infinity-dragonoid-v2-bakugan",
        source_license="https://creativecommons.org/licenses/by-nc/4.0/",
    )
    EXPORT_JSON.write_text(json.dumps(doc, ensure_ascii=False, separators=(",", ":")), encoding="utf8")
    print(f"Saved {EXPORT_JSON} (total tris: {sum(len(x['triangles']) for x in meshes.values())})")


if __name__ == "__main__":
    main()
