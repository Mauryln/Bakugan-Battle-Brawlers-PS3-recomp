"""Retarget female player meshes to the PAL editable protagonist's bind rig.

Writes native working assets under mods/female-mc/work. No archive or game
state is modified. The part bundles are inputs for the future D00 overlay.
"""

import argparse
from collections import defaultdict
import hashlib
import json
import struct
from pathlib import Path

import numpy as np

from audit_female_mc import resources
from build_naga_assets import compress_segs, decompress_segs, parse_d00_bin, read_d00_entry
from white_naga_cinematics import euler
from white_naga_codec import encode_table, pmd_sections, u32


DONORS = (("runo", 911), ("julie", 920), ("chan_lee", 932),
          ("jewls", 947), ("jenny", 950), ("alice", 961))
HEAD = "Bip01_Head"
PELVIS = "Bip01_Pelvis"
RESTART = 0x7FFF
HEADER = 0xFC


def record_name(record, offset=12):
    return record[offset:offset + 32].split(b"\0", 1)[0].decode("ascii")


def records(pmd):
    return {magic: items for _, magic, items, _ in pmd_sections(pmd)}


class Rig:
    def __init__(self, pmd):
        self.nodes = records(pmd)[b"PTR\x01"]
        self.names = [record_name(node) for node in self.nodes]
        self.by_name = {name: index for index, name in enumerate(self.names)}
        self.parents = [struct.unpack_from(">i", node, 44)[0] for node in self.nodes]
        self.world = []
        for index, (node, parent) in enumerate(zip(self.nodes, self.parents)):
            if not -1 <= parent < index:
                raise ValueError("Unexpected PTR hierarchy")
            local = np.eye(4)
            if parent >= 0:
                translation, rotation, scale = (struct.unpack_from(">3f", node, offset)
                                                 for offset in (60, 76, 88))
                local[:3, :3] = np.asarray(euler(*rotation)) @ np.diag(scale)
                local[:3, 3] = translation
                local = self.world[parent] @ local
            self.world.append(local)
        self.world = np.asarray(self.world)
        self.inverse = np.linalg.inv(self.world)

    def verify_inverse(self, index, allow_orientation=False):
        # The file stores row-vector inverse binds at +0xCC. Unweighted
        # nodes can contain unrelated matrices, so verify only skin palettes.
        disk = np.asarray(struct.unpack_from(">16f", self.nodes[index], 0xCC)).reshape(4, 4).T
        error = float(np.max(np.abs(self.world[index] @ disk - np.eye(4))))
        if error > 0.003 and allow_orientation:
            pivot_error = np.linalg.norm(np.linalg.inv(disk)[:3, 3] - self.world[index, :3, 3])
            if pivot_error < 0.003:
                return error
        if error > 0.003:
            raise ValueError(f"Invalid inverse bind {self.names[index]}: {error:.5f}")
        return error


def canonical_name(name):
    return name.split(":")[-1]


