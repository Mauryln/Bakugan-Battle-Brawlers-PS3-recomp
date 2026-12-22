"""Extend PAL cha_256 and its SPANI timelines using the disc's own templates."""
import struct
import subprocess
from pathlib import Path

from PIL import Image
from build_naga_assets import compress_segs, encode_dxt5_rgba

ANIM = 0x5556A0
PIXELS = 0x120
DONORS = (5, 7)  # Masquerade, Klaus in the guest roster, not the D00 paths.
GRID_SLOTS = (7, 10)


def word(data, offset):
    return struct.unpack_from(">I", data, offset)[0]


def directory(parts, header=b""):
    offset = len(header) + 8 + 4 * len(parts)
    entries = []
    for part in parts:
        entries.append(offset)
        offset += len(part)
    return header + struct.pack(">II" + "I" * len(parts), len(parts), offset, *entries) + b"".join(parts)


def split(data, head=0):
    n = word(data, head)
    offsets = list(struct.unpack_from(f">{n}I", data, head + 8)) + [word(data, head + 4)]
    if offsets != sorted(offsets) or offsets[-1] > len(data):
        raise ValueError("Invalid SPANI directory")
    return [data[a:b] for a, b in zip(offsets, offsets[1:])]


def group(original, layers):
    return directory(layers, original[:4])


def frame(timeline, index):
    # Frame 17 in the two portrait timelines is a 68-byte solid quad.
    # All other keys here are 72-byte sprite records in descending order.
    pos = 4 + timeline[3] + (16 - index) * 72
    key = bytearray(timeline[pos:pos+72])
    if key[:5] != bytes([1, 18, 0, index, 4]):
        raise ValueError(f"Invalid donor frame {index}")
    return key


