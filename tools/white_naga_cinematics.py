#!/usr/bin/env python3
"""Build White Naga's original opening and victory PMT animations.

The existing dispatcher selects U_1 slot 1 for the pop-out presentation and
slot 11 for victory (see docs/NAGA_FASE2.md). The source PMT graph, timing
windows and every other combat slot are preserved. Starting/ending transforms
blend into the local base mod's poses. The middle of each clip is authored from
the native Naga bind rig, with independent wing, neck, tail and root motion.
"""
from __future__ import annotations

import argparse
import bisect
import hashlib
import json
import math
import struct
from dataclasses import dataclass
from pathlib import Path

from build_naga_assets import compress_segs, decompress_segs, parse_d00_bin, read_d00_entry


FPS = 30
FIXED = 2048
AXES = "XYZ"
CHANNEL_HEADER = 0x60
TARGET_SLOTS = {0: "popout", 1: "battle_idle", 11: "victory"}
STORY_HOVER_INDEX = 5397
STORY_HOVER_NAME = "bakugan/motion/MEV_019_66_NAGA_U.bin"
STORY_HOVER_CLIP = 3


def u32(data: bytes, offset: int) -> int:
    return struct.unpack_from(">I", data, offset)[0]


def le32(data: bytes, offset: int) -> int:
    return struct.unpack_from("<I", data, offset)[0]


def window(clip: bytes) -> tuple[float, float]:
    return struct.unpack_from(">ff", clip, 0x14)


def sample_count(clip: bytes) -> int:
    start, end = window(clip)
    return round(end * FPS) - round(start * FPS) + 1


@dataclass(frozen=True)
class Node:
    name: str
    parent: int
    position: tuple[float, float, float]
    rotation: tuple[float, float, float]
    scale: tuple[float, float, float]


def read_rig(model: bytes) -> list[Node]:
    pos, length = struct.unpack_from(">II", model, 0x34)
    data = model[pos:pos + length]
    if len(data) != length or data[:4] != b"PMD\x01" or data[0x10:0x14] != b"PTR\x01":
        raise ValueError("Expected a native Naga PMD rig in U_2 slot 6")
    count = u32(data, 0x20)
    if not 5 <= count <= 256:
        raise ValueError("Unexpected PTR node count")
    records = 0x30 + 8 * count
    nodes = []
    for i in range(count):
        off = records + u32(data, 0x30 + 4 * i)
        if off + 0x64 > len(data):
            raise ValueError("PTR record outside model")
        name = data[off + 0x0c:off + 0x2c].split(b"\x00", 1)[0].decode("ascii")
        parent = struct.unpack_from(">i", data, off + 0x2c)[0]
        if parent >= i or parent < -1:
            raise ValueError(f"Invalid PTR parent for {name}")
        transforms = tuple(struct.unpack_from(">3f", data, off + n) for n in (0x3c, 0x4c, 0x58))
        nodes.append(Node(name, parent, *transforms))
    if [node.name for node in nodes[1:5]] != ["_66_Naga_root", "base", "naga", "Bip01"]:
        raise ValueError("Naga rig identifiers do not match the PAL motion graph")
    if not math.isclose(nodes[3].rotation[0], -math.pi / 2, abs_tol=.03):
        raise ValueError("Unexpected Naga bind coordinate system")
    return nodes


@dataclass(frozen=True)
class Curve:
    times: tuple[float, ...]
    values: tuple[float, ...]

    def at(self, t: float) -> float:
        index = bisect.bisect_right(self.times, t)
        if index == 0:
            return self.values[0]
        if index == len(self.times):
            return self.values[-1]
        a, b = self.times[index - 1:index + 1]
        return mix(self.values[index - 1], self.values[index], (t - a) / (b - a))


