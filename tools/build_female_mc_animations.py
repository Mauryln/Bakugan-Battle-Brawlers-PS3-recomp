"""Adapt the editable protagonist's motions to the female MC presentation.

The MC skeleton, clip windows, root motion, hands, fingers and PCG/PCU tables
are preserved. Shared Bip01 posture channels receive bounded curves sampled
from the corresponding female donor; secondary hair/skirt channels get a
bounded procedural sway. Launch clips keep the MC body untouched.
"""
from __future__ import annotations

import argparse
from female_mc_pose import HEIGHT_SCALE
import hashlib
import json
import math
import re
import struct
from pathlib import Path

from audit_female_mc import resources
from build_female_mc_assets import Rig, record_name
from build_naga_assets import decompress_segs, parse_d00_bin, read_d00_entry
from white_naga_cinematics import FIXED, decode, le32, u32, window

ROOT = Path(__file__).resolve().parent.parent

POSTURE_BONES = {
    "Bip01_Spine": (0.34, 0.20),
    "Bip01_Spine1": (0.32, 0.20),
    "Bip01_Spine2": (0.30, 0.18),
    "Bip01_Neck": (0.28, 0.16),
    "Bip01_Head": (0.34, 0.20),
    "Bip01_L_Clavicle": (0.28, 0.14),
    "Bip01_R_Clavicle": (0.28, 0.14),
    "Bip01_L_UpperArm": (0.20, 0.20),
    "Bip01_R_UpperArm": (0.20, 0.20),
    "Bip01_L_Forearm": (0.16, 0.16),
    "Bip01_R_Forearm": (0.16, 0.16),
    "Bip01_Pelvis": (0.10, 0.07),
}
SUBTLE_BONES = {
    "Bip01_Spine": (0.16, 0.05),
    "Bip01_Spine1": (0.14, 0.05),
    "Bip01_Spine2": (0.12, 0.045),
    "Bip01_Neck": (0.10, 0.04),
    "Bip01_L_Clavicle": (0.12, 0.04),
    "Bip01_R_Clavicle": (0.12, 0.04),
    "Bip01_L_UpperArm": (0.06, 0.035),
    "Bip01_R_UpperArm": (0.06, 0.035),
}
SECONDARY_BONES = {
    "Bip01_hair_L": (0.050, 0.15),
    "Bip01_hair_R": (0.050, 0.55),
    "Bip01_hair_back": (0.042, 0.35),
    "Bip01_hair_front": (0.036, 0.75),
    "Bip01_Ponytail_1": (0.042, 0.25),
    "Bip01_Ponytail_2": (0.034, 0.62),
    "Bip01_wear_L": (0.040, 0.10),
    "Bip01_wear_R": (0.040, 0.60),
    "Bip01_wear_back": (0.050, 0.35),
    "Bip01_wear_eri_L": (0.022, 0.20),
    "Bip01_wear_eri_R": (0.022, 0.70),
    "Bip01_wear_bottom_L": (0.046, 0.30),
    "Bip01_wear_bottom_R": (0.046, 0.80),
    "Bip01_himo": (0.032, 0.45),
    "Bip01_himo02": (0.026, 0.85),
}
AXIS_FACTOR = {"X": 0.25, "Y": 0.55, "Z": 1.0}
ROOT_CHANNEL_PREFIXES = ("Bip01_translate", "Bip01_Pelvis_translate", "_Edit_root_translate",
                         "_base_translate", "Bip01_Footsteps_translate")


def smooth(a: float, b: float, value: float) -> float:
    if a == b:
        return float(value >= b)
    x = min(1.0, max(0.0, (value - a) / (b - a)))
    return x * x * (3.0 - 2.0 * x)


def wrap(angle: float) -> float:
    return math.remainder(angle, math.tau)


def parse_channels(clip: bytes) -> list[dict]:
    if clip[:4] != b"PMT\x01":
        raise ValueError("Expected PMT")
    graph = u32(clip, 8)
    if clip[graph:graph + 4] != b"PCG\x01":
        raise ValueError("Expected PCG")
    start = graph + le32(clip, graph + 0x1c)
    if clip[start:start + 4] != b"PCU\x01":
        raise ValueError("Expected PCU")
    count = u32(clip, start + 0x10)
    table = u32(clip, start + 8)
    sizes = le32(clip, start + 0x14)
    body = le32(clip, start + 0x18)
    end = le32(clip, start + 0x1c)
    if start + end > len(clip):
        raise ValueError("PCU extends beyond clip")
    result = []
    cursor = 0
    for index in range(count):
        offset = u32(clip, start + table + 4 * index)
        length = u32(clip, start + sizes + 4 * index)
        if offset != cursor or offset + length > end - body:
            raise ValueError("Invalid PCU channel layout")
        record_offset = start + body + offset
        record = clip[record_offset:record_offset + length]
        name = record[0x0c:0x2c].split(b"\0", 1)[0].decode("ascii")
        result.append({"name": name, "offset": record_offset, "record": record})
        cursor += length
    if cursor != end - body:
        raise ValueError("PCU table does not cover payload")
    return result