def extend_animation(data):
    groups = split(data[20:])
    uv = word(data, 12)
    tail = word(data, 16)
    textures = bytearray(data[uv+8:tail])
    if len(groups) != 87 or len(textures) != 107 * 20:
        raise ValueError("Expected PAL chara_sel")
    layers = split(groups[54], 4)
    icons = split(groups[60], 4)[1]
    if len(layers) != 19:
        raise ValueError("Unexpected character grid")

    def sprite(x, y, w, h):
        index = len(textures) // 20
        # SPANI stores the vertical coordinate first.
        textures.extend(struct.pack(">I4f", 0, y/2048, x/2048, (y+h)/2048, (x+w)/2048))
        return index

    for n, donor in enumerate(DONORS):
        y = 1536 + n * 256
        key = frame(icons, donor)
        if struct.unpack_from(">H", key, 6)[0] != 15 + donor:
            raise ValueError("Unexpected icon UV")
        struct.pack_into(">HH", key, 2, 0, 0x0400)
        struct.pack_into(">H", key, 6, sprite(0, y, 99, 84))
        key[0] = 0
        # Private single-pose groups keep the game's original 18 conditional
        # work objects in order. The grid parent drives their fade and position.
        icon = group(groups[60], [bytes(4), struct.pack(">HH", 1, 72) + key])
        layer = bytearray(layers[1 + GRID_SLOTS[n]])
        if word(layer, 8) != 0x0300003A:
            raise ValueError("Unexpected selector layer")
        struct.pack_into(">H", layer, 10, len(groups))
        groups.append(icon)
        first = 1 + n * 8
        x0, row_y = struct.unpack_from(">hh", layers[first], 20)
        end = struct.unpack_from(">h", layers[first+7], 20)[0]
        next_x = end + round((end-x0)/7)
        struct.pack_into(">hhhhhh", layer, 20, next_x, row_y, next_x, row_y, next_x, row_y)
        layers.append(layer)
    groups[54] = group(groups[54], layers)

    for index in (24, 40):
        parts = split(groups[index], 4)
        old = parts[1]
        keys = []
        for n, donor in enumerate(DONORS):
            key = frame(old, donor)
            y = 1536 + n * 256
            tex = sprite(128, y, 397, 214) if index == 24 else sprite(544, y, 177, 215)
            struct.pack_into(">H", key, 2, 18+n)
            struct.pack_into(">H", key, 6, tex)
            if index == 40:
                struct.pack_into(">hhhhhh", key, 16, 0, 0, 0, 0, 0, 0)
                struct.pack_into(">hh", key, 36, -88, -107)
                key[40:52] = key[36:40] * 3
            keys.append(key)
        keys[1][0] = 0
        parts[1] = struct.pack(">HH", 20, 72) + keys[1] + keys[0] + b"\x01" + old[5:]
        groups[index] = group(groups[index], parts)
    section = directory(groups)
    uv_data = struct.pack(">II", len(textures)//20, len(textures)+8) + textures
    start = 20 + len(section)
    result = data[:12] + struct.pack(">II", start, start+len(uv_data)) + section + uv_data + data[tail:]
    return result + bytes(-len(result) % 16)


def export_model(out, data, actor):
    # D00 player mesh section. Export bind-pose triangles and the original
    # GTF textures for the offline orthographic portrait camera.
    start = data.index(b"PME\x01")
    count = word(data, start + 16)
    archive = data.index(b"PAR\x02")
    with (out / f"{actor}.mesh").open("wb") as stream:
        for index in range(count):
            mesh = start + 32 + 8*count + word(data, start + 32 + index*4)
            vertices = word(data, mesh + 68)
            if word(data, mesh + 76) != vertices * 52:
                continue  # outline pass and separate staff
            base = mesh + word(data, mesh + 4)
            indices = base + word(data, mesh + 84)
            for j in range(word(data, mesh + 92)):
                material, first, size, strip = struct.unpack_from(">4I", data, base + word(data, mesh+96) + j*24)
                mapping = ((0, 2, None, 3, 4, 5, 5, 6, 7, 7) if actor == "alice" else
                           (0, 2, 3, 5, 4, 6, 7, None, 8, 9, 8, 2))
                tex = mapping[material]
                if tex is None:
                    continue
                target = out / f"{actor}_{tex}.png"
                gtf = archive + word(data, archive + 16 + tex*4)
                width, height = struct.unpack_from(">HH", data, gtf+32)
                pixels = gtf + word(data, gtf+16)
                codec = {134: (1, "DXT1"), 136: (3, "DXT5")}[data[gtf+24]]
                Image.frombytes("RGBA", (width, height), data[pixels:pixels+word(data, gtf+20)],
                                "bcn", codec).save(target)
                ids = struct.unpack_from(f">{size}H", data, indices + first*2)
                if strip:
                    ids = [v for tri in zip(ids, ids[1:], ids[2:])
                           if 0x7fff not in tri and len(set(tri)) == 3 for v in tri]
                if max(ids) >= vertices or len(ids) % 3:
                    raise ValueError("Invalid PMD topology")
                stream.write(struct.pack("<II", tex, len(ids)))
                for v in ids:
                    stream.write(struct.pack("<5f", *struct.unpack_from(">3f12x2f", data, base + v*52)))


def build_selector(pack, raw):
    source = raw(2321)
    animation = extend_animation(source[ANIM:])
    out = pack / "selector"
    out.mkdir(exist_ok=True)
    # Supply the actual Masquerade and Klaus atlas masks to the sprite compiler.
    atlas = Image.frombytes("RGBA", (2048, 2048), source[PIXELS:PIXELS+4194304], "bcn", (3, "DXT5"))
    atlas.save(out / "cha_256.png")
    export_model(out, raw(962), "alice")
    export_model(out, raw(956), "hal_g")
    subprocess.run(["powershell.exe", "-NoProfile", "-File", str(Path(__file__).with_name(
        "extra_selector_sprites.ps1")), str(pack)], check=True)
    patches = []
    for level in range(6):
        with Image.open(out / f"sprites{level}.png") as image:
            blocks = encode_dxt5_rgba(image)
        stride = 2048 >> level
        width = 768 >> level
        base = PIXELS + sum((2048 >> i)**2 for i in range(level))
        for y in range(0, 512 >> level, 4):
            pos = base + ((1536 >> level) + y) * stride
            patches.append((pos, blocks[y*width:(y+4)*width]))
    for index in range(2321, 2329):
        original = raw(index)
        if original[ANIM:] != source[ANIM:] or original[32:192] != source[32:192]:
            raise ValueError(f"Unexpected PAL layout {index}")
        data = bytearray(original[:ANIM])
        for pos, block in patches:
            data[pos:pos+len(block)] = block
        (out / f"{index}.bin").write_bytes(compress_segs(data + animation))