def bone_target(name, actor, target):
    name = canonical_name(name)
    if actor == "runo" and name in ("Bip01_Ponytail_1", "Bip01_Ponytail_11"):
        return "Bip01_hair_L"
    if actor == "runo" and name in ("Bip01_Ponytail_2", "Bip01_Ponytail_21"):
        return "Bip01_hair_R"
    if name in target.by_name:
        return name

    aliases = {
        "Bip01_Ponytail_11": "Bip01_Ponytail_1", "Bip01_Ponytail_21": "Bip01_Ponytail_2",
        "Bip01_Ponytail_3": "Bip01_Ponytail_2", "Bip01_yure_Upper": "Bip01_hair_front",
        "Bip01_yure_Hairfront": "Bip01_hair_front", "Bip01_Hair_Top": HEAD,
        "Bip01_Hair_Front": "Bip01_hair_front", "Bip01_Hair_Back": "Bip01_hair_back",
        "Bip01_yure_Hair_front": "Bip01_hair_front", "Bip01_yure_Hair_front01": "Bip01_hair_front",
        "Bip01_yure_Hair_front02": "Bip01_hair_front", "Bip01_yure_Hair_back": "Bip01_hair_back",
        "Bip01_Skirt01": PELVIS, "Bip01_Skirt02": PELVIS, "Bip01_Tail": PELVIS,
        "Bip01_yure_wear_back01": "Bip01_wear_back", "Bip01_yure_wear_front01": "Bip01_Spine",
    }
    for side in "LR":
        for suffix in ("ForeTwist", "ForeTwist1", "ForeArm_Twist"):
            aliases[f"Bip01_{side}_{suffix}"] = f"Bip01_twist_forearm{side}"
        for suffix in ("UpArmTwist", "UpperArm_Twist"):
            aliases[f"Bip01_{side}_{suffix}"] = f"Bip01_twist_upperarm{side}"
        for prefix in ("HairSide_", "Hair_Side_", "SideHair_", "yure_Hair_"):
            aliases[f"Bip01_{prefix}{side}"] = f"Bip01_hair_{side}"
        aliases[f"Bip01_{side}_Toe0Nub"] = f"Bip02_{side}_Toe0Nub"
        aliases[f"Bip01_{side}_Arm_Ribbon"] = f"Bip01_{side}_UpperArm"
        aliases[f"Bip01_Wear_{side}"] = f"Bip01_wear_bottom_{side}"
        aliases[f"Bip01_yure_wear_{side}01"] = f"Bip01_wear_{side}"
        for number in (1, 2):
            aliases[f"Bip01_{side}_Skirt0{number}"] = f"Bip01_wear_bottom_{side}"
            for location in ("front", "back"):
                aliases[f"Bip01_yure_Wear_{location}_{side}{number}"] = f"Bip01_wear_bottom_{side}"
    if name not in aliases or aliases[name] not in target.by_name:
        raise ValueError(f"Unmapped skin influence {actor}: {name}")
    return aliases[name]


def geometry_anchor(name, source, index, actor, target):
    """Keep the shape of donor-specific secondary chains in their parent frame."""
    lower = name.lower()
    if any(term in lower for term in ("hair", "ponytail", "yure_upper")):
        return source.by_name[HEAD], target.by_name[HEAD]
    if lower.endswith("toe0nub"):
        parent = source.parents[index]
        return parent, target.by_name[canonical_name(source.names[parent])]
    if any(term in lower for term in ("skirt", "wear", "tail", "ribbon")):
        parent = source.parents[index]
        while parent >= 0:
            ancestor = canonical_name(source.names[parent])
            if ancestor in target.by_name and not any(t in ancestor.lower() for t in ("wear", "skirt", "tail")):
                return parent, target.by_name[ancestor]
            parent = source.parents[parent]
    return index, target.by_name[bone_target(name, actor, target)]


class Mesh:
    def __init__(self, record, rig):
        self.record = record
        self.kind = u32(record, 0x40)
        self.stride = {0x187: 52, 0x181: 36, 0x183: 44}.get(self.kind, 0)
        self.count = u32(record, 0x44)
        if (u32(record, 4) != HEADER or not self.stride or not self.count
                or u32(record, 0x48) != 0 or u32(record, 0x4C) != self.stride * self.count):
            raise ValueError("Unsupported weighted PME vertex layout")
        vertex_end = HEADER + self.count * self.stride
        self.vertices = np.frombuffer(record[HEADER:vertex_end], dtype=np.uint8).reshape(self.count, self.stride).copy()
        self.positions = self.vertices[:, :12].copy().view(">f4").astype(np.float64)
        self.weights = self.vertices[:, -20:-4].copy().view(">f4").astype(np.float64)
        self.indices = self.vertices[:, -4:].copy()
        palette_count = u32(record, 0x68)
        palette_offset = HEADER + u32(record, 0x6C)
        if palette_count == 0 or palette_count * 4 != u32(record, 0x70):
            raise ValueError("Unexpected PME palette size")
        self.palette = np.array(struct.unpack_from(f">{palette_count}I", record, palette_offset))
        if (palette_offset + palette_count * 4 + 4 != len(record)
                or u32(record, len(record) - 4) != u32(record, 0x30)
                or np.max(self.palette) >= len(rig.nodes) or np.max(self.indices) >= palette_count):
            raise ValueError("PME palette or mesh node outside valid range")
        if not np.isfinite(self.positions).all() or not np.isfinite(self.weights).all():
            raise ValueError("Non-finite PME vertex")
        if np.min(self.weights) < -1e-6 or np.max(np.abs(self.weights.sum(axis=1) - 1)) > 0.025:
            raise ValueError("Unexpected skin weight normalization")
        self.draws = []
        index_offset = HEADER + u32(record, 0x54)
        descriptor_offset = HEADER + u32(record, 0x60)
        raw_indices = np.frombuffer(record[index_offset:descriptor_offset], dtype=">u2")
        for i in range(u32(record, 0x5C)):
            material, first, count, mode, low, high = struct.unpack_from(">6I", record, descriptor_offset + 24*i)
            if first + count > len(raw_indices) or not 0 <= low <= high < self.count:
                raise ValueError("PME draw out of bounds")
            values = raw_indices[first:first+count].tolist()
            if any(v != RESTART and not low <= v <= high for v in values):
                raise ValueError("PME index outside draw range")
            faces = triangles(values, mode)
            self.draws.append((material, np.asarray(faces, dtype=np.int32).reshape(-1, 3)))