def extract_pmts(raw: bytes) -> list[tuple[int, int, bytes]]:
    clips = []
    for match in re.finditer(b"PMT\x01", raw):
        start = match.start()
        try:
            graph = u32(raw, start + 8)
            if raw[start + graph:start + graph + 4] != b"PCG\x01":
                continue
            pcu = start + graph + le32(raw, start + graph + 0x1c)
            if raw[pcu:pcu + 4] != b"PCU\x01":
                continue
            end = pcu + le32(raw, pcu + 0x1c)
            if end <= start or end > len(raw):
                continue
            clip = raw[start:end]
            parse_channels(clip)
            clips.append((start, end, clip))
        except (ValueError, struct.error):
            continue
    return clips


def pmd_from_package(raw: bytes) -> bytes:
    return next(data for _, data in resources(raw) if data.startswith(b"PMD\x01"))


def rest_rotation(rig: Rig, name: str) -> tuple[float, float, float]:
    if name not in rig.by_name:
        return (0.0, 0.0, 0.0)
    return struct.unpack_from(">3f", rig.nodes[rig.by_name[name]], 76)


def write_track_values(buffer: bytearray, record_offset: int, record: bytes, values: list[float]) -> None:
    count, _, size, encoding = struct.unpack_from(">4I", record, 0x4c)
    if len(values) != count:
        raise ValueError("Track value count changed")
    base = record_offset + 0x60
    if encoding == 1:
        for index, value in enumerate(values):
            struct.pack_into(">f", buffer, base + index * 20 + 4, float(value))
    elif encoding == 2:
        for index, value in enumerate(values):
            quantized = round(value * FIXED)
            if not -32768 <= quantized <= 32767:
                raise ValueError("Rotation exceeds PMT fixed range")
            struct.pack_into(">h", buffer, base + index * 16 + 4, quantized)
    elif encoding == 3:
        for index, value in enumerate(values):
            struct.pack_into(">f", buffer, base + index * 4, float(value))
    elif encoding == 4:
        for index, value in enumerate(values):
            quantized = round(value * FIXED)
            if not -32768 <= quantized <= 32767:
                raise ValueError("Rotation exceeds PMT fixed range")
            struct.pack_into(">h", buffer, base + index * 2, quantized)
    else:
        raise ValueError("Unexpected PMT encoding")


def donor_channels(clip: bytes) -> list[dict]:
    result = []
    for item in parse_channels(clip):
        name = item["name"]
        if "_rotate" not in name:
            continue
        bone, axis = name.rsplit("_rotate", 1)
        if axis not in AXIS_FACTOR:
            continue
        result.append({"bone": bone, "axis": axis, "name": name, "curve": decode(clip, item["record"])})
    return result


def clip_window(clip: bytes) -> tuple[float, float]:
    return struct.unpack_from(">ff", clip, 0x14)


def classify(stem: str) -> str:
    if stem.startswith("04"):
        return "launch"
    if stem.startswith(("13", "14", "17", "19")):
        return "subtle"
    return "posture"


def apply_posture(buffer: bytearray, clip_offset: int, clip: bytes, donor_clip: bytes,
                  donor_channels: list[dict], donor_rig: Rig, target_rig: Rig,
                  spec: dict, donor_window: tuple[float, float], donor_scale: float) -> list[str]:
    modified = []
    start, end = clip_window(clip)
    duration = max(end - start, 1e-6)
    mc_channels = {}
    for item in parse_channels(clip):
        mc_channels.setdefault(item["name"], item)
    donor_tracks = {}
    for item in donor_channels:
        key = (item["bone"], item["axis"])
        donor_tracks.setdefault(key, item["curve"])
    donor_start, donor_end = donor_window
    for bone, (weight, max_delta) in spec.items():
        for axis in "XYZ":
            key = f"{bone}_rotate{axis}"
            if key not in mc_channels:
                continue
            mc_channel = mc_channels[key]
            donor_curve = donor_tracks.get((bone, axis))
            if donor_curve is None:
                continue
            mc_curve = decode(clip, mc_channel["record"])
            rest = rest_rotation(donor_rig, bone)
            rest_axis = rest["XYZ".index(axis)]
            values = []
            changed = False
            for time, old in zip(mc_curve.times, mc_curve.values):
                u = min(1.0, max(0.0, (time - start) / duration))
                envelope = smooth(0.0, 0.12, u) * (1.0 - smooth(0.88, 1.0, u))
                donor_time = donor_start + u * (donor_end - donor_start)
                delta = wrap(donor_curve.at(donor_time) - rest_axis)
                delta = max(-max_delta, min(max_delta, delta)) * weight * envelope * donor_scale
                value = old + delta
                if abs(value - old) > 1e-9:
                    changed = True
                values.append(value)
            if changed:
                write_track_values(buffer, clip_offset + mc_channel["offset"], mc_channel["record"], values)
                modified.append(key)
    return modified


