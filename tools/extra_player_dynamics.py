"""Secondary motion for the private PAL player tracks, in radians."""
import math
import re
import struct

from white_naga_cinematics import FIXED, decode, u32, window


def rotation_keys(clip, offset):
    count, _, _, fmt = struct.unpack_from(">4I", clip, offset + 76)
    if fmt not in (2, 4):
        raise ValueError("Unexpected player rotation curve")
    begin, end = window(clip)
    for j in range(count):
        if fmt == 2:
            pos = offset + 96 + 16*j
            t = struct.unpack_from(">f", clip, pos)[0]
            yield pos + 4, t
        else:
            yield offset + 96 + 2*j, min(end, begin + j/30) if count > 2 else (end if j else begin)


def secondary_motion(data, actor, wind=False, idle=False):
    # Restore the target's bind angles before adding sway. In particular,
    # Jewls' ponytail shares a name with Alice's but not its orientation.
    alice = actor == "alice"
    if alice:
        mapping = {
            "yure_Hair_front01": ("Ponytail_1", (0, 0, -3.0983)),
            "yure_Hair_front02": ("Ponytail_2", (0, 0, -.12184)),
            "Ponytail_1": ("Ponytail_1", (0, 0, -3.0983)),
            "yure_Hair_front": ("Ponytail_2", (0, 0, -.12184)),
            "yure_Hair_L": ("SideHair_L", (0, .12217, 2.5408)),
            "yure_Hair_R": ("SideHair_R", (0, -.12217, 2.5408)),
        }
    else:
        mapping = {
            "HairSide_L": ("yure_Hair_L", (-.294, -.785, -1.226)),
            "HairSide_R": ("yure_Hair_R", (.294, .785, -1.226)),
            "Hair_Front": ("yure_Hige", (0, 0, 2.4724)),
            "Ponytail": ("yure_Hair", (0, 0, -1.4603)),
        }
    out = bytearray(data)
    parts = [m.start() for m in re.finditer(b"PMT\x01", data)]
    for start, stop in zip(parts, parts[1:] + [len(data)]):
        clip = data[start:stop]
        begin, end = window(clip)
        duration = max(end - begin, 1/30)
        heads = {}
        for axis in "XYZ":
            a = clip.find(f"Bip01_Head_rotate{axis}".encode() + b"\0") - 12
            if a >= 0:
                heads[axis] = decode(clip, clip[a:a+96+u32(clip, a+84)])
        for m in re.finditer(rb"Bip01_(\w+?)(_rotate[XYZ])?\x00", clip):
            source = m[1].decode()
            suffix = (m[2] or b"").decode()
            if source in mapping:
                target, rest = mapping[source]
                name = ("Bip01_" + target + suffix).encode()
                if len(name) >= 32 or any(clip[m.end():m.start()+32]):
                    raise ValueError((source, name))
                out[start+m.start():start+m.start()+32] = name.ljust(32, b"\0")
                if not suffix:
                    continue
                axis = suffix[-1]
                tip = target.endswith("_2")
                side = target.endswith(("_L", "_R"))
                lag = .13 if tip else .065
                for pos, t in rotation_keys(clip, m.start()-12):
                    phase = math.tau * (t-begin)/duration
                    driver = heads.get(axis)
                    follow = driver.at(max(begin, t-lag)) - driver.at(t) if driver else 0
                    follow = math.remainder(follow, math.tau) * math.sin(.5*phase)**2
                    gust = math.sin(phase - lag*7) + .28*math.sin(3*phase - lag*15)
                    amount = (.18 if wind else .035) if alice else .027
                    if side:
                        amount *= .55
                    bend = amount*gust + .34*max(-.4, min(.4, follow))
                    if axis == "X":
                        bend *= .18
                    if axis == "Z":
                        # Negative local Z tips the back chain away from the dress.
                        bend = .38*bend - (.12 if wind and not side else .025)
                    value = rest["XYZ".index(axis)] + bend
                    struct.pack_into(">h", out, start+pos, round(value*FIXED))
            elif source in ("L_UpperArm", "R_UpperArm") and suffix == "_rotateY":
                # Reduce adduction around the torso. Keep overhead gestures
                # and the throwing hand's release window intact.
                for pos, t in rotation_keys(clip, m.start()-12):
                    angle = struct.unpack_from(">h", clip, pos)[0] / FIXED
                    weight = max(0, 1 - abs(abs(angle)-1.23)/.86)
                    delta = (.11 if idle else .055) * weight
                    if not idle:
                        delta *= math.sin(math.pi*(t-begin)/duration)**2
                    struct.pack_into(">h", out, start+pos, round((angle-math.copysign(delta, angle))*FIXED))
    return bytes(out)