def channels(clip: bytes) -> tuple[int, dict[str, bytes]]:
    if clip[:4] != b"PMT\x01":
        raise ValueError("Expected PMT signature")
    graph = u32(clip, 8)
    if clip[graph:graph + 4] != b"PCG\x01":
        raise ValueError("Expected PCG signature")
    start = graph + le32(clip, graph + 0x1c)
    if clip[start:start + 4] != b"PCU\x01":
        raise ValueError("Expected PCU signature")
    count = u32(clip, start + 0x10)
    table, sizes, body, end = (u32(clip, start + 8), le32(clip, start + 0x14),
                                le32(clip, start + 0x18), le32(clip, start + 0x1c))
    if not count or (table, sizes, body) != (0x20, 0x20 + 4 * count, 0x20 + 8 * count):
        raise ValueError("Unexpected PCU table layout")
    if start + end > len(clip) or any(clip[start + end:]):
        raise ValueError("Unexpected data after PCU")
    result = {}
    cursor = 0
    for i in range(count):
        offset = u32(clip, start + table + 4 * i)
        length = u32(clip, start + sizes + 4 * i)
        if offset != cursor or length < CHANNEL_HEADER or offset + length > end - body:
            raise ValueError("Invalid PCU channel extent")
        record = clip[start + body + offset:start + body + offset + length]
        name = record[0x0c:0x2c].split(b"\x00", 1)[0].decode("ascii")
        if not name or name in result:
            raise ValueError("Empty or duplicate PCU channel")
        result[name] = record
        cursor += length
    if cursor != end - body:
        raise ValueError("PCU table does not cover its data")
    return start, result


def decode(clip: bytes, record: bytes) -> Curve:
    count, _, size, encoding = struct.unpack_from(">4I", record, 0x4c)
    if not count or encoding not in (1, 2, 3, 4):
        raise ValueError("Invalid PMT channel format")
    stride = (20, 16, 4, 2)[encoding - 1]
    if size != count * stride or len(record) != CHANNEL_HEADER + size:
        raise ValueError("Invalid PMT channel size")
    if encoding in (1, 2):
        keys = [struct.unpack_from(">ff" if encoding == 1 else ">fh",
                                   record, CHANNEL_HEADER + stride * i) for i in range(count)]
        times = tuple(t for t, _ in keys)
        values = tuple(v if encoding == 1 else v / FIXED for _, v in keys)
    else:
        start, end = window(clip)
        n = sample_count(clip)
        if count == 1:
            times = (start,)
        elif count == 2 and n > 2:
            times = (start, end)
        elif count in (n, n + 1):
            times = tuple(start + i / FPS for i in range(count))
        else:
            raise ValueError(f"Unexpected regular track length {count} for {n} frames")
        raw = struct.unpack_from(f">{count}{'f' if encoding == 3 else 'h'}", record, CHANNEL_HEADER)
        values = raw if encoding == 3 else tuple(v / FIXED for v in raw)
    if not all(math.isfinite(v) for v in (*times, *values)):
        raise ValueError("Non-finite PMT key")
    return Curve(times, values)


def rebuild_clip(clip: bytes, motion: dict[str, list[float]]) -> bytes:
    start, records = channels(clip)
    if motion.keys() - records.keys():
        raise ValueError("A generated channel is absent from the native PCG")
    n = sample_count(clip)
    payload = bytearray()
    offsets, sizes = [], []
    for name, old in records.items():
        record = bytearray(old)
        if name in motion:
            values = motion[name]
            if len(values) != n or not all(math.isfinite(v) for v in values):
                raise ValueError(f"Invalid generated samples for {name}")
            rotation = name.rsplit("_", 1)[1].startswith("rotate")
            if rotation:
                # Regular PMT rotations have one duplicate terminal sample.
                quant = [round(v * FIXED) for v in (*values, values[-1])]
                if any(not -32768 <= v <= 32767 for v in quant):
                    raise ValueError(f"Rotation exceeds PMT representation: {name}")
                encoded = struct.pack(f">{len(quant)}h", *quant)
            else:
                encoded = struct.pack(f">{n}f", *values)
            struct.pack_into(">4I", record, 0x4c, n + int(rotation), 0, len(encoded),
                             4 if rotation else 3)
            record[CHANNEL_HEADER:] = encoded
        offsets.append(len(payload))
        sizes.append(len(record))
        payload.extend(record)
    count = len(records)
    header = bytearray(clip[start:start + 0x20])
    struct.pack_into(">3I", header, 8, 0x20, len(payload), count)
    struct.pack_into("<3I", header, 0x14, 0x20 + 4 * count, 0x20 + 8 * count,
                     0x20 + 8 * count + len(payload))
    result = clip[:start] + header + struct.pack(f">{2 * count}I", *offsets, *sizes) + payload
    result += bytes((-len(result)) % 16)
    # Reparse the complete emitted file. Graph and unchanged records must match.
    new_start, new_records = channels(result)
    if result[:new_start] != clip[:start] or tuple(new_records) != tuple(records):
        raise AssertionError("PMT graph changed while encoding records")
    for name, record in new_records.items():
        if name not in motion and record != records[name]:
            raise AssertionError(f"Untouched PMT record changed: {name}")
        decode(result, record)
    return result


