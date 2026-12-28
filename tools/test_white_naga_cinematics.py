#!/usr/bin/env python3
"""Offline acceptance check against a local Naga overlay's U_1/U_2 assets."""
from __future__ import annotations

import argparse
import math
import struct
from pathlib import Path

from build_naga_assets import compress_segs, decompress_segs
from white_naga_cinematics import (
    AXES, FPS, TARGET_SLOTS, build_cinematics, channels, decode, euler,
    load_story_hover, product, read_rig, read_slots, sample_count, window,
    world_positions,
)
from white_naga_vfx import apply_naga_attack_vfx_u1, inject_naga_attack_vfx


def clips(data: bytes) -> list[bytes]:
    base, table = read_slots(data)
    return [data[base + off:base + off + size] for off, size in table]


def pose(nodes, curves, t):
    return [
        tuple(
            tuple(curves[key].at(t) if (key := f"{node.name}_{attr}{axis}") in curves else v
                  for axis, v in zip(AXES, fallback))
            for attr, fallback in (("translate", node.position), ("rotate", node.rotation), ("scale", node.scale))
        )
        for node in nodes
    ]


def rotation_distance(a, b):
    inverse = tuple(zip(*euler(*a)))
    relative = product(inverse, euler(*b))
    trace = sum(relative[i][i] for i in range(3))
    return math.acos(max(-1., min(1., (trace - 1.) / 2.)))


def test(base: Path, vfs_root: Path) -> None:
    u1 = decompress_segs((base / "815.bin").read_bytes())
    u2 = decompress_segs((base / "816.bin").read_bytes())
    hover_clip = load_story_hover(vfs_root)
    output, manifest = build_cinematics(u1, u2, hover_clip)
    assert build_cinematics(u1, u2, hover_clip)[0] == output
    assert decompress_segs(compress_segs(output)) == output
    assert set(manifest["slots"]) == {"0", "1", "11"}
    nodes = read_rig(u2)
    indices = {n.name: i for i, n in enumerate(nodes)}
    source, new = clips(u1), clips(output)
    for slot, (before, after) in enumerate(zip(source, new)):
        if slot not in TARGET_SLOTS:
            assert before == after, f"Unexpected change to combat clip {slot}"
            continue
        assert window(before) == window(after)
        old_start, old_records = channels(before)
        new_start, new_records = channels(after)
        assert before[:old_start] == after[:new_start]
        assert list(old_records) == list(new_records)
        cur = {name: decode(after, record) for name, record in new_records.items()}
        start, end = window(after)
        n = sample_count(after)
        min_y, max_y, max_step = float("inf"), -float("inf"), 0.
        min_wing_y, max_wing_y = float("inf"), -float("inf")
        min_head_y, max_head_y = float("inf"), -float("inf")
        min_head_z, max_head_z = float("inf"), -float("inf")
        first_values = None
        previous = None
        for i in range(n):
            t = end if i == n - 1 else start + i / FPS
            values = pose(nodes, cur, t)
            world = world_positions(nodes, values)
            points = [point for node, (_, point) in zip(nodes, world)
                      if node.name.startswith("Bip01_") and node.name != "Bip01_Footsteps"]
            min_y = min(min_y, *(point[1] for point in points))
            max_y = max(max_y, *(point[1] for point in points))
            wing_y = world[indices["Bip01_L_Finger0Nub"]][1][1]
            min_wing_y = min(min_wing_y, wing_y)
            max_wing_y = max(max_wing_y, wing_y)
            head = world[indices["Bip01_Head"]][1]
            min_head_y = min(min_head_y, head[1])
            max_head_y = max(max_head_y, head[1])
            min_head_z = min(min_head_z, head[2])
            max_head_z = max(max_head_z, head[2])
            if i == 0:
                first_values = values
            if previous:
                max_step = max(max_step, *(rotation_distance(a[1], b[1]) for a, b in zip(previous, values)))
            previous = values
        assert min_y >= 2.0 and max_y < 480.0, (slot, min_y, max_y)
        assert max_step < 0.5, f"Discontinuous bone rotation on slot {slot}: {max_step}"
        wing_sweep = max_wing_y - min_wing_y
        assert wing_sweep >= 200.0, f"Insufficient flying wing sweep on slot {slot}: {wing_sweep:.2f}"
        if slot in (1, 11):
            assert 120.0 <= min_head_y and max_head_y <= 185.0, (slot, min_head_y, max_head_y)
            assert 0.0 <= min_head_z and max_head_z <= 45.0, (slot, min_head_z, max_head_z)
            for node, a, b in zip(nodes, first_values, previous):
                if node.name.startswith("Bip01") and node.name != "Bip01_Footsteps":
                    assert rotation_distance(a[1], b[1]) <= 0.002, (slot, node.name)
            root_diff = max(abs(a - b) for a, b in zip(first_values[indices["Bip01"]][0], previous[indices["Bip01"]][0]))
            assert root_diff <= 0.01, (slot, root_diff)
        print(f"slot={slot} samples={n} min_y={min_y:.1f} max_y={max_y:.1f} "
              f"head_y=[{min_head_y:.1f}..{max_head_y:.1f}] head_z=[{min_head_z:.1f}..{max_head_z:.1f}] "
              f"wing_sweep={wing_sweep:.1f} max_rotation_step={max_step:.3f}")
    print("PASS: deterministic flying pop-out, battle idle and victory, native slot integrity.")