def constrain_bind_edges(mesh, positions):
    """Limit sharp rest-space distortions without altering skin weights.

    Weld coincident UV seam vertices in the correction graph. The small
    position-only correction is bounded relative to the remapped bind pose.
    Several MC joints have a different spacing and abrupt donor weight
    changes near the wrist, neck or ankle otherwise stretch short edges.
    """
    _, weld = np.unique(np.rint(mesh.positions * 10000).astype(np.int64), axis=0, return_inverse=True)
    count = int(weld.max()) + 1
    multiplicity = np.bincount(weld, minlength=count)[:, None]
    source = np.zeros((count, 3))
    desired = np.zeros_like(source)
    np.add.at(source, weld, mesh.positions)
    np.add.at(desired, weld, positions)
    source /= multiplicity
    desired /= multiplicity
    faces = np.concatenate([faces for _, faces in mesh.draws])
    edges = np.concatenate((faces[:, [0, 1]], faces[:, [1, 2]], faces[:, [2, 0]]))
    edges = np.unique(np.sort(weld[edges], axis=1), axis=0)
    a, b = edges.T
    rest = np.linalg.norm(source[a] - source[b], axis=1)
    eligible = rest > .03
    a, b, rest = a[eligible], b[eligible], rest[eligible]
    solved = desired.copy()
    for _ in range(6):
        delta = solved[b] - solved[a]
        length = np.linalg.norm(delta, axis=1)
        wanted = np.clip(length, rest*.67, rest*1.5)
        bad = np.abs(length-wanted) > 1e-5
        correction = delta[bad] * ((length[bad] - wanted[bad]) / np.maximum(length[bad], 1e-8))[:, None] * .5
        accum = np.zeros_like(solved)
        np.add.at(accum, a[bad], correction)
        np.add.at(accum, b[bad], -correction)
        degree = np.bincount(np.concatenate((a[bad], b[bad])), minlength=count)
        solved += accum / np.maximum(1, degree)[:, None]
        offset = solved-desired
        magnitude = np.linalg.norm(offset, axis=1)
        solved = desired + offset * np.minimum(1., .9/np.maximum(magnitude, 1e-8))[:, None]
    return solved[weld]


def triangles(values, mode):
    if mode == 0:
        if len(values) % 3 or RESTART in values:
            raise ValueError("Malformed triangle list")
        return [tuple(values[i:i+3]) for i in range(0, len(values), 3) if len(set(values[i:i+3])) == 3]
    if mode != 1:
        raise ValueError(f"Unsupported topology {mode}")
    result, strip = [], []
    for value in values:
        if value == RESTART:
            strip.clear()
            continue
        strip.append(value)
        if len(strip) >= 3:
            a, b, c = strip[-3:]
            if len({a, b, c}) == 3:
                result.append((b, a, c) if len(strip) % 2 == 0 else (a, b, c))
    return result