def mix(a: float, b: float, t: float) -> float:
    return a + (b - a) * t


def smooth(a: float, b: float, t: float) -> float:
    x = min(1., max(0., (t - a) / (b - a)))
    return x * x * (3 - 2 * x)


def pulse(a: float, b: float, c: float, d: float, t: float) -> float:
    return smooth(a, b, t) * (1 - smooth(c, d, t))


def near(angle: float, reference: float) -> float:
    return reference + math.remainder(angle - reference, math.tau)


def product(a, b):
    return tuple(tuple(sum(x * y for x, y in zip(row, col)) for col in zip(*b)) for row in a)


def apply(matrix, vector):
    return tuple(sum(a * b for a, b in zip(row, vector)) for row in matrix)


def euler(x: float, y: float, z: float):
    cx, sx = math.cos(x), math.sin(x)
    cy, sy = math.cos(y), math.sin(y)
    cz, sz = math.cos(z), math.sin(z)
    return (
        (cz * cy, cz * sy * sx - sz * cx, cz * sy * cx + sz * sx),
        (sz * cy, sz * sy * sx + cz * cx, sz * sy * cx - cz * sx),
        (-sy, cy * sx, cy * cx),
    )


def angles(matrix, previous):
    y = math.asin(min(1., max(-1., -matrix[2][0])))
    if abs(math.cos(y)) > 1e-5:
        x = math.atan2(matrix[2][1], matrix[2][2])
        z = math.atan2(matrix[1][0], matrix[0][0])
    else:
        x, z = previous[0], math.atan2(-matrix[0][1], matrix[1][1])
        z += math.copysign(x, y)
    variants = ((x, y, z), (x + math.pi, math.pi - y, z + math.pi))
    return min((tuple(near(a, p) for a, p in zip(v, previous)) for v in variants),
               key=lambda v: sum((a - p) ** 2 for a, p in zip(v, previous)))


def world_positions(nodes: list[Node], transforms: list):
    world = []
    for node, (position, rotation, scale) in zip(nodes, transforms):
        if node.parent < 0:
            world.append((euler(0, 0, 0), (0., 0., 0.)))
            continue
        m = tuple(tuple(v * scale[i] for i, v in enumerate(row)) for row in euler(*rotation))
        parent_m, parent_p = world[node.parent]
        world.append((product(parent_m, m), tuple(a + b for a, b in
                                                 zip(parent_p, apply(parent_m, position)))))
    return world


def posed_rotation(node: Node, role: str, t: float) -> tuple[float, float, float]:
    """Original Naga gestures in the native rig's local Euler coordinates."""
    x, y, z = node.rotation
    name = node.name
    if role == "presentation":
        flare = pulse(.11, .38, .58, .85, t)
        anticipation = pulse(0, .17, .23, .34, t)
        salute = pulse(.32, .51, .61, .78, t)
        beat = math.sin(4 * math.pi * t) * flare
    else:
        flare = pulse(.08, .36, .64, .92, t)
        anticipation = pulse(0, .14, .18, .30, t)
        salute = pulse(.32, .53, .68, .90, t)
        beat = math.sin(2 * math.pi * t) * flare
    if name == "Bip01_Pelvis":
        return x, y, z - .09 * anticipation
    if name == "Bip01_Spine":
        return x, y, z - .06 * flare
    if name == "Bip01_Spine1":
        return x, y, z - .07 * salute
    if name in ("Bip01_Neck", "Bip01_Neck1", "Bip01_Neck2"):
        return x, y + (.045 if role == "presentation" else -.08) * salute, z + .08 * anticipation - .11 * salute
    if name == "Bip01_Head":
        return x, y + (.12 if role == "victory" else .045) * salute, z + .1 * anticipation - .21 * salute
    if name == "Bip01_Ponytail_1":
        return x, y, z + (.27 if role == "presentation" else .12) * salute
    if "_L_" in name or "_R_" in name:
        sign = 1. if "_L_" in name else -1.
        bias = sign * (.13 if role == "victory" else 0.) * salute
        if name.endswith("_Clavicle"):
            return x, y + sign * (.08 * anticipation - .13 * flare), z
        if name.endswith("_UpperArm"):
            return x + sign * (.31 - .42 * flare + .19 * beat), y + sign * (.28 + .24 * anticipation) + bias, z - .2 * flare
        if name.endswith("_Forearm"):
            return x, y, z + .52 + .43 * flare + .12 * beat
        if name.endswith("_Hand"):
            return x + sign * .14 * salute, y, z + .12 * flare
        if name.endswith("_Finger0"):
            return x, y - sign * .12 * anticipation, z + .17 * flare
        if name.endswith("_Thigh"):
            return x, y, z - .09 * flare
        if name.endswith("_Calf"):
            return x, y, z - .08 * flare
        if name.endswith("_Foot"):
            return x, y, z + .07 * flare
    if name == "Bip01_Tail":
        return x, y + .14 * math.sin(math.tau * t) * flare, -1.83 + .11 * flare
    if name.startswith("Bip01_Tail") and name[-1:].isdigit():
        i = int(name[-1])
        return x, y + .09 * math.sin(math.tau * t - i * .42) * flare, z - .045 * salute
    return x, y, z


