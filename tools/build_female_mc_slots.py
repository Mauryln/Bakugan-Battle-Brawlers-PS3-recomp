"""Assemble per-donor MC slot candidates from retargeted native working parts.

These files are for offline review. No overlay is mounted in this phase.
"""

import argparse
from collections import defaultdict
import hashlib
import json
from female_mc_tailor import anchor_hair, body, wardrobe
import struct
from pathlib import Path

import numpy as np

from audit_female_mc import resources
from build_naga_assets import compress_segs, decompress_segs, parse_d00_bin, read_d00_entry
from build_female_mc_assets import (DONORS, Mesh, Rig, binding_for, merge_draws, make_mesh,
                                    rebuild_pmd, record_name, records, u32)
from female_mc_colors import (build_par, convert_gtf_format, gtf_info, par_textures,
                              rgba, swatch, eye_variant, lipstick, opaque_brow)
from female_mc_seams import unify_neck_seam
from female_mc_pose import HEIGHT_SCALE, motion_tracks, pose_world, window
from white_naga_codec import encode_table, pmd_sections


def members(data):
    """Preserve the original MC member table, including empty slots."""
    count = u32(data, 0) // 2
    return [data[offset:offset+size] if size else b"" for offset, size in
            (struct.unpack_from(">II", data, 4+8*i) for i in range(count))]


def replace_members(template, replacements):
    result = bytearray(template[:(4 + u32(template, 0)*4 + 15) & ~15])
    for slot, original in enumerate(members(template)):
        data = replacements.get(slot, original)
        if not data:
            struct.pack_into(">II", result, 4+8*slot, 0, 0)
            continue
        result.extend(b"\0" * (-len(result) % 16))
        struct.pack_into(">II", result, 4+8*slot, len(result), len(data))
        result.extend(data)
    result.extend(b"\0" * (-len(result) % 16))
    resources(result)
    return bytes(result)


def read_part(path):
    source = next(data for _, data in resources(decompress_segs(path.read_bytes()))
                  if data.startswith(b"PMD\x01"))
    rig = Rig(source)
    section_map = records(source)
    groups = []
    for record in section_map[b"PME\x01"]:
        mesh = Mesh(record, rig)
        groups.append((mesh, mesh.vertices.copy(), mesh.palette, mesh.draws))
    return groups, rig, section_map[b"PMA\x01"], section_map[b"PTE\x01"]


def canonicalize_template(template, source):
    """Keep the native slot order and align its skeletal TRS to the MC base."""
    target = Rig(template)
    result = bytearray(template[:u32(template, 8)])
    for offset, magic, items, end in pmd_sections(template):
        if magic != b"PTR\x01":
            result.extend(template[offset:end])
            continue
        nodes = []
        for index, original in enumerate(items):
            node = bytearray(original)
            name = target.names[index]
            if name.startswith(("Bip01", "Bip02")):
                canonical = source.by_name[name]
                parent = target.names[target.parents[index]]
                expected = source.names[source.parents[canonical]]
                if parent != expected:
                    raise ValueError(f"Different native slot parent for {name}: {parent}, {expected}")
                node[0x3C:0x68] = source.nodes[canonical][0x3C:0x68]
            nodes.append(node)
        result.extend(encode_table(template[offset:offset+32], nodes))
    result.extend(b"\0" * (-len(result) % 16))
    return bytes(result)