def retarget(mesh, source, target, actor):
    source_ids = mesh.palette[mesh.indices]
    active = set(source_ids[mesh.weights > 1e-8].tolist())
    destination, transforms, errors = {}, {}, []
    for index in sorted(active):
        name = source.names[index]
        destination[index] = target.by_name[bone_target(name, actor, target)]
        anchor_source, anchor_target = geometry_anchor(name, source, index, actor, target)
        # Some secondary leaf binds have a mirrored basis or scale/shear.
        # Accept that only for an explicitly mapped parent anchor, when
        # the stored and hierarchical joint pivots agree.
        errors.append(source.verify_inverse(index, allow_orientation=anchor_source != index))
        transforms[index] = target.world[anchor_target] @ source.inverse[anchor_source]

    pos = np.zeros_like(mesh.positions)
    normal = np.zeros_like(pos) if mesh.kind == 0x187 else None
    if normal is not None:
        input_normals = mesh.vertices[:, 16:22].copy().view(">i2").astype(np.float64) / 32767
    weights = mesh.weights.clip(0)
    weights /= weights.sum(axis=1, keepdims=True)
    mapped = np.zeros_like(source_ids)
    for column in range(4):
        for index in np.unique(source_ids[:, column][weights[:, column] > 0]):
            mask = (source_ids[:, column] == index) & (weights[:, column] > 0)
            transform = transforms[index]
            weight = weights[mask, column, None]
            pos[mask] += (mesh.positions[mask] @ transform[:3, :3].T + transform[:3, 3]) * weight
            if normal is not None:
                normal[mask] += (input_normals[mask] @ np.linalg.inv(transform[:3, :3])) * weight
            mapped[mask, column] = destination[index]

    # Collapse multiple donor joints that map to a single MC influence.
    for column in range(1, 4):
        for previous in range(column):
            mask = (mapped[:, column] == mapped[:, previous]) & (weights[:, column] > 0)
            weights[mask, previous] += weights[mask, column]
            weights[mask, column] = 0
    pos = constrain_bind_edges(mesh, pos)
    palette = sorted(set(mapped[weights > 0].tolist()))
    local_indices = np.zeros_like(mesh.indices)
    for slot, index in enumerate(palette):
        local_indices[(mapped == index) & (weights > 0)] = slot
    vertices = mesh.vertices.copy()
    vertices[:, :12] = pos.astype(">f4").view(np.uint8).reshape(-1, 12)
    if normal is not None:
        lengths = np.linalg.norm(normal, axis=1)
        valid = lengths > 1e-8
        normal[valid] /= lengths[valid, None]
        encoded = np.rint(np.clip(normal, -1, 1) * 32767).astype(">i2")
        vertices[:, 16:22] = encoded.view(np.uint8).reshape(-1, 6)
        # Native 4xSNORM16 normal repeats Z in the fourth lane.
        vertices[:, 22:24] = vertices[:, 20:22]
    vertices[:, -20:-4] = weights.astype(">f4").view(np.uint8).reshape(-1, 16)
    vertices[:, -4:] = local_indices
    if not np.isfinite(pos).all() or np.max(np.abs(pos)) > 300:
        raise ValueError("Retarget produced invalid model coordinates")
    if mesh.kind == 0x187 and not np.array_equal(vertices[:, 24:32], mesh.vertices[:, 24:32]):
        raise ValueError("Retarget changed UV coordinates")
    return vertices, np.asarray(palette), pos, destination, max(errors, default=0.)


def make_mesh(template, vertices, palette, draws, node, mesh_index):
    """Emit one mesh with one native triangle strip per nondegenerate face."""
    stride = vertices.shape[1]
    if len(vertices) >= RESTART or not len(vertices) or len(palette) > 255:
        raise ValueError("Mesh exceeds the native vertex or palette range")
    stream = vertices.tobytes()
    indices, descriptors = [], []
    for material, faces in draws:
        if not len(faces):
            continue
        first = len(indices)
        for face in faces:
            indices.extend((*map(int, face), RESTART))
        descriptors.append((material, first, len(indices) - first, 1,
                            int(faces.min()), int(faces.max())))
    # Preserve the trailing restart between draws; native count excludes
    # the final one, which is retained as the alignment word in the payload.
    last = descriptors[-1]
    descriptors[-1] = (*last[:2], last[2] - 1, *last[3:])
    index_bytes = struct.pack(f">{len(indices)}H", *indices)
    desc_bytes = b"".join(struct.pack(">6I", *desc) for desc in descriptors)
    bone_bytes = struct.pack(f">{len(palette)}I", *palette)
    end_vertex = len(stream)
    end_index = end_vertex + len(index_bytes)
    end_desc = end_index + len(desc_bytes)
    end_bones = end_desc + len(bone_bytes)
    header = bytearray(template[:HEADER])
    values = {0: mesh_index, 0x30: node, 0x44: len(vertices), 0x48: 0, 0x4C: end_vertex,
              0x50: len(indices)-1, 0x54: end_vertex, 0x58: len(index_bytes), 0x5C: len(descriptors),
              0x60: end_index, 0x64: len(desc_bytes), 0x68: len(palette), 0x6C: end_desc,
              0x70: len(bone_bytes), 0xB4: end_bones, 0xCC: end_bones+4}
    for offset, value in values.items():
        struct.pack_into(">I", header, offset, value)
    positions = vertices[:, :12].copy().view(">f4").astype(np.float64)
    low, high = positions.min(axis=0), positions.max(axis=0)
    center = (low + high) / 2
    radius = np.linalg.norm(positions - center, axis=1).max()
    struct.pack_into(">3f", header, 0x90, *low)
    struct.pack_into(">3f", header, 0xA0, *high)
    struct.pack_into(">6f", header, 0xDC, *center, radius, radius, radius)
    return bytes(header) + stream + index_bytes + desc_bytes + bone_bytes + struct.pack(">I", node)


