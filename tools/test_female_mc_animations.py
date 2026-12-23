"""Offline validation of the Phase 4 adapted female MC animations."""
from __future__ import annotations

import argparse
from female_mc_pose import HEIGHT_SCALE
import hashlib
import json
import math
import struct
from pathlib import Path

import numpy as np

from build_female_mc_animations import (
    POSTURE_BONES,
    SECONDARY_BONES,
    SUBTLE_BONES,
    extract_pmts,
    parse_channels,
)
from build_naga_assets import decompress_segs, parse_d00_bin, read_d00_entry
from test_female_mc_assets import motion_stress, motion_tracks, pose_world, records
from white_naga_cinematics import decode, window

ROOT = Path(__file__).resolve().parent.parent


def value_offsets(record: bytes, record_offset: int) -> list[tuple[int, int]]:
    count, _, _, encoding = struct.unpack_from(">4I", record, 0x4c)
    base = record_offset + 0x60
    if encoding == 1:
        return [(base + i * 20 + 4, 4) for i in range(count)]
    if encoding == 2:
        return [(base + i * 16 + 4, 2) for i in range(count)]
    if encoding == 3:
        return [(base + i * 4, 4) for i in range(count)]
    if encoding == 4:
        return [(base + i * 2, 2) for i in range(count)]
    raise ValueError("Unexpected PMT curve encoding")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--usrdir", type=Path, default=ROOT / "game/PS3_GAME/USRDIR")
    parser.add_argument("--work", type=Path, default=ROOT / "mods/female-mc/work")
    args = parser.parse_args()

    manifest = json.loads((args.work / "animations/manifest.json").read_text(encoding="utf-8"))
    if manifest["target_rig_bones"] != 82:
        raise ValueError("Unexpected target rig bone count")
    entries = parse_d00_bin(args.usrdir / "D00.BIN")
    arc = args.usrdir / "D00.ARC"
    by_id = {index: (path, offset, size) for index, path, offset, size in entries}
    checked = 0
    posture_changed = 0
    secondary_changed = 0
    for item in manifest["animations"]:
        index = item["d00_id"]
        source = read_d00_entry(arc, entries, index)
        original = decompress_segs(source) if source.startswith(b"segs") else source
        output = (args.work / "animations/motion" / f"{index}.bin").read_bytes()
        if len(output) != len(original):
            raise ValueError(f"{index}: file length changed")
        if hashlib.sha256(original).hexdigest() != item["source_sha256"]:
            raise ValueError(f"{index}: source changed")
        if hashlib.sha256(output).hexdigest() != item["sha256"]:
            raise ValueError(f"{index}: output hash mismatch")
        if by_id[index][0] != item["path"]:
            raise ValueError(f"{index}: path mismatch")
        source_clips = extract_pmts(original)
        output_clips = extract_pmts(output)
        if len(source_clips) != len(output_clips) or len(source_clips) != item["clips"]:
            raise ValueError(f"{index}: clip count changed")
        allowed_body = set()
        if item["kind"] == "posture":
            allowed_body = {f"{bone}_rotate{axis}" for bone in POSTURE_BONES for axis in "XYZ"}
        elif item["kind"] == "subtle":
            allowed_body = {f"{bone}_rotate{axis}" for bone in SUBTLE_BONES for axis in "XYZ"}
        allowed_secondary = {f"{bone}_rotate{axis}" for bone in SECONDARY_BONES for axis in "XYZ"}
        modifiable = bytearray(len(original))
        for (s_off, s_end, s_clip), (o_off, o_end, o_clip) in zip(source_clips, output_clips):
            if (s_off, s_end) != (o_off, o_end) or window(s_clip) != window(o_clip):
                raise ValueError(f"{index}: clip offsets/window changed")
            if s_clip[:4] != b"PMT\x01" or o_clip[:4] != b"PMT\x01":
                raise ValueError(f"{index}: PMT signature changed")
            source_channels = parse_channels(s_clip)
            output_channels = parse_channels(o_clip)
            if [c["name"] for c in source_channels] != [c["name"] for c in output_channels]:
                raise ValueError(f"{index}: PCU channel order changed")
            for s_ch, o_ch in zip(source_channels, output_channels):
                if s_ch["offset"] != o_ch["offset"] or len(s_ch["record"]) != len(o_ch["record"]):
                    raise ValueError(f"{index}: channel layout changed")
                if s_ch["record"] == o_ch["record"]:
                    continue
                name = s_ch["name"]
                if index == 5459 and name == "edit_scaleZ":
                    before = decode(s_clip, s_ch["record"])
                    after = decode(o_clip, o_ch["record"])
                    assert before.times == after.times and before.values == (1.,)
                    assert after.values == (HEIGHT_SCALE,)
                    for start, length in value_offsets(s_ch["record"], o_off + s_ch["offset"]):
                        modifiable[start:start + length] = b"\x01" * length
                    continue
                if "_rotate" not in name:
                    raise ValueError(f"{index}: non-rotation channel changed: {name}")
                if name not in allowed_body and name not in allowed_secondary:
                    raise ValueError(f"{index}: disallowed channel changed: {name}")
                s_curve = decode(s_clip, s_ch["record"])
                o_curve = decode(o_clip, o_ch["record"])
                if s_curve.times != o_curve.times:
                    raise ValueError(f"{index}: curve times changed: {name}")
                if not all(math.isfinite(v) for v in o_curve.values):
                    raise ValueError(f"{index}: non-finite value: {name}")
                if name in allowed_body and item["kind"] == "launch":
                    raise ValueError(f"{index}: launch body changed: {name}")
                if name in allowed_body:
                    posture_changed += 1
                else:
                    secondary_changed += 1
                    diff = max(abs(a - b) for a, b in zip(s_curve.values, o_curve.values))
                    limit = 1.35 * max(amplitude for amplitude, _ in SECONDARY_BONES.values())
                    if diff > limit:
                        raise ValueError(f"{index}: secondary amplitude exceeded: {name} {diff}")
                    if abs(o_curve.values[0] - s_curve.values[0]) > 1e-6 or abs(o_curve.values[-1] - s_curve.values[-1]) > 1e-6:
                        raise ValueError(f"{index}: secondary endpoint changed: {name}")
                for start, length in value_offsets(s_ch["record"], o_off + s_ch["offset"]):
                    modifiable[start:start + length] = b"\x01" * length
        for position, mask in enumerate(modifiable):
            if not mask and output[position] != original[position]:
                raise ValueError(f"{index}: byte outside curve values changed at {position:#x}")
        checked += 1

    model_source = decompress_segs((args.work / "runo/retargeted.bin").read_bytes())
    from build_female_mc_assets import Rig
    from test_female_mc_assets import pmd_members
    model_pmd = pmd_members(model_source)[0]
    rig = Rig(model_pmd)
    sample_ids = (3339, 3347, 3361, 3388)
    for index in sample_ids:
        entry = next(item for item in manifest["animations"] if item["d00_id"] == index)
        original = read_d00_entry(arc, entries, index)
        original = decompress_segs(original) if original.startswith(b"segs") else original
        output = (args.work / "animations/motion" / f"{index}.bin").read_bytes()
        source_clip = extract_pmts(original)[0][2]
        output_clip = extract_pmts(output)[0][2]
        source_stress = motion_stress(model_pmd, {index: source_clip})[str(index)]
        output_stress = motion_stress(model_pmd, {index: output_clip})[str(index)]
        if not math.isfinite(output_stress["p99"]):
            raise ValueError(f"{index}: invalid pose stress")
        if entry["kind"] != "launch" and output_stress["p99"] > source_stress["p99"] * 1.08 + 0.02:
            raise ValueError(f"{index}: pose stress regressed {source_stress['p99']} -> {output_stress['p99']}")
        if entry["kind"] == "launch":
            source_tracks = motion_tracks(source_clip, rig)
            output_tracks = motion_tracks(output_clip, rig)
            begin, end = window(source_clip)
            for time in np.linspace(begin, end, 7):
                a = pose_world(rig, source_tracks, float(time))
                b = pose_world(rig, output_tracks, float(time))
                for bone in ("Bip01_L_Hand", "Bip01_R_Hand", "Bip01_L_Finger1", "Bip01_R_Finger1"):
                    if rig.by_name[bone] >= 0:
                        diff = np.max(np.abs(a[rig.by_name[bone]] - b[rig.by_name[bone]]))
                        if diff > 1e-6:
                            raise ValueError(f"{index}: launch hand/finger moved: {bone} {diff}")
    if manifest["cameras"] and len(manifest["cameras"]) != 26:
        raise ValueError("Unexpected camera count")
    print(f"PASS: {checked} adapted motion files; {posture_changed} posture and "
          f"{secondary_changed} secondary channel edits; launch hands preserved")


if __name__ == "__main__":
    main()