def regroup(groups, source, target, source_materials, source_bindings, material_index):
    """Map canonical MC bone names to the slot's own native PTR order."""
    output = []
    for mesh, vertices, palette, draws in groups:
        # A working part may carry inactive palette entries inherited from a
        # merged donor mesh. Only the actually referenced weights are needed.
        local_palette = []
        for source_index in palette:
            name = source.names[int(source_index)]
            if name not in target.by_name:
                local_palette.append(-1)
                continue
            index = target.by_name[name]
            if np.max(np.abs(source.world[source_index] - target.world[index])) > .002:
                raise ValueError(f"Slot bind pose differs for {name}")
            local_palette.append(index)
        active = np.unique(vertices[:, -4:][vertices[:, -20:-4].copy().view(">f4") > 0])
        if any(local_palette[i] < 0 for i in active):
            raise ValueError("Slot is missing a weighted MC bone")
        # Discard unused palette entries, including the harmless indices in
        # zero-weight lanes, before the mesh is assembled.
        new_palette = sorted({local_palette[i] for i in active})
        inverse = {bone: i for i, bone in enumerate(new_palette)}
        lookup = np.array([inverse.get(bone, 0) for bone in local_palette], dtype=np.uint8)
        converted = vertices.copy()
        converted[:, -4:] = lookup[converted[:, -4:]]
        mapped_draws = []
        for material, faces in draws:
            mapped_draws.extend(material_index(mesh, faces, source_materials[material], source_bindings))
        output.append((mesh, converted, np.asarray(new_palette), mapped_draws))
    return output


def face_mask(mesh, faces):
    centers = mesh.positions[faces].mean(axis=1)
    return ((np.abs(centers[:, 0]) <= 4.6) & (centers[:, 1] >= 122.4)
            & (centers[:, 1] <= 132.5) & (centers[:, 2] >= 11.0))


def face_partition(groups, materials, bindings):
    head, nose = [], []
    for mesh, vertices, palette, draws in groups:
        other, face = [], []
        for material, faces in draws:
            # The original editable face overlays this region. Separate the
            # donor triangles so the two meshes meet without duplicate skin.
            binding = binding_for(materials[material], bindings)
            eligible = binding.endswith("_skin") or binding == "outline"
            mask = face_mask(mesh, faces) if eligible else np.zeros(len(faces), dtype=bool)
            if (~mask).any():
                other.append((material, faces[~mask]))
            if mask.any():
                face.append((material, faces[mask]))
        if face:
            nose.append((mesh, vertices, palette, face))
        if other:
            head.append((mesh, vertices, palette, other))
    if not nose:
        raise ValueError("No donor nose triangles in the editable face region")
    return head, nose


def nose_variant(face, head, depth_delta):
    """Transfer the original five nose depth choices, fixing the cut border."""
    if abs(depth_delta) < 1e-6:
        return face
    changed = []
    for mesh, vertices, palette, draws in face:
        used = np.unique(np.concatenate([faces.flatten() for _, faces in draws]))
        other_vertices = [np.unique(np.concatenate([faces.flatten() for _, faces in other]))
                          for other_mesh, _, _, other in head if other_mesh is mesh]
        if not other_vertices:
            changed.append((mesh, vertices, palette, draws))
            continue
        # The same source indices occur on the cut border. Also weld equal
        # positions across UV seams before deciding which vertices can move.
        other = np.unique(np.concatenate(other_vertices))
        outside = {tuple(p) for p in np.rint(mesh.positions[other]*10000).astype(np.int64)}
        border = np.array([i for i in used if tuple(np.rint(mesh.positions[i]*10000).astype(np.int64)) in outside])
        if not len(border):
            changed.append((mesh, vertices, palette, draws))
            continue
        points = mesh.positions[used]
        distance = np.linalg.norm(points[:, None, :]-mesh.positions[border][None, :, :], axis=2).min(axis=1)
        strength = np.clip(distance / max(float(distance.max()), 1e-6), 0., 1.)
        strength = strength*strength*(3-2*strength)
        converted = vertices.copy()
        updated = points.copy()
        updated[:, 2] += depth_delta * strength
        converted[used, :12] = updated.astype(">f4").view(np.uint8).reshape(-1, 12)
        if not np.array_equal(converted[border, :12], vertices[border, :12]):
            raise ValueError("Face variant moved the fixed seam")
        changed.append((mesh, converted, palette, draws))
    return changed