def load_story_hover(vfs_root: Path) -> bytes:
    """Extract Naga's native flying hover clip (MEV_019 clip 3) from the PAL disc."""
    usrdir = vfs_root / "PS3_GAME" / "USRDIR"
    entries = parse_d00_bin(usrdir / "D00.BIN")
    if STORY_HOVER_INDEX >= len(entries) or entries[STORY_HOVER_INDEX][1] != STORY_HOVER_NAME:
        raise ValueError(f"Expected PAL D00 entry {STORY_HOVER_INDEX} to be {STORY_HOVER_NAME}")
    raw = decompress_segs(read_d00_entry(usrdir / "D00.ARC", entries, STORY_HOVER_INDEX))
    count = u32(raw, 0) // 2
    if STORY_HOVER_CLIP >= count:
        raise ValueError(f"{STORY_HOVER_NAME} does not contain clip {STORY_HOVER_CLIP}")
    offset, length = struct.unpack_from(">II", raw, 4 + 8 * STORY_HOVER_CLIP)
    if not length or offset + length > len(raw) or raw[offset:offset + 4] != b"PMT\x01":
        raise ValueError(f"Invalid story hover clip {STORY_HOVER_CLIP} in {STORY_HOVER_NAME}")
    return raw[offset:offset + length]


def author_clip(clip: bytes, role: str, nodes: list[Node], hover_clip: bytes):
    _, records = channels(clip)
    _, hrecords = channels(hover_clip)
    hcurves = {name: decode(hover_clip, record) for name, record in hrecords.items()}
    curves = {name: decode(clip, record) for name, record in records.items()}
    indices = {node.name: i for i, node in enumerate(nodes)}
    root = nodes[indices["Bip01"]]
    base_y_up = product(euler(-math.pi / 2, 0, 0), euler(*root.rotation))
    start, end = window(clip)
    n = sample_count(clip)
    if n < 30:
        raise ValueError(f"Clip too short to stage a cinematic: {role}")
    drives = {}
    for node in nodes:
        if node.name == "Bip01_Footsteps" or not node.name.startswith("Bip01"):
            continue
        for attr in ("translate", "rotate"):
            for axis in AXES:
                key = f"{node.name}_{attr}{axis}"
                if key in records:
                    drives[key] = []
    required = ("Bip01_rotateX", "Bip01_rotateY", "Bip01_rotateZ",
                "Bip01_translateY", "Bip01_Head_rotateZ", "Bip01_Tail_rotateZ",
                "Bip01_L_UpperArm_rotateX", "Bip01_R_UpperArm_rotateX")
    if any(k not in drives for k in required):
        raise ValueError("Native PCG lacks required cinematic channels")

    def old(node, attr, t, default):
        return tuple(curves[key].at(t) if (key := f"{node.name}_{attr}{axis}") in curves else val
                     for axis, val in zip(AXES, default))

    def hover_sample(node, attr, t, default):
        return tuple(hcurves[key].at(t) if (key := f"{node.name}_{attr}{axis}") in hcurves else val
                     for axis, val in zip(AXES, default))

    for axis in AXES:
        if not math.isclose(curves[f"naga_rotate{axis}"].at(start), 0., abs_tol=.02):
            raise ValueError("Combat PMT does not use the expected Y-up motion basis")

    prior_root = (0., -math.pi / 2, 0.)
    minimum = float("inf")
    maximum = -float("inf")
    peak_spread = 0.
    head_trace = []
    for i in range(n):
        time = end if i == n - 1 else start + i / FPS
        t = i / (n - 1)
        if role == "battle_idle":
            fly = 0.5 * (1.0 - math.cos(2.0 * math.tau * t))
            phase = (62.0 + 86.0 * fly) / FPS
            bip_y = 115.0 + 7.0 * math.sin(2.0 * math.tau * t - 0.6)
            bip_z = -58.0
            pitch = math.radians(-28.0) + 0.04 * math.sin(2.0 * math.tau * t)
            yaw = 0.04 * math.sin(math.tau * t)
        elif role == "victory":
            fly = 0.5 * (1.0 - math.cos(math.tau * t))
            phase = (62.0 + 86.0 * fly) / FPS
            bip_y = 118.0 + 8.0 * math.sin(math.tau * t - 0.6)
            bip_z = -56.0
            pitch = math.radians(-30.0) + 0.05 * math.sin(math.tau * t)
            yaw = 0.08 * math.sin(math.tau * t)
        else:
            fly = 0.5 * (1.0 - math.cos(2.0 * math.tau * t))
            phase = (62.0 + 86.0 * fly) / FPS
            enter = smooth(0.0, 0.35, t)
            bip_y = mix(82.0, 115.0, enter) + 7.0 * math.sin(2.0 * math.tau * t - 0.6) * enter
            bip_z = mix(-42.0, -58.0, enter)
            pitch = mix(math.radians(-18.0), math.radians(-28.0), enter) + 0.04 * math.sin(2.0 * math.tau * t) * enter
            yaw = 0.10 * pulse(0.10, 0.35, 0.55, 0.85, t)

        orient = product(euler(0, yaw, 0), product(euler(pitch, 0, 0), base_y_up))
        root_r = angles(orient, prior_root)
        prior_root = root_r
        root_p = (0.0, bip_y, bip_z)

        all_transforms = []
        for node in nodes:
            if node.name == root.name:
                p, r, sc = root_p, root_r, old(node, "scale", time, node.scale)
            elif node.name.startswith("Bip01_") and node.name != "Bip01_Footsteps":
                p = hover_sample(node, "translate", phase, node.position)
                r = hover_sample(node, "rotate", phase, node.rotation)
                sc = old(node, "scale", time, node.scale)
                # For channels absent in the battle PCG, the game keeps the bind value.
                p = tuple(v if f"{node.name}_translate{axis}" in drives else ref
                          for axis, v, ref in zip(AXES, p, node.position))
                r = tuple(v if f"{node.name}_rotate{axis}" in drives else ref
                          for axis, v, ref in zip(AXES, r, node.rotation))
            else:
                p = old(node, "translate", time, node.position)
                r = old(node, "rotate", time, node.rotation)
                sc = old(node, "scale", time, node.scale)
            all_transforms.append((p, r, sc))

        world = world_positions(nodes, all_transforms)
        relevant = [world[j][1] for j, node in enumerate(nodes)
                    if node.name.startswith("Bip01_") and node.name != "Bip01_Footsteps"]
        low = min(v[1] for v in relevant)
        lift = max(0., 6.0 - low)
        if lift:
            p, r, sc = all_transforms[indices["Bip01"]]
            all_transforms[indices["Bip01"]] = ((p[0], p[1] + lift, p[2]), r, sc)
            world = world_positions(nodes, all_transforms)
        positions = [world[j][1] for j, node in enumerate(nodes)
                     if node.name.startswith("Bip01_") and node.name != "Bip01_Footsteps"]
        minimum = min(minimum, min(v[1] for v in positions))
        maximum = max(maximum, max(v[1] for v in positions))
        left = world[indices["Bip01_L_Finger0Nub"]][1]
        right = world[indices["Bip01_R_Finger0Nub"]][1]
        peak_spread = max(peak_spread, math.dist(left, right))
        head = world[indices["Bip01_Head"]][1]
        head_trace.append([round(v, 3) for v in head])
        for node, (p, r, _) in zip(nodes, all_transforms):
            for attribute, values in (("translate", p), ("rotate", r)):
                for axis, value in zip(AXES, values):
                    channel = f"{node.name}_{attribute}{axis}"
                    if channel in drives:
                        last = drives[channel][-1] if drives[channel] else value
                        drives[channel].append(near(value, last) if attribute == "rotate" else value)

    if not all(math.isfinite(v) for v in (minimum, maximum, peak_spread)) or minimum < -.05:
        raise ValueError("Invalid authored skeletal trajectory")
    if maximum > 480:
        raise ValueError(f"Authored motion is too tall for the expected Naga framing: {maximum:.2f}")
    head_ys = [h[1] for h in head_trace]
    head_zs = [h[2] for h in head_trace]
    if min(head_ys) < 100.0 or max(head_ys) > 190.0:
        raise ValueError(f"Authored head Y outside framing window [100, 190]: {min(head_ys):.2f}..{max(head_ys):.2f}")
    if min(head_zs) < 0.0 or max(head_zs) > 55.0:
        raise ValueError(f"Authored head Z outside framing window [0, 55]: {min(head_zs):.2f}..{max(head_zs):.2f}")
    result = rebuild_clip(clip, drives)
    return result, {
        "role": role,
        "start_seconds": start,
        "end_seconds": end,
        "samples": n,
        "changed_channels": len(drives),
        "skeleton_min_y": round(minimum, 3),
        "skeleton_max_y": round(maximum, 3),
        "peak_wing_spread": round(peak_spread, 3),
        "head_trajectory": head_trace,
        "sha256": hashlib.sha256(result).hexdigest(),
    }


