"""Alpha's PAL PMT tracks and skinned Darkus projectiles. Run inside the Blender exporter."""
import math
import struct

import numpy as np

import export_mc_base as base
import white_naga_cinematics as pmt
import white_naga_codec as codec

# Mouth centers just beyond the teeth in Alpha.obj's Y-up bind space.
MUZZLES = ((39, 95, 78), (-38, 94, 74), (4, 120, 82))
HEADS = ("Bip01_Head_L", "Bip01_Head_R", "Bip01_Head")
ROOT = b"_14_DualHydranoid_root_translat"


def unique_channels(clip):
    # PAL truncates all three translation labels to 31 bytes. Alias only their PCU
    # labels while using the shared codec, then restore them byte for byte.
    graph = pmt.u32(clip, 8)
    start = graph + pmt.le32(clip, graph + 28)
    body = start + pmt.le32(clip, start + 24)
    data = bytearray(clip)
    aliases = []
    for i in range(pmt.u32(clip, start + 16)):
        off = body + pmt.u32(clip, start + 32 + 4*i) + 12
        if data[off:off+31] == ROOT:
            alias = ROOT[:-1] + bytes([65 + len(aliases)])
            assert alias not in clip
            data[off:off+31] = alias
            aliases.append(alias)
    assert len(aliases) == 3
    return bytes(data), aliases


def pose(ptr, curves, time):
    nodes = []
    for node in ptr:
        sample = node.copy()
        for field, attr in (("position", "translate"), ("rotation", "rotate"), ("scale", "scale")):
            sample[field] = tuple(curves[k].at(time) if (k := node["name"]+"_"+attr+axis) in curves else v
                                  for axis, v in zip("XYZ", node[field]))
        nodes.append(sample)
    return nodes


def animate(clip, slot, ptr):
    clip, aliases = unique_channels(clip)
    records = pmt.channels(clip)[1]
    curves = {k: pmt.decode(clip, r) for k, r in records.items()}
    ids = {p["name"]: i for i, p in enumerate(ptr)}
    inv = np.linalg.inv(np.array(base.world_matrices(ptr)))
    start, end = pmt.window(clip)
    count = pmt.sample_count(clip)
    attack = slot in (2, 6)
    release = (93 if slot == 6 else 17) / 30
    charge = 1.78 if slot == 6 else 0.0
    tracks, origins = {}, {}
    for frame in range(count):
        time = start + frame / 30
        t = frame / (count - 1)
        if attack or slot == 0:
            nodes = pose(ptr, curves, time)
            spine = ids["Bip01_Spine1"]
            forward = (np.array(base.world_matrices(nodes)[spine]) @ inv[spine])[:3, 2]
            tilt = math.atan2(forward[1], math.hypot(forward[0], forward[2]))
            for j, suffix in enumerate(("_L", "_R", "")):
                side = (1, -1, 0)[j]
                if slot == 0:
                    # Uncoil in a staggered fan, lift for the roar, then settle into idle.
                    u = t - (0.07, 0.13, 0)[j]
                    lift = pmt.pulse(.24, .52, .66, .84, u)
                    pitch = .27 * lift - .12 * pmt.pulse(.02, .16, .21, .39, u)
                    yaw = side * (.12 * (1-pmt.smooth(0, .35, t)) + .24 * lift) + .16 * math.sin(9*u) * lift
                    blend = 1 - pmt.smooth(.8, 1, t)
                else:
                    pull = pmt.pulse(charge, release-.12, release-.08, release+.09, time)
                    pitch = .19*pull - .13*pmt.pulse(release-.08, release+.09, release+.18, release+.48, time)
                    yaw = side * (.13*pull - .07*pmt.pulse(release, release+.12, release+.23, release+.5, time))
                    blend = pmt.pulse(0, .28, .81, 1, t)
                # Counter the donor's deep crouch so the mouths face the opponent.
                pitch -= .84 * tilt
                chain = ["Bip01_Neck"+suffix]
                if side:
                    chain += [chain[0]+"02", chain[0]+"03"]
                chain.append(HEADS[j])
                for name in chain:
                    idx = ids[name]
                    native = nodes[idx]["rotation"]
                    rest = ptr[idx]["rotation"]
                    # Rotate around model axes, distributed over neck and skull.
                    basis = inv[idx, :3, :3]
                    turn = np.array(pmt.euler(-pitch/len(chain), yaw/len(chain), 0))
                    target = np.array(pmt.euler(*rest)) @ basis @ turn @ basis.T
                    angles = pmt.angles(target, native)
                    rot = list(native)
                    for k, axis in enumerate("XYZ"):
                        key = name+"_rotate"+axis
                        if key in curves:
                            rot[k] = pmt.mix(native[k], angles[k], blend)
                            tracks.setdefault(key, []).append(rot[k])
                    nodes[idx]["rotation"] = rot
            world = np.array(base.world_matrices(nodes))
        for j, mouth in enumerate(MUZZLES):
            effect = f"effect{j:02d}"
            size = 0.0001
            # Only the full ranged attack launches plasma. The short motion
            # starts immediately and also plays with the camera close to the model.
            visible = slot == 6 and charge < time < release + .58
            tracks.setdefault(effect+"_visibility", []).append(float(visible))
            if slot == 6:
                head = ids[HEADS[j]]
                parent = ptr[ids[effect]]["parent"]
                local = np.linalg.inv(world[parent]) @ world[head] @ inv[head] @ [*mouth, 1]
                if time <= release:
                    origins[j] = local[:3]
                else:
                    # Freeze launch position in the effect parent's frame, independent of recoil.
                    d = min(1., (time-release)/.58)
                    local[:3] = origins[j] * (1-d) + np.array([0, -760, 56])*d
                size += pmt.pulse(charge, release-.12, release+.44, release+.58, time) * (1+.055*math.sin(32*time+j))
                for axis, value in zip("XYZ", local):
                    tracks.setdefault(effect+"_translate"+axis, []).append(float(value))
                tracks.setdefault(effect+"_rotateZ", []).append(10*(time-start)/(end-start))
            for axis in "XYZ":
                tracks.setdefault(effect+"_scale"+axis, []).append(size)
    result = pmt.rebuild_clip(clip, tracks)
    decoded = pmt.channels(result)[1]
    for k, samples in tracks.items():
        actual = pmt.decode(result, decoded[k]).values
        assert np.allclose(actual[:count], samples, atol=.00026)
    for alias in aliases:
        result = result.replace(alias, ROOT)
    assert pmt.window(result) == (start, end)
    return result