def base_material(mesh, faces, material, bindings):
    name = binding_for(material, bindings)
    if name == "outline":
        return [(7, faces)]
    if name.endswith("_skin"):
        return [(1, faces)]
    if name.endswith("_eye"):
        return [(0, faces)]
    if name.endswith("_mouth"):
        return [(6, faces)]
    if name.endswith(("_face", "_mayu")):
        # The native left/right materials share a texture but animate as
        # separate bindings. Determine the side from the authored geometry.
        left = mesh.positions[faces, 0].mean(axis=1) >= 0
        first = 2 if name.endswith("_face") else 4
        return [(first, faces[left]), (first+1, faces[~left])]
    raise ValueError(f"Unexpected base material {name}")


def wear_materials(atlas, main, accent, outline):
    image = rgba(atlas)
    dominant = np.array(swatch(atlas, "wear"), dtype=np.float64)
    ref = dominant - dominant.mean()
    ref_norm = np.linalg.norm(ref)

    def choose(mesh, faces, material, bindings):
        if binding_for(material, bindings) == "outline":
            return [(outline, faces)]
        if getattr(mesh, "accent", None) is not None:
            return [(main, faces[~mesh.accent]), (accent, faces[mesh.accent])]
        # Preserve donor UVs and split colorable atlas regions by hue. A
        # second draw binding lets the game's existing base/accent controls
        # independently select their six versions of the same atlas.
        uv = mesh.vertices[:, 24:32].copy().view(">f4")
        center = uv[faces].mean(axis=1) % 1.
        x = np.minimum((center[:, 0]*image.shape[1]).astype(int), image.shape[1]-1)
        y = np.minimum((center[:, 1]*image.shape[0]).astype(int), image.shape[0]-1)
        rgb = image[y, x, :3].astype(np.float64)
        chroma = rgb-rgb.mean(axis=1, keepdims=True)
        norm = np.linalg.norm(chroma, axis=1)
        similarity = (chroma @ ref) / np.maximum(1., norm*ref_norm)
        second = (norm > 18) & (similarity < .55)
        return [(main, faces[~second]), (accent, faces[second])]

    return choose


def one_material(surface, outline):
    def choose(_mesh, faces, material, bindings):
        return [(outline if binding_for(material, bindings) == "outline" else surface, faces)]
    return choose


def par_matching_formats(template, textures):
    original = par_textures(template)
    converted = {}
    for name, old_gtf in original.items():
        if name not in textures:
            converted[name] = old_gtf
            continue
        fmt = gtf_info(old_gtf)[2]
        converted[name] = convert_gtf_format(textures[name], fmt)
    return build_par(template, converted)


def cap_boxes(load):
    boxes = []
    for index in range(5):
        parts = members(load(2753 + index))
        rig = Rig(parts[0])
        points = []
        for record in records(parts[0])[b"PME\x01"]:
            mesh = Mesh(record, rig)
            if mesh.kind == 0x187:
                points.append(mesh.positions)
        points = np.concatenate(points)
        boxes.append((float(points[:, 0].min()), float(points[:, 0].max()),
                      float(points[:, 1].min()), float(points[:, 1].max()),
                      float(points[:, 2].min()), float(points[:, 2].max())))
    return boxes


def cap_fit_groups(groups, box):
    """Compress only hair inside a cap footprint below that cap's crown."""
    min_x, max_x, min_y, max_y, min_z, max_z = box
    half_x = max(abs(min_x), abs(max_x))
    z_center = (min_z + max_z) * 0.5
    ceiling = max_y - 2.5
    line = 136.0
    if ceiling <= line + 0.5:
        return groups
    output = []
    for mesh, vertices, palette, draws in groups:
        arr = vertices.copy()
        points = vertices[:, :12].copy().view(">f4").astype(np.float64)
        mask = ((points[:, 1] > line) & (np.abs(points[:, 0]) <= half_x * 1.25)
                & (points[:, 2] >= min_z - 4.0) & (points[:, 2] <= max_z + 4.0))
        if mask.any():
            y = points[mask, 1]
            t = np.clip((y - line) / max(1.0, max_y - line), 0.0, 1.0)
            points[mask, 1] = line + (ceiling - line) * np.tanh((y - line) / (ceiling - line))
            points[mask, 0] *= 1.0 - 0.22 * t
            points[mask, 2] = z_center + (points[mask, 2] - z_center) * (1.0 - 0.18 * t)
            arr[:, :12] = points.astype(">f4").view(np.uint8).reshape(-1, 12)
        output.append((mesh, arr, palette, draws))
    return output