def merge_draws(groups, target, mesh_index=0, node=99, template_record=None):
    # The source records have independent local palettes. Build a new common
    # palette with indices into the unchanged MC skeleton.
    palette = sorted({int(bone) for _, _, p, _ in groups for bone in p})
    palette_index = {bone: i for i, bone in enumerate(palette)}
    vertex_chunks, draw_chunks, cursor = [], [], 0
    template = groups[0][0].record if template_record is None else template_record
    for mesh, converted, local_palette, draws in groups:
        for material, faces in draws:
            if not len(faces):
                continue
            unique, remap = np.unique(faces, return_inverse=True)
            chunk = converted[unique].copy()
            lookup = np.asarray([palette_index[int(bone)] for bone in local_palette], dtype=np.uint8)
            chunk[:, -4:] = lookup[chunk[:, -4:]]
            vertex_chunks.append(chunk)
            draw_chunks.append((material, remap.reshape(-1, 3) + cursor))
            cursor += len(chunk)
    if not draw_chunks:
        return None
    if template_record is not None:
        # Emit one draw per material, as in the native editable body.
        by_material = {}
        for material, faces in draw_chunks:
            by_material.setdefault(material, []).append(faces)
        draw_chunks = [(material, np.concatenate(parts)) for material, parts in sorted(by_material.items())]
    data = make_mesh(template, np.concatenate(vertex_chunks), palette, draw_chunks, node, mesh_index)
    verified = Mesh(data, target)
    if sum(len(faces) for _, faces in verified.draws) != sum(len(faces) for _, faces in draw_chunks):
        raise ValueError("Native mesh rebuild lost faces")
    return data


def rebuild_pmd(template, target, meshes, materials, bindings):
    # Keep the native MC root, transforms, names, hierarchy and mesh nodes.
    # Inverse binds are valid only for bones originally used by a piece;
    # recompute them for the new weighted palettes in the exact MC bind pose.
    used = set()
    for mesh in meshes:
        used.update(Mesh(mesh, target).palette.tolist())
    nodes = [bytearray(node) for node in target.nodes]
    for index in used:
        struct.pack_into(">16f", nodes[index], 0xCC, *target.inverse[index].T.flatten())
    replacements = {b"PTR\x01": nodes, b"PME\x01": meshes,
                    b"PMA\x01": materials, b"PTE\x01": bindings}
    result = bytearray(template[:u32(template, 8)])
    for offset, magic, _, end in pmd_sections(template):
        if magic in replacements:
            header = template[offset:offset+32]
            if replacements[magic]:
                result.extend(encode_table(header, replacements[magic]))
            else:
                empty = bytearray(header)
                struct.pack_into(">II", empty, 12, 0, 0)
                result.extend(empty)
        else:
            result.extend(template[offset:end])
    result.extend(b"\0" * (-len(result) % 16))
    check = Rig(bytes(result))
    if check.names != target.names or check.parents != target.parents or not np.array_equal(check.world, target.world):
        raise ValueError("Retarget changed the MC skeleton")
    for index in used:
        check.verify_inverse(index)
    return bytes(result)


def package(members):
    result = bytearray((4 + 8*len(members) + 15) & ~15)
    struct.pack_into(">I", result, 0, 2*len(members))
    for i, member in enumerate(members):
        if not member:
            continue
        result.extend(b"\0" * (-len(result) % 16))
        struct.pack_into(">II", result, 4+8*i, len(result), len(member))
        result.extend(member)
    result.extend(b"\0" * (-len(result) % 16))
    return bytes(result)


def binding_for(material, bindings):
    index = struct.unpack_from(">i", material, 0xBC)[0]
    if index < 0:
        return "outline"
    return record_name(bindings[index], 44).lower()