def space_arms(buffer, offset, size, index, number):
    """Ease the clavicles apart only when wrists hang beside the pelvis."""
    import numpy as np

    clip = bytes(buffer[offset:offset+size])
    channels = {ch["name"]: ch for ch in parse_channels(clip)}
    tracks = {name: decode(clip, ch["record"]) for name, ch in channels.items()
              if name.startswith("Bip01") and "_rotate" in name}
    start, end = clip_window(clip)
    # The menu uses two mirrored PCU rotation bases. Signed offsets below
    # are calibrated in each clip's local frame, not in world X.
    if index == 3388 and number % 5 == 3:
        adjustments = {"R_Clavicle_rotateY": -.13, "R_UpperArm_rotateZ": .145}
    elif index == 3388 and number % 5 == 4:
        adjustments = {"R_Clavicle_rotateY": .16, "R_UpperArm_rotateY": .125,
                       "L_Clavicle_rotateY": -.15, "L_UpperArm_rotateY": -.12}
    elif index == 958 and number in (1, 2, 3):
        adjustments = {"L_Clavicle_rotateY": -.07}
    elif index == 958 and number in (4, 5, 6):
        adjustments = {"R_Clavicle_rotateY": .12, "R_UpperArm_rotateX": .105}
    elif index == 3338 or (index == 958 and number == 0):
        adjustments = {"L_Clavicle_rotateY": -.16, "R_Clavicle_rotateY": .17}
    else:
        return []
    modified = []
    for suffix, delta in adjustments.items():
        name = "Bip01_"+suffix
        curve = tracks[name]
        values = np.asarray(curve.values)+delta
        if index == 958 and number in (4, 6):
            phase = (np.asarray(curve.times)-start)/(end-start)
            if number == 6:
                phase = 1-phase
            values = np.asarray(curve.values)+delta*np.sin(.5*np.pi*phase)**2
        ch = channels[name]
        write_track_values(buffer, offset+ch["offset"], ch["record"], values)
        modified.append(name)
    return modified