def motion_bank(raw, ptr):
    start, table = pmt.read_slots(raw)
    bank = bytearray(raw[start:start+min(o for o, _ in table)])
    seen = {}
    for slot, (off, length) in enumerate(table):
        if off not in seen:
            clip = animate(raw[start+off:start+off+length], slot, ptr)
            seen[off] = len(bank), len(clip)
            bank.extend(clip)
        struct.pack_into(">II", bank, 4+8*slot, *seen[off])
    assert len(seen) == 7 and table[6] == table[9] and table[2] == table[5]
    return bytes(bank)


def paint_plasma(verts, tris, rgba):
    # Reserve the unused top strip of the wing atlas for a seamless plasma map.
    assert all(verts[i]["uv"][1] < .79 for *indices, mat in tris if mat == 1 for i in indices)
    y, x = np.mgrid[0:96, 0:512]
    a, b = x*math.tau/511, y*math.pi/95
    field = np.sin(5*a+4*b+np.sin(9*b)) + np.cos(7*b-3*a+.55*np.sin(17*a+19*b))
    energy = np.exp(-abs(field)*5) + .35*np.exp(-abs(field)*1.4) + .22*np.sin(b)**2
    pixels = np.frombuffer(rgba, np.uint8).reshape(512, 512, 4)
    pixels[:96, :, :3] = np.clip([115, 2, 170] + energy[..., None]*[235, 157, 140], 0, 255)


def attach_orbs(pmd, sphere):
    """Use rigid PME nodes so visibility applies independently of the body and outline."""
    off, size = codec.slots(sphere)[0]
    template = next(r[0] for _, magic, r, _ in codec.pmd_sections(sphere[off:off+size])
                    if magic == b"PME\x01")
    vertices, triangles = [], []
    for row in range(11):
        lat = math.pi*(row/10-.5)
        for col in range(17):
            lon = math.tau*col/16
            normal = (math.cos(lat)*math.cos(lon), math.sin(lat), math.cos(lat)*math.sin(lon))
            i = len(vertices)
            vertices.append((tuple(9*v for v in normal), normal, ((1+509*col/16)/512, (2+91*row/10)/512)))
            if col and row > 1:
                triangles.append((i-18, i-1, i-17))
            if col and 0 < row < 10:
                triangles.append((i-1, i, i-17))

    out = bytearray(pmd[:codec.u32(pmd, 8)])
    nodes = []
    for start, magic, records, end in codec.pmd_sections(pmd):
        if magic == b"PTR\x01":
            for i, record in enumerate(records):
                if record[12:44].rstrip(b"\0") in (b"effect00", b"effect01", b"effect02"):
                    nodes.append(i)
                    # Before the first PMT sample the model uses the PTR rest scale.
                    rest = bytearray(record)
                    struct.pack_into(">3f", rest, 0x58, .0001, .0001, .0001)
                    records[i] = bytes(rest)
        elif magic == b"PME\x01":
            assert len(nodes) == 3
            for node in nodes:
                header = bytearray(template[:0xfc])
                struct.pack_into(">II", header, 0x30, node, 0)
                orb = bytearray(codec.mesh_record(header, vertices, triangles, False))
                struct.pack_into(">I", orb, 0xfc + codec.u32(orb, 0x60), 1)
                assert codec.u32(orb, len(orb)-4) == node
                records.append(bytes(orb))
        else:
            out.extend(pmd[start:end])
            continue
        out.extend(codec.encode_table(pmd[start:start+32], records))
    return bytes(out) + bytes(-len(out) % 16)