def classify(binding, height, neck, waist, ankle):
    if binding.endswith("_hair"):
        return np.full(len(height), "hair", dtype="U12")
    if binding.endswith(("_eye", "_face", "_mayu")):
        return np.full(len(height), "eyes", dtype="U12")
    if binding.endswith("_mouth"):
        return np.full(len(height), "head", dtype="U12")
    if binding.endswith("_skin"):
        return np.where(height >= neck, "head", "body")
    if binding.endswith("_wear"):
        return np.where(height >= waist, "top", np.where(height >= ankle, "bottom", "shoes"))
    return np.full(len(height), "accessories", dtype="U12")


def split_surfaces(meshes, source, target, actor, materials, bindings):
    groups = defaultdict(list)
    report = {"vertices": 0, "triangles": 0, "max_source_bind_error": 0., "bone_map": {}}
    edge_ratios = []
    neck = source.world[source.by_name["Bip01_Neck"], 1, 3]
    waist = source.world[source.by_name[PELVIS], 1, 3] + 4
    ankle = source.world[source.by_name["Bip01_L_Foot"], 1, 3] + 5
    for record in meshes:
        mesh = Mesh(record, source)
        vertices, palette, positions, mapping, error = retarget(mesh, source, target, actor)
        report["max_source_bind_error"] = max(report["max_source_bind_error"], error)
        report["bone_map"].update({source.names[a]: target.names[b] for a, b in mapping.items()})
        report["vertices"] += mesh.count
        report["triangles"] += sum(len(faces) for _, faces in mesh.draws)
        if mesh.kind != 0x187:
            groups["outline"].append((mesh, vertices, palette, mesh.draws))
            continue
        faces = np.concatenate([faces for _, faces in mesh.draws])
        edges = np.concatenate((faces[:, [0, 1]], faces[:, [1, 2]], faces[:, [2, 0]]))
        rest = np.linalg.norm(mesh.positions[edges[:, 0]] - mesh.positions[edges[:, 1]], axis=1)
        new = np.linalg.norm(positions[edges[:, 0]] - positions[edges[:, 1]], axis=1)
        valid = rest > .03
        edge_ratios.extend((new[valid] / rest[valid]).tolist())
        groups["surface"].append((mesh, vertices, palette, mesh.draws))
        assigned = defaultdict(list)
        for material, faces in mesh.draws:
            binding = binding_for(materials[material], bindings)
            category = classify(binding, mesh.positions[faces, 1].mean(axis=1), neck, waist, ankle)
            for part in np.unique(category):
                assigned[str(part)].append((material, faces[category == part]))
        for part, draws in assigned.items():
            groups[part].append((mesh, vertices, palette, draws))
    ratios = np.array(edge_ratios)
    report["bind_edge_ratios"] = {"p01": float(np.percentile(ratios, 1)),
                                  "p99": float(np.percentile(ratios, 99)),
                                  "over_1_5_percent": float(100*np.mean(ratios > 1.5)),
                                  "under_0_67_percent": float(100*np.mean(ratios < .67))}
    return groups, report


def assign_outline(groups):
    """Associate the author's outline triangles with the closest surface part."""
    points, labels = [], []
    for part, entries in groups.items():
        if part in ("surface", "outline"):
            continue
        for mesh, _, _, draws in entries:
            for _, faces in draws:
                centers = mesh.positions[faces].mean(axis=1)
                points.append(centers)
                labels.extend([part] * len(centers))
    points = np.concatenate(points).astype(np.float32)
    labels = np.asarray(labels)
    point_norm = (points * points).sum(axis=1)
    assigned = defaultdict(list)
    for mesh, vertices, palette, draws in groups["outline"]:
        by_part = defaultdict(list)
        for material, faces in draws:
            centers = mesh.positions[faces].mean(axis=1).astype(np.float32)
            nearest = []
            for start in range(0, len(centers), 256):
                chunk = centers[start:start+256]
                # The query norm is constant across candidates and cancels.
                distance = point_norm[None, :] - 2 * (chunk @ points.T)
                nearest.extend(np.argmin(distance, axis=1))
            category = labels[nearest]
            for part in np.unique(category):
                by_part[str(part)].append((material, faces[category == part]))
        for part, part_draws in by_part.items():
            assigned[part].append((mesh, vertices, palette, part_draws))
    return assigned