def apply_secondary(buffer: bytearray, clip_offset: int, clip: bytes) -> list[str]:
    modified = []
    start, end = clip_window(clip)
    duration = max(end - start, 1e-6)
    channels = {}
    for item in parse_channels(clip):
        channels.setdefault(item["name"], item)
    for order, (bone, (amplitude, phase)) in enumerate(SECONDARY_BONES.items()):
        for axis in "XYZ":
            name = f"{bone}_rotate{axis}"
            if name not in channels:
                continue
            channel = channels[name]
            curve = decode(clip, channel["record"])
            factor = AXIS_FACTOR[axis]
            values = []
            for time, old in zip(curve.times, curve.values):
                u = min(1.0, max(0.0, (time - start) / duration))
                envelope = math.sin(math.pi * u) ** 2
                wave = (math.sin(2.0 * math.pi * (u + phase) + order * 0.17)
                        + 0.32 * math.sin(4.0 * math.pi * (u + phase) + order * 0.31))
                delta = amplitude * factor * envelope * wave
                values.append(old + delta)
            write_track_values(buffer, clip_offset + channel["offset"], channel["record"], values)
            modified.append(name)
    return modified


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--usrdir", type=Path, default=ROOT / "game/PS3_GAME/USRDIR")
    parser.add_argument("--work", type=Path, default=ROOT / "mods/female-mc/work")
    parser.add_argument("--out", type=Path, default=ROOT / "mods/female-mc/work/animations")
    args = parser.parse_args()

    entries = parse_d00_bin(args.usrdir / "D00.BIN")
    arc = args.usrdir / "D00.ARC"

    def raw(index: int) -> bytes:
        data = read_d00_entry(arc, entries, index)
        return decompress_segs(data) if data.startswith(b"segs") else data

    target_raw = raw(2577)
    target_rig = Rig(pmd_from_package(target_raw))
    donor_specs = {"runo": 911, "julie": 920}
    donor_rigs = {name: Rig(pmd_from_package(raw(index))) for name, index in donor_specs.items()}
    donor_motions = {}
    for actor, prefix in (("runo", "01_Runo"), ("julie", "04_Julie")):
        mapping = {}
        for index, path, *_ in entries:
            if not path.startswith(f"player/motion/{prefix}/"):
                continue
            stem = Path(path).stem.split("_", 1)[1]
            mapping.setdefault(stem, index)
        donor_motions[actor] = mapping
    default_donor = {"runo": donor_motions["runo"].get("01"), "julie": donor_motions["julie"].get("01")}

    targets = [(index, path) for index, path, *_ in entries
               if path.startswith("player/motion/20_Edit/")
               or path in ("player/motion/story/MENU_20_EDIT.bin", "player/20_Edit_1.bin")]
    output_dir = args.out / "motion"
    output_dir.mkdir(parents=True, exist_ok=True)
    manifest = {
        "format": "PAL PMT/PCU in-place curves",
        "target_rig_bones": sum(name.startswith("Bip01") for name in target_rig.names),
        "posture_bones": {k: v[0] for k, v in POSTURE_BONES.items()},
        "subtle_bones": {k: v[0] for k, v in SUBTLE_BONES.items()},
        "secondary_bones": {k: v[0] for k, v in SECONDARY_BONES.items()},
        "animations": [],
        "cameras": [],
    }
    for index, path, *_ in entries:
        if path.startswith("MoAni/player/20_Edit/"):
            manifest["cameras"].append({"d00_id": index, "path": path, "status": "camera-only PEN untouched"})

    for index, path in targets:
        original = raw(index)
        output = bytearray(original)
        stem = Path(path).stem
        if stem.startswith("edit_"):
            stem = stem.split("_", 1)[1]
        kind = classify(stem)
        clips = extract_pmts(original)
        if not clips:
            raise ValueError(f"No PMT in {path}")
        modified_all = []
        secondary_all = []
        donors_used = []
        for clip_number, (start, end, clip) in enumerate(clips):
            windows = clip_window(clip)
            if kind in ("posture", "subtle"):
                spec = POSTURE_BONES if kind == "posture" else SUBTLE_BONES
                for actor in ("runo", "julie"):
                    donor_index = donor_motions[actor].get(stem, default_donor[actor])
                    donor_raw = raw(donor_index)
                    donor_clips = extract_pmts(donor_raw)
                    if not donor_clips:
                        continue
                    donor_clip = donor_clips[min(clip_number, len(donor_clips) - 1)][2]
                    donor_window = clip_window(donor_clip)
                    donor_tracks = donor_channels(donor_clip)
                    scale = 0.62 if actor == "runo" else 0.38
                    modified = apply_posture(output, start, clip, donor_clip, donor_tracks,
                                             donor_rigs[actor], target_rig, spec, donor_window, scale)
                    modified_all.extend(modified)
                    if modified:
                        donors_used.append(f"{actor}:{entries[donor_index][1].split('/')[-1]}")
                modified_all.extend(space_arms(output, start, len(clip), index, clip_number))
            # edit_19 explicitly resets the model scale. The seven throws
            # inherit the PTR scale and need no channel edits.
            if index == 5459:
                channel, = (ch for ch in parse_channels(clip) if ch["name"] == "edit_scaleZ")
                if decode(clip, channel["record"]).values != (1.,):
                    raise ValueError("Unexpected edit_19 scale")
                write_track_values(output, start + channel["offset"], channel["record"], [HEIGHT_SCALE])
                modified_all.append(channel["name"])
            secondary = apply_secondary(output, start, clip)
            secondary_all.extend(secondary)
        target_path = output_dir / f"{index}.bin"
        target_path.write_bytes(bytes(output))
        manifest["animations"].append({
            "d00_id": index,
            "path": path,
            "kind": kind,
            "bytes": len(output),
            "sha256": hashlib.sha256(output).hexdigest(),
            "source_sha256": hashlib.sha256(original).hexdigest(),
            "changed": bytes(output) != original,
            "clips": len(clips),
            "donors": sorted(set(donors_used)),
            "modified_channels": sorted(set(modified_all)),
            "secondary_channels": sorted(set(secondary_all)),
        })
        print(f"{index} {path}: {kind}, {len(clips)} clip(s), "
              f"{len(set(modified_all))} posture, {len(set(secondary_all))} secondary")

    (args.out / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"Adapted {len(manifest['animations'])} motion files; {len(manifest['cameras'])} camera PEN untouched")


if __name__ == "__main__":
    main()