def test_attack_vfx(package_dir: Path) -> None:
    """Verify mouth-anchored beam origin, zero beam while looking up, and PAR\\x02 alignment."""
    u1 = decompress_segs((package_dir / "815.bin").read_bytes())
    u2 = decompress_segs((package_dir / "816.bin").read_bytes())
    # Verify strict 16-byte PAR\x02 name-table alignment in slot 8
    par_off, par_sz = struct.unpack_from(">II", u2, 4 + 8 * 8)
    par = u2[par_off : par_off + par_sz]
    assert par.startswith(b"PAR\x02")
    par_count = struct.unpack_from(">I", par, 8)[0]
    name_base = (16 + 4 * par_count + 15) & ~15
    assert name_base + 32 * par_count <= struct.unpack_from(">I", par, 16)[0]
    for i in range(par_count):
        nm = par[name_base + 32 * i : name_base + 32 * (i + 1)].split(b"\x00", 1)[0]
        assert nm.endswith(b".gtf"), f"Misaligned PAR entry {i}: {nm!r}"

    nodes = read_rig(u2)
    indices = {n.name: i for i, n in enumerate(nodes)}
    slot6 = clips(u1)[6]
    _, recs = channels(slot6)
    cur = {name: decode(slot6, rec) for name, rec in recs.items()}
    start, end = window(slot6)
    n = sample_count(slot6)

    active_beam_frames = 0
    active_orb_frames = 0
    max_mouth_err = 0.0
    for i in range(n):
        t = end if i == n - 1 else start + i / FPS
        values = pose(nodes, cur, t)
        world = world_positions(nodes, values)
        snout = world[indices["Bip01_HeadNub"]][1]
        chin = world[indices["Bip01_Ponytail_1Nub"]][1]
        mouth_world = tuple(0.5 * (a + b) for a, b in zip(snout, chin))
        e0_scale = values[indices["effect00"]][2][0]
        e1_pos = world[indices["effect01"]][1]
        e1_scale_z = values[indices["effect01"]][2][2]

        if e0_scale > 0.01:
            active_orb_frames += 1
        if 2.50 <= t <= 2.80:
            assert e1_scale_z <= 0.001, f"Beam fired while head looks at sky at t={t:.2f}: sz={e1_scale_z}"
        if e1_scale_z > 0.01:
            active_beam_frames += 1
            err = math.dist(e1_pos, mouth_world)
            max_mouth_err = max(max_mouth_err, err)
            assert err < 5.0, f"Beam origin drifted from mouth at t={t:.2f}: dist={err:.2f} >= 5.0"

    assert active_orb_frames >= 45, f"Too few active charge frames: {active_orb_frames}"
    assert active_beam_frames >= 24, f"Too few active beam frames: {active_beam_frames}"
    print(f"PASS attack_vfx ({package_dir}): orb_frames={active_orb_frames} "
          f"beam_frames={active_beam_frames} max_mouth_dist={max_mouth_err:.2f} (< 5.0)")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--base", type=Path, default=Path("mods/naga-phase2"))
    parser.add_argument("--vfs-root", type=Path, default=Path("game"))
    parser.add_argument("--package", type=Path, default=None,
                        help="Optional built White Naga package directory to run strict attack VFX assertions on")
    args = parser.parse_args()
    test(args.base, args.vfs_root)
    if args.package is not None:
        test_attack_vfx(args.package)