def retarget_shadow(pmd, template, target, actor):
    source = Rig(pmd)
    section_map = records(pmd)
    groups = []
    for record in section_map[b"PME\x01"]:
        mesh = Mesh(record, source)
        vertices, palette, _, _, _ = retarget(mesh, source, target, actor)
        groups.append((mesh, vertices, palette, mesh.draws))
    shadow = merge_draws(groups, target)
    return rebuild_pmd(template, target, [shadow], section_map[b"PMA\x01"], section_map[b"PTE\x01"])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--usrdir", type=Path, default=Path("game/PS3_GAME/USRDIR"))
    parser.add_argument("--out", type=Path, default=Path("mods/female-mc/work"))
    parser.add_argument("--actors", nargs="+", choices=[actor for actor, _ in DONORS],
                        default=[actor for actor, _ in DONORS])
    args = parser.parse_args()
    entries = parse_d00_bin(args.usrdir / "D00.BIN")
    arc = args.usrdir / "D00.ARC"

    def load(index):
        return decompress_segs(read_d00_entry(arc, entries, index))

    if entries[2577][1] != "player/edit/base.bin":
        raise ValueError("PAL D00 protagonist table not found")
    template = next(raw for _, raw in resources(load(2577)) if raw.startswith(b"PMD\x01"))
    target = Rig(template)
    if len(target.nodes) != 101 or sum(name.startswith("Bip01") for name in target.names) != 82:
        raise ValueError("Unexpected MC bind rig")
    args.out.mkdir(parents=True, exist_ok=True)
    manifest = {"region": "PAL", "mc_base_id": 2577, "mc_bip01_nodes": 82, "actors": {}}
    for actor, index in DONORS:
        if actor not in args.actors:
            continue
        original = load(index)
        sections = resources(original)
        pmd = next(raw for _, raw in sections if raw.startswith(b"PMD\x01"))
        par = next(raw for _, raw in sections if raw.startswith(b"PAR\x02"))
        source = Rig(pmd)
        section_map = records(pmd)
        materials, bindings = section_map[b"PMA\x01"], section_map[b"PTE\x01"]
        groups, report = split_surfaces(section_map[b"PME\x01"], source, target, actor, materials, bindings)
        out = args.out / actor
        out.mkdir(parents=True, exist_ok=True)
        surface = merge_draws(groups["surface"], target)
        outline = merge_draws(groups["outline"], target, mesh_index=1, node=100)
        full_pmd = rebuild_pmd(template, target, [surface, outline], materials, bindings)
        shadow_pmd = next(raw for _, raw in sections[1:] if raw.startswith(b"PMD\x01"))
        shadow = retarget_shadow(shadow_pmd, template, target, actor)
        full = package([full_pmd, par, shadow])
        (out / "retargeted.bin").write_bytes(compress_segs(full))
        report["retargeted_sha256"] = hashlib.sha256(full).hexdigest()
        report["source_id"] = index
        report["parts"] = {}
        part_dir = out / "parts"
        part_dir.mkdir(exist_ok=True)
        outlines = assign_outline(groups)
        for part, draws in groups.items():
            if part in ("surface", "outline"):
                continue
            mesh = merge_draws(draws, target)
            line = merge_draws(outlines[part], target, mesh_index=1, node=100) if outlines[part] else None
            native = rebuild_pmd(template, target, [mesh, line] if line else [mesh], materials, bindings)
            (part_dir / f"{part}.bin").write_bytes(compress_segs(package([native, par])))
            checked = Mesh(mesh, target)
            report["parts"][part] = {"vertices": checked.count,
                                     "triangles": sum(len(faces) for _, faces in checked.draws),
                                     "outline_triangles": sum(len(faces) for _, faces in Mesh(line, target).draws) if line else 0,
                                     "bindings": sorted({binding_for(materials[m], bindings) for m, _ in checked.draws})}
        full_faces = sum(len(t) for _, t in Mesh(surface, target).draws)
        if full_faces != sum(info["triangles"] for info in report["parts"].values()):
            raise ValueError(f"Material partition lost faces for {actor}")
        if sum(len(faces) for _, faces in Mesh(outline, target).draws) != sum(
                info["outline_triangles"] for info in report["parts"].values()):
            raise ValueError(f"Outline partition lost faces for {actor}")
        report["surface_triangles"] = full_faces
        manifest["actors"][actor] = report
        print(f"{actor}: {len(report['parts'])} parts, {full_faces} surface triangles, "
              f"{len(report['bone_map'])} mapped bones", flush=True)
    (args.out / "rig_manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