def line_normals(vertices, draws):
    """Expand a 36-byte line mesh to the 44-byte MC face-line layout."""
    positions = vertices[:, :12].copy().view(">f4").astype(np.float64)
    normals = np.zeros_like(positions)
    for _, faces in draws:
        a, b, c = (positions[faces[:, i]] for i in range(3))
        directions = np.cross(b-a, c-a)
        for column in range(3):
            np.add.at(normals, faces[:, column], directions)
    lengths = np.linalg.norm(normals, axis=1)
    valid = lengths > 1e-8
    normals[valid] /= -lengths[valid, None]
    normals[~valid] = (0, 1, 0)
    encoded = np.ascontiguousarray(np.rint(normals[:, [0, 1, 2, 2]] * 32767), dtype=">i2").view(np.uint8).reshape(-1, 8)
    return np.concatenate((vertices[:, :16], encoded, vertices[:, 16:]), axis=1)


def scale_player(pmd):
    """Scale model Y about the ground in both geometry and bind transforms."""
    rig = Rig(pmd)
    node = rig.by_name["edit"]
    if not np.allclose(rig.world[node][:3, 2], [0, 1, 0], atol=1e-5):
        raise ValueError("Unexpected vertical axis")
    patched = bytearray(pmd)
    offset = pmd.index(rig.nodes[node])
    struct.pack_into(">f", patched, offset+96, HEIGHT_SCALE)
    patched = bytes(patched)
    scaled = Rig(patched)
    sec = records(pmd)
    meshes = []
    for record in sec[b"PME\x01"]:
        m = Mesh(record, rig)
        v = m.vertices
        pos = m.positions.copy()
        if m.kind != 0x181:
            normals = v[:, 16:22].copy().view(">i2").astype(float)/32767.
            if m.kind == 0x187:
                for material, faces in m.draws:
                    name = binding_for(sec[b"PMA\x01"][material], sec[b"PTE\x01"])
                    if name == "eyebrow_color":
                        idx = np.unique(faces)
                        pos[idx] += .065*normals[idx]
            normals[:, 1] /= HEIGHT_SCALE
            normals /= np.maximum(np.linalg.norm(normals, axis=1, keepdims=True), 1e-8)
            v[:, 16:22] = np.rint(normals*32767).astype(">i2").view(np.uint8).reshape(-1, 6)
        pos[:, 1] *= HEIGHT_SCALE
        v[:, :12] = pos.astype(">f4").view(np.uint8).reshape(-1, 12)
        meshes.append(make_mesh(record, v, m.palette, m.draws, u32(record, 0x30), u32(record, 0)))
    # Recompute inverse binds from the new parent so rotations still pivot
    # at the same point on the garment and on the underlying skin.
    return rebuild_pmd(patched, scaled, meshes, sec[b"PMA\x01"], sec[b"PTE\x01"])


def make_primary(template, groups, source, materials, bindings, choose, shoes=False):
    template = canonicalize_template(template, source)
    target = Rig(template)
    sections = records(template)
    mesh_templates = sections[b"PME\x01"]
    converted = regroup(groups, source, target, materials, bindings, choose)
    native = []
    for mesh_index, original in enumerate(mesh_templates):
        kind = u32(original, 0x40)
        selected = []
        for mesh, vertices, palette, draws in converted:
            if kind == 0x183 and mesh.kind == 0x181:
                vertices = line_normals(vertices, draws)
            elif mesh.kind != kind:
                continue
            if shoes:
                left = Mesh(original, target).positions[:, 0].mean() >= 0
                draws = [(material, faces[(mesh.positions[faces, 0].mean(axis=1) >= 0) == left])
                         for material, faces in draws]
            if any(len(faces) for _, faces in draws):
                selected.append((mesh, vertices, palette, draws))
        if not selected:
            if kind in (0x181, 0x183):
                # Small face components may have no distinct outline.
                continue
            raise ValueError("Slot candidate has no surface triangles")
        native.append(merge_draws(selected, target, mesh_index=len(native),
                                  node=u32(original, 0x30), template_record=original))
    return rebuild_pmd(template, target, native, sections[b"PMA\x01"], sections[b"PTE\x01"])