def read_slots(data: bytes):
    if u32(data, 0) != 12:
        raise ValueError("Expected U_1 outer container")
    base, size = struct.unpack_from(">II", data, 0x24)
    if base != 0x40 or base + size != len(data) or u32(data, base) != 26:
        raise ValueError("Expected 13 native U_1 slots")
    table = [struct.unpack_from(">II", data, base + 4 + 8 * i) for i in range(13)]
    for offset, length in table:
        if offset < 0x6c or offset + length > size or data[base + offset:base + offset + 4] != b"PMT\x01":
            raise ValueError("Invalid native U_1 clip table")
    return base, table


def build_cinematics(u1: bytes, u2: bytes, hover_clip: bytes) -> tuple[bytes, dict]:
    """Accept uncompressed U_1, U_2 and story hover PMT; return uncompressed U_1 plus evidence."""
    nodes = read_rig(u2)
    base, table = read_slots(u1)
    data = bytearray(u1[base:base + min(offset for offset, _ in table)])
    mapping = {}
    manifest = {}
    for slot, (offset, length) in enumerate(table):
        old = u1[base + offset:base + offset + length]
        if slot in TARGET_SLOTS:
            clip, manifest[str(slot)] = author_clip(old, TARGET_SLOTS[slot], nodes, hover_clip)
            key = (slot, offset, length)
        else:
            clip = old
            key = (offset, length)
        if key not in mapping:
            mapping[key] = (len(data), len(clip))
            data.extend(clip)
        struct.pack_into(">II", data, 4 + 8 * slot, *mapping[key])
    header = bytearray(u1[:base])
    struct.pack_into(">II", header, 0x24, base, len(data))
    result = bytes(header + data)
    new_base, new_table = read_slots(result)
    for slot, ((old_off, old_len), (new_off, new_len)) in enumerate(zip(table, new_table)):
        old = u1[base + old_off:base + old_off + old_len]
        new = result[new_base + new_off:new_base + new_off + new_len]
        if slot in TARGET_SLOTS:
            if window(old) != window(new) or old == new:
                raise AssertionError("Cinematic did not preserve the event window or did not change")
        elif old != new:
            raise AssertionError(f"Combat slot {slot} was unexpectedly modified")
    return result, {
        "slots": manifest,
        "dispatch": "Native U_1 pop-out (0), battle idle (1), victory (11) from MEV_019 hover",
        "camera": "Native event camera and timing preserved",
        "validation": "Structural round-trip and per-frame FK. Final in-game review pending.",
    }


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--vfs-root", default=Path(__file__).resolve().parents[1] / "game", type=Path)
    parser.add_argument("--u1", required=True, type=Path)
    parser.add_argument("--u2", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--report", type=Path)
    args = parser.parse_args()
    raw, report = build_cinematics(decompress_segs(args.u1.read_bytes()),
                                   decompress_segs(args.u2.read_bytes()),
                                   load_story_hover(args.vfs_root))
    args.out.write_bytes(compress_segs(raw))
    if args.report:
        args.report.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    for slot, info in report["slots"].items():
        print(slot, info["role"], info["samples"], "samples; floor", info["skeleton_min_y"],
              "peak height", info["skeleton_max_y"], "wing spread", info["peak_wing_spread"])


if __name__ == "__main__":
    main()
