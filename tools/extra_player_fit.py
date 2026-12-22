"""Fit private player PMTs to the PAL camera and stage in rig space."""
import re
import struct

from white_naga_cinematics import Node, decode, euler, product, apply, u32, FIXED

# Keep Jenny's quieter opening, idle and paired pose. Jewls supplies the
# shorter throw, reactions and complete result sequences (including loops).
JEWLS_MOVES = {2, *range(9, 22), 23, 24, *range(28, 33)}


def skeleton(model):
    data = model[model.index(b"PMD\x01"):]
    count = u32(data, 32)
    if data[16:20] != b"PTR\x01" or not 5 <= count <= 256:
        raise ValueError("Unexpected player skeleton")
    nodes = {}
    names = []
    for i in range(count):
        a = 48 + 8 * count + u32(data, 48 + 4*i)
        name = data[a+12:a+44].split(b"\0", 1)[0].decode()
        parent = struct.unpack_from(">i", data, a+44)[0]
        names.append(name)
        if name.startswith("Bip01"):
            nodes[name] = Node(name, parent, *(struct.unpack_from(">3f", data, a+n)
                                             for n in (60, 76, 88)))
    paths = {}
    for end in ("L_Toe0", "R_Toe0", "Head"):
        path = []
        node = nodes["Bip01_" + end]
        while True:
            path.append(node)
            if node.name == "Bip01":
                break
            node = nodes[names[node.parent]]
        paths[end] = path[::-1]
    return paths


def heights(paths, pose):
    # The actor parent rotates Z up into world Y. Measure relative to
    # Bip01, including ankle and toe channels on both legs.
    def height(path):
        rotation = euler(0, 0, 0)
        z = 0
        for node in path:
            if node.name != "Bip01":
                z += apply(rotation, node.position)[2]
            rotation = product(rotation, euler(*pose.get(node.name, node.rotation)))
        return z
    return min(height(paths[s]) for s in ("L_Toe0", "R_Toe0")), height(paths["Head"])


def curves(clip, paths):
    result = {}
    for node in {n.name for path in paths.values() for n in path}:
        axes = []
        for axis in "XYZ":
            offset = clip.find((node + "_rotate" + axis).encode() + b"\0") - 12
            if offset < 0:
                axes.append(None)
            else:
                axes.append(decode(clip, clip[offset:offset + 96 + u32(clip, offset+84)]))
        result[node] = axes
    return result


def pose_at(tracks, t, paths):
    return {node.name: tuple(c.at(t) if c else default for c, default in
                             zip(tracks[node.name], node.rotation))
            for path in paths.values() for node in path}


def fit_motion(data, donor, target, framing=1.):
    # Fit the height used by the original camera without altering the
    # horizontal motion, clip duration, rotations or shared PMD asset.
    ref_floor, ref_head = heights(donor, {})
    floor, head = heights(target, {})
    scale = round(FIXED * framing * (ref_head - ref_floor) / (head - floor)) / FIXED
    donor_toe = ref_floor + donor["Head"][0].position[2]
    target_toe = floor + target["Head"][0].position[2]
    result = bytearray(data)
    offsets = [m.start() for m in re.finditer(b"PMT\x01", data)]
    if not offsets:
        raise ValueError("Missing PMT")
    for start, end in zip(offsets, offsets[1:] + [len(data)]):
        clip = data[start:end]
        for axis in "XYZ":
            a = clip.index(("base_scale" + axis).encode() + b"\0") - 12
            count, _, _, encoding = struct.unpack_from(">4I", clip, a + 76)
            if encoding not in (2, 4):
                raise ValueError("Unexpected scale encoding")
            for j in range(count):
                key = start + a + 96 + (16*j + 4 if encoding == 2 else 2*j)
                if struct.unpack_from(">h", data, key)[0] != FIXED:
                    raise ValueError("Animated base scale")
                struct.pack_into(">h", result, key, round(scale * FIXED))
        tracks = curves(clip, target)
        a = clip.index(b"Bip01_translateZ\0") - 12
        z = decode(clip, clip[a:a + 96 + u32(clip, a+84)])
        encoding = u32(clip, a+88)
        if encoding not in (1, 3):
            raise ValueError("Unexpected root height encoding")
        for j, (t, value) in enumerate(zip(z.times, z.values)):
            old = heights(donor, pose_at(tracks, t, donor))[0]
            new = heights(target, pose_at(tracks, t, target))[0]
            # Keep any deliberate lift off the floor, e.g. during a throw.
            height = max(0, value + old - donor_toe) / scale + target_toe - new
            key = start + a + 96 + (20*j + 4 if encoding == 1 else 4*j)
            struct.pack_into(">f", result, key, height)
    return bytes(result)
