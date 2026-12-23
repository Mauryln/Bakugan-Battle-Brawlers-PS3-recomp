"""Shared player motion evaluation for fitting and offline rendering."""
import struct
import numpy as np
from build_female_mc_assets import u32
from white_naga_cinematics import decode, euler, window


def motion_tracks(clip, rig):
    tracks = {}
    for node in rig.names:
        if not node:
            continue
        for transform in ("translate", "rotate", "scale"):
            for axis in "XYZ":
                name = f"{node}_{transform}{axis}"
                position = clip.find(name.encode() + b"\0") - 12
                if position < 0:
                    continue
                record = clip[position:position+96+u32(clip, position+84)]
                tracks[name] = decode(clip, record)
    return tracks


def pose_world(rig, tracks, time):
    matrices = []
    for i, (node, parent) in enumerate(zip(rig.nodes, rig.parents)):
        local = np.eye(4)
        if parent >= 0:
            values = []
            for transform, offset in (("translate", 60), ("rotate", 76), ("scale", 88)):
                base = list(struct.unpack_from(">3f", node, offset))
                for axis_index, axis in enumerate("XYZ"):
                    track = tracks.get(f"{rig.names[i]}_{transform}{axis}")
                    if track:
                        base[axis_index] = track.at(time)
                values.append(base)
            translation, rotation, scale = values
            local[:3, :3] = np.asarray(euler(*rotation)) @ np.diag(scale)
            local[:3, 3] = translation
            local = matrices[parent] @ local
        matrices.append(local)
    return np.asarray(matrices)


# Local Z of the unanimated edit parent is vertical in the player bind pose.
# Exactly representable both in PTR floats and in the 1/2048 PMT channel.
HEIGHT_SCALE = 15 / 16