def make_shadow(template, groups, source, materials, bindings):
    """Construct a shadow surface on the slot's original shadow rig/layout."""
    template = canonicalize_template(template, source)
    target = Rig(template)
    sections = records(template)
    original = sections[b"PME\x01"][0]
    if u32(original, 0x40) != 0x183:
        raise ValueError("Unexpected editable shadow vertex layout")
    converted = regroup(groups, source, target, materials, bindings, one_material(0, 0))
    shadow = [(mesh, np.concatenate((vertices[:, :24], vertices[:, -20:]), axis=1), palette, draws)
              for mesh, vertices, palette, draws in converted if mesh.kind == 0x187]
    native = merge_draws(shadow, target, node=u32(original, 0x30), template_record=original)
    return rebuild_pmd(template, target, [native], sections[b"PMA\x01"], sections[b"PTE\x01"])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--usrdir", type=Path, default=Path("game/PS3_GAME/USRDIR"))
    parser.add_argument("--work", type=Path, default=Path("mods/female-mc/work"))
    parser.add_argument("--actors", nargs="+", choices=[actor for actor, _ in DONORS],
                        default=[actor for actor, _ in DONORS])
    args = parser.parse_args()
    entries = parse_d00_bin(args.usrdir / "D00.BIN")
    arc = args.usrdir / "D00.ARC"

    def load(index):
        return decompress_segs(read_d00_entry(arc, entries, index))

    for style, (actor, actor_id) in enumerate(DONORS):
        if actor not in args.actors:
            continue
        work = args.work / actor
        output = work / "slots"
        output.mkdir(exist_ok=True)
        donor_par = next(data for _, data in resources(load(actor_id)) if data.startswith(b"PAR\x02"))
        atlas = next(data for name, data in par_textures(donor_par).items() if name.endswith("_wear.gtf"))
        loaded = {part: read_part(work / "parts" / f"{part}.bin") for part in
                  ("head", "eyes", "hair")}
        head, source, materials, bindings = loaded["head"]
        head, face = face_partition(head, materials, bindings)
        skin = next(i for i, mat in enumerate(materials) if binding_for(mat, bindings).endswith("_skin"))
        line = next(i for i, mat in enumerate(materials) if binding_for(mat, bindings) == "outline")
        body_groups = body(members(load(2577))[0], source, skin, line)
        body_groups, head, neck_info = unify_neck_seam(
            body_groups, head, source, materials, bindings)
        base = body_groups + head + loaded["eyes"][0]
        base += nose_variant(face, head, -.18)
        full = read_part(work / "retargeted.bin")
        motion = args.work / "animations/motion/3338.bin"
        idle = motion.read_bytes() if motion.is_file() else load(3338)
        pose = pose_world(source, motion_tracks(idle, source), window(idle)[0])
        clothes = wardrobe(full, style, atlas, base, pose @ source.inverse)
        anchored = anchor_hair(actor, loaded["hair"][0], full)
        banks = {path.stem: path.read_bytes() for path in (work / "colors").glob("*.par")}
        color_info = json.loads((work / "colors/manifest.json").read_text(encoding="utf8"))
        brow_colors = color_info["banks"]["eyebrow.par"]["colors"]
        for key in ("eyebrow", "hair_combined"):
            bank = banks[key]
            banks[key] = build_par(bank, {
                k: opaque_brow(v, brow_colors[int(k[-6:-4])]) if k.startswith("eyebrow_color") else v
                for k, v in par_textures(bank).items()})
        neck_info["seam_y"] *= HEIGHT_SCALE
        manifest = {"actor": actor, "entries": {}, "style_index": style, "preview_only": True,
                    "neck_seam": neck_info}

        def save(index, data, description):
            if not data.startswith(b"PAR\x02"):
                data = replace_members(data, {j: scale_player(p) for j, p in enumerate(members(data))
                                              if p.startswith(b"PMD\x01")})
            original = read_d00_entry(arc, entries, index)
            payload = compress_segs(data) if original.startswith(b"segs") else data
            (output / f"{index}.bin").write_bytes(payload)
            manifest["entries"][str(index)] = {"path": entries[index][1], "description": description,
                                                "sha256": hashlib.sha256(data).hexdigest()}

        def defaults(par, substitutions):
            textures = par_textures(par)
            for name, bank in substitutions.items():
                if name not in textures:
                    raise ValueError(f"Template is missing {name}")
                textures[name] = next(iter(par_textures(banks[bank]).values()))
            return build_par(par, textures)

        # Base keeps its exact eight materials, eight PTE records and four
        # occupied resource slots. Nose is moved to the original face slot.
        original = load(2577)
        parts = members(original)
        primary = make_primary(parts[0], base, source, materials, bindings, base_material)
        shadow = make_shadow(parts[5], base, source, materials, bindings)
        default_par = defaults(parts[4], {"eyebrow_color.gtf": "eyebrow", "eye_color.gtf": "eye",
                                         "eye_shape_color.gtf": "eye_shape", "mouth_color.gtf": "mouth",
                                         "skin_color.gtf": "skin"})
        defaults_map = par_textures(default_par)
        defaults_map["mouth_color.gtf"] = convert_gtf_format(defaults_map["mouth_color.gtf"], 0x87)
        default_par = build_par(default_par, defaults_map)
        save(2577, replace_members(original, {0: primary, 4: default_par, 5: shadow, 6: banks["skin"]}),
             "female skin, face, mouth, eye and eyebrow base")

        face_templates = [load(index) for index in range(2586, 2591)]
        depths = []
        for original in face_templates:
            native = members(original)[0]
            mesh = Mesh(records(native)[b"PME\x01"][0], Rig(native))
            depths.append(float(mesh.positions[:, 2].max()))
        skin_texture = next(texture for name, texture in par_textures(banks["skin"]).items()
                            if name.startswith("skin_color"))
        for variation, original in enumerate(face_templates):
            parts = members(original)
            modified = nose_variant(face, head, depths[variation]-depths[0])
            primary = make_primary(parts[0], modified, source, materials, bindings, one_material(0, 1))
            face_par = par_matching_formats(parts[4], {"face.gtf": skin_texture})
            save(2586+variation, replace_members(original, {0: primary, 4: face_par}),
                 f"donor nose option {variation} with donor skin UV atlas")

        hair_styles = [style]
        if actor == "runo":
            hair_styles.append(6)
        elif actor == "julie":
            hair_styles.append(7)
        boxes = cap_boxes(load)
        for hair_style in hair_styles:
            for variant in range(6):
                original = load(2770 + 6*hair_style + variant)
                parts = members(original)
                hair = anchored
                if variant:
                    hair = cap_fit_groups(hair, boxes[variant-1])
                hair_bindings = [binding_for(material, records(parts[0])[b"PTE\x01"])
                                 for material in records(parts[0])[b"PMA\x01"]]
                surface_id = next((i for i, name in enumerate(hair_bindings) if name == "hair"), 0)
                outline_id = next((i for i, name in enumerate(hair_bindings) if name == "outline"),
                                  surface_id)
                primary = make_primary(parts[0], hair, source, materials, bindings,
                                       one_material(surface_id, outline_id))
                replacements = {0: primary, 4: banks["hair_combined"]}
                if parts[5].startswith(b"PMD\x01"):
                    replacements[5] = make_shadow(parts[5], hair, source, materials, bindings)
                label = "without hat" if variant == 0 else f"fitted under cap {variant-1:02d}"
                save(2770 + 6*hair_style + variant,
                     replace_members(original, replacements),
                     f"six hair and six eyebrow colors, {label}")

        for part, model_id, start_b, start_e in (("top", 2593, 2599, 2635), ("bottom", 2671, 2677, 2713)):
            original = load(model_id + style)
            parts = members(original)
            section = records(parts[0])
            # Texture material order can differ per style; derive the IDs
            # from the original template rather than assuming top_00 order.
            by_binding = {binding_for(material, section[b"PTE\x01"]): i
                          for i, material in enumerate(section[b"PMA\x01"])}
            main_id, accent_id = by_binding[part], by_binding[part+"_e"]
            groups = clothes[part]
            choose = wear_materials(atlas, main_id, accent_id, by_binding["outline"])
            primary = make_primary(parts[0], groups, source, materials, bindings, choose)
            shadow = make_shadow(parts[5], groups, source, materials, bindings)
            original_textures = par_textures(parts[4])
            substitutions = {}
            for name in original_textures:
                if name.startswith(part+"_e"):
                    substitutions[name] = part+"_e_color"
                elif name.startswith(part):
                    substitutions[name] = part+"_color"
            save(model_id + style, replace_members(original, {0: primary, 4: defaults(parts[4], substitutions), 5: shadow}),
                 f"tailored {part}, independent base/accent material bindings")
            counts = defaultdict(int)
            for record in records(primary)[b"PME\x01"]:
                mesh = Mesh(record, Rig(primary))
                for material, faces in mesh.draws:
                    counts[material] += len(faces)
            manifest[part+"_color_triangles"] = {"base": counts[main_id], "accent": counts[accent_id]}
            for bank, start in ((part+"_color", start_b), (part+"_e_color", start_e)):
                variants = par_textures(banks[bank])
                for option, (name, texture) in enumerate(variants.items()):
                    index = start + 6*style + option
                    original_par = load(index)
                    native_name = next(iter(par_textures(original_par)))
                    save(index, build_par(original_par, {native_name: texture}), f"{bank} option {option}")

        original = load(2764 + style)
        parts = members(original)
        shoes = clothes["shoes"]
        primary = make_primary(parts[0], shoes, source, materials, bindings, one_material(0, 1), shoes=True)
        shadow = make_shadow(parts[5], shoes, source, materials, bindings)
        save(2764 + style, replace_members(original, {0: primary, 4: banks["shoes"], 5: shadow}),
             "matching shoe subset rig and six colors")
        for option in range(4):
            save(2578 + option, par_matching_formats(load(2578 + option), {
                     k: eye_variant(v, option, True) for k, v in par_textures(banks["eye"]).items()}),
                 f"six donor iris color alternatives for eye style {option:02d}")
            save(2582 + option, par_matching_formats(load(2582 + option), {
                     k: eye_variant(v, option) for k, v in par_textures(banks["eye_shape"]).items()}),
                 f"donor eye shape {option:02d}, five skin tones")
        for option in range(2):
            save(2591 + option, par_matching_formats(load(2591 + option), {
                     k: lipstick(v, True) if option == 1 and k.startswith("mouth_color") else v
                     for k, v in par_textures(banks["mouth"]).items()}),
                 f"donor mouth {option:02d}, five skin tones")
        accessories = work / "parts/accessories.bin"
        if accessories.exists():
            groups, _, accessory_materials, accessory_bindings = read_part(accessories)
            manifest["accessories"] = {
                "present_in_full_model": True,
                "bindings": sorted({binding_for(material, accessory_bindings)
                                    for material in accessory_materials}),
                "triangles": sum(len(faces) for _, _, _, draws in groups for _, faces in draws),
                "decision": "fixed donor props stay outside MC optional lens/cap/glove/mobile slots",
            }
        (output / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
        print(f"{actor}: {len(manifest['entries'])} native MC slot candidates", flush=True)


if __name__ == "__main__":
    main()
