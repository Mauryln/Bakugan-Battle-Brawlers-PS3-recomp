"""Encode the original White Naga articulated mesh for the PAL D00 overlay.

Only the custom Phase 2 sphere's structural template is used. Its geometry,
joint positions, rotation curves and texture pixels are replaced from the
exported Blender model. Coordinates stay in the original rigid-part space:
Blender's Z-up coordinates, native root's -pi/2 X rotation, game units/mm.
"""
from __future__ import annotations

import argparse
import json
import math
import struct
from collections import Counter
from pathlib import Path

from build_naga_assets import compress_segs, decompress_segs, rename_naga_sphere_textures

GROUPS = ("body", "wing_l", "wing_r", "foot_r", "foot_l", "neck", "head", "horn")
PARENTS = {"body": None, "wing_l": "body", "wing_r": "body", "foot_l": "body",
           "foot_r": "body", "neck": "body", "head": "neck", "horn": "head"}
# The calibrated Phase 2 custom rig: 0.596213281 game units / 6.80000019 mm.
SCALE = 0.08767842
STRIP_RESTART = 0x7FFF
SWATCHES = {
    "Ivory": (231, 226, 209),
    "InnerIvory": (205, 194, 173),
    "Slate": (63, 76, 106),
    "DarkSteel": (46, 55, 73),
    "Steel": (147, 151, 159),
    "Red": (180, 28, 42),
}
ALIASES = {"White": "Ivory", "Blue": "Slate", "Gray": "Steel"}


def u32(data, off):
    return struct.unpack_from(">I", data, off)[0]


def tables(data, start, head_bytes):
    """Sections carry a count, a relative offset table and a size table."""
    n = u32(data, start + 16)
    base = start + head_bytes + 8*n
    extent = u32(data, start + 12)
    offsets = struct.unpack_from(f">{n}I", data, start + head_bytes)
    sizes = struct.unpack_from(f">{n}I", data, start + head_bytes + 4*n)
    if base + extent > len(data) or any(o+s > extent for o,s in zip(offsets,sizes)):
        raise ValueError("Section table exceeds its enclosing buffer")
    return [data[base+o:base+o+s] for o,s in zip(offsets,sizes)], base+extent


def encode_table(header, records):
    header = bytearray(header)
    sizes = [len(r) for r in records]
    offsets = [0]
    for length in sizes[:-1]:
        offsets.append(offsets[-1] + length)
    struct.pack_into(">II", header, 12, sum(sizes), len(records))
    if header[:4] == b"PCU\x01":
        n = len(records)
        struct.pack_into("<3I", header, 0x14, 0x20 + 4 * n, 0x20 + 8 * n, 0x20 + 8 * n + sum(sizes))
    return bytes(header) + struct.pack(f">{len(records)*2}I", *offsets, *sizes) + b"".join(records)


def slots(raw):
    n = u32(raw, 0)
    if n not in (2, 12, 24):
        raise ValueError("Unsupported sphere slot count")
    records = [struct.unpack_from(">II", raw, 4+i*8) for i in range(n//2)]
    if any(p+n > len(raw) for p,n in records):
        raise ValueError("Slot outside its container")
    return records


def rewrite_slots(template, replacements, header_size):
    header = bytearray(template[:header_size])
    result = bytearray(header)
    for slot, (off, count) in enumerate(slots(template)):
        if count == 0:
            if slot in replacements:
                raise ValueError("Cannot replace empty slot")
            continue
        value = replacements.get(slot, template[off:off+count])
        while len(result) % 16:
            result.append(0)
        struct.pack_into(">II", result, 4+8*slot, len(result), len(value))
        result.extend(value)
    while len(result) % 16:
        result.append(0)
    return bytes(result)


def vector(value):
    if len(value) != 3 or not all(math.isfinite(v) for v in value):
        raise ValueError(f"Invalid 3D vector: {value}")
    return tuple(map(float,value))


def sub(a,b):
    return tuple(x-y for x,y in zip(a,b))


def scale(vec, value):
    return tuple(v*value for v in vec)


def cross(a,b):
    return (a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0])


def length(v):
    return math.sqrt(sum(x*x for x in v))


def unit(v):
    n = length(v)
    if n <= 1e-15:
        raise ValueError("Zero-length mesh normal")
    return scale(v,1/n)


def swatch(value):
    value = ALIASES.get(value,value)
    if value not in SWATCHES:
        raise ValueError(f"Unsupported White Naga swatch: {value}")
    return value


def palette_uv(color):
    return ((list(SWATCHES).index(color)+0.5)/len(SWATCHES),0.5)


def rgb565(rgb):
    r,g,b=rgb
    return (round(r*31/255)<<11)|(round(g*63/255)<<5)|round(b*31/255)


def constant_dxt1(rgb):
    p=rgb565(rgb)
    return struct.pack("<HHI",p,p,0)


def flat_normal_dxt5():
    # DXT5 flat +Z normal encoded with constant alpha X and green Y.
    return bytes([128,128,0,0,0,0,0,0]) + constant_dxt1((128,128,255))


def encode_dxt1_rgb_array(arr_rgb) -> bytes:
    """Fast vectorized DXT1 (BC1) RGB encoder for an (H, W, 3) uint8 array."""
    import numpy as np

    h, w, _ = arr_rgb.shape
    if w < 4 or h < 4:
        # Smallest mip levels (2x2 or 1x1): pad to 4x4 by repeating edge pixels
        pad = np.zeros((max(4, h), max(4, w), 3), dtype=np.uint8)
        for y in range(pad.shape[0]):
            for x in range(pad.shape[1]):
                pad[y, x] = arr_rgb[min(y, h - 1), min(x, w - 1)]
        arr_rgb = pad
        h, w = arr_rgb.shape[:2]

    bh, bw = h // 4, w // 4
    blocks = arr_rgb.reshape(bh, 4, bw, 4, 3).transpose(0, 2, 1, 3, 4).reshape(bh * bw, 16, 3).astype(np.int32)
    n = blocks.shape[0]
    rgb_hi = blocks.max(axis=1)
    rgb_lo = blocks.min(axis=1)
    axis = (rgb_hi - rgb_lo).astype(np.float32)
    proj = (blocks.astype(np.float32) * axis[:, None, :]).sum(axis=2)
    rows = np.arange(n)
    p0 = blocks[rows, proj.argmax(axis=1)]
    p1 = blocks[rows, proj.argmin(axis=1)]

    def to_565(c):
        return (((c[:, 0] * 31 + 127) // 255) << 11 |
                ((c[:, 1] * 63 + 127) // 255) << 5 |
                ((c[:, 2] * 31 + 127) // 255)).astype(np.uint32)

    c0 = to_565(p0)
    c1 = to_565(p1)
    swap = c0 < c1
    c0, c1 = np.where(swap, c1, c0), np.where(swap, c0, c1)

    def from_565(c):
        return np.stack([
            ((c >> 11) & 31) * 255 // 31,
            ((c >> 5) & 63) * 255 // 63,
            (c & 31) * 255 // 31,
        ], axis=1).astype(np.int32)

    q0, q1 = from_565(c0), from_565(c1)
    c_pal = np.stack([q0, q1, (2 * q0 + q1 + 1) // 3, (q0 + 2 * q1 + 1) // 3], axis=1)
    diff = blocks[:, :, None, :] - c_pal[:, None, :, :]
    c_idx = (diff * diff).sum(axis=3).argmin(axis=2).astype(np.uint32)
    # When c0 == c1, index 0 selects c0 directly (avoids 3-color + transparent mode)
    c_idx = np.where((c0 == c1)[:, None], 0, c_idx)
    c_bits = np.zeros(n, dtype=np.uint32)
    for k in range(16):
        c_bits |= (c_idx[:, k] & 3) << (2 * k)

    out = np.empty((n, 8), dtype=np.uint8)
    out[:, 0] = c0 & 0xFF
    out[:, 1] = (c0 >> 8) & 0xFF
    out[:, 2] = c1 & 0xFF
    out[:, 3] = (c1 >> 8) & 0xFF
    out[:, 4] = c_bits & 0xFF
    out[:, 5] = (c_bits >> 8) & 0xFF
    out[:, 6] = (c_bits >> 16) & 0xFF
    out[:, 7] = (c_bits >> 24) & 0xFF
    return out.tobytes()


def encode_normal_dxt5nm(norm_img) -> bytes:
    """Encode a tangent-space normal map PNG into PS3 DXT5nm (X in Alpha, Y in Green)."""
    import numpy as np
    from PIL import Image
    from build_naga_assets import encode_dxt5_rgba

    arr = np.asarray(norm_img.convert("RGB"), dtype=np.uint8)
    swizzled = np.empty((arr.shape[0], arr.shape[1], 4), dtype=np.uint8)
    swizzled[:, :, 0] = 128          # R constant
    swizzled[:, :, 1] = arr[:, :, 1] # G = normal Y
    swizzled[:, :, 2] = 255          # B constant
    swizzled[:, :, 3] = arr[:, :, 0] # A = normal X
    return encode_dxt5_rgba(Image.fromarray(swizzled, mode="RGBA"))


def palette_par(template, diffuse_path: Path | None = None, normal_path: Path | None = None):
    result=bytearray(template)
    if result[:4] != b"PAR\x02" or u32(result,8)!=2:
        raise ValueError("Unexpected Phase 2 texture package")
    for i in range(2):
        off=u32(template,16+4*i)
        rel,n=struct.unpack_from(">II",template,off+16)
        w,h=struct.unpack_from(">HH",template,off+32)
        fmt,mips=template[off+24:off+26]
        start=off+rel
        if i==0 and fmt==0x86:
            if diffuse_path is not None and diffuse_path.is_file():
                import numpy as np
                from PIL import Image

                img = Image.open(diffuse_path).convert("RGB")
                if img.size != (w, h):
                    img = img.resize((w, h), Image.Resampling.LANCZOS)
                payload = bytearray()
                mw, mh = w, h
                for level in range(mips):
                    mip_img = img if level == 0 else img.resize((mw, mh), Image.Resampling.LANCZOS)
                    payload.extend(encode_dxt1_rgb_array(np.asarray(mip_img, dtype=np.uint8)))
                    mw = max(1, mw >> 1)
                    mh = max(1, mh >> 1)
            else:
                payload=bytearray()
                colors=tuple(SWATCHES.values())
                for level in range(mips):
                    cols=max(1,(w>>level)//4)
                    rows=max(1,(h>>level)//4)
                    row=b"".join(constant_dxt1(colors[min(len(colors)-1,int((x+0.5)*len(colors)/cols))])
                                 for x in range(cols))
                    payload.extend(row*rows)
        elif i==1 and fmt==0x88 and mips==1:
            if normal_path is not None and normal_path.is_file():
                from PIL import Image

                nimg = Image.open(normal_path).convert("RGB")
                if nimg.size != (w, h):
                    nimg = nimg.resize((w, h), Image.Resampling.LANCZOS)
                payload = encode_normal_dxt5nm(nimg)
            else:
                payload=flat_normal_dxt5()*(max(1,w//4)*max(1,h//4))
        else:
            raise ValueError("Unexpected Phase 2 GTF format")
        if len(payload)!=n or start+n>len(template):
            raise ValueError("Texture dimensions disagree with declared mip payload")
        result[start:start+n]=payload
    return bytes(result)


def prepare_mesh(mesh,pivot):
    """Keep rigid local coordinates, preserving real UVs when present or falling back to swatches."""
    pos=[scale(sub(vector(p),pivot),SCALE) for p in mesh["positions"]]
    normals=[unit(q) if length(q)>1e-15 else None for q in map(vector,mesh["normals"])]
    colors=[swatch(c) for c in mesh["swatches"]]
    raw_uvs=mesh.get("uvs")
    if raw_uvs is not None and len(raw_uvs)!=len(pos):
        raise ValueError("Mesh UV stream length disagrees with positions")
    triangles=mesh["triangles"]
    face_colors=mesh.get("face_swatches")
    if not pos or len(pos)!=len(normals) or len(pos)!=len(colors):
        raise ValueError("Mesh vertex stream lengths disagree")
    if not triangles or (face_colors is not None and len(face_colors)!=len(triangles)):
        raise ValueError("Mesh face stream lengths disagree")
    vertices=[]
    indices=[]
    dedup={}
    for number,tri in enumerate(triangles):
        if len(tri)!=3 or len(set(tri))!=3 or any(not isinstance(i,int) or not 0<=i<len(pos) for i in tri):
            raise ValueError(f"Invalid triangle at {number}")
        face_normal=cross(sub(pos[tri[1]],pos[tri[0]]),sub(pos[tri[2]],pos[tri[0]]))
        if length(face_normal)<=1e-15:
            continue
        face_normal=unit(face_normal)
        color = (swatch(face_colors[number]) if face_colors is not None
                 else Counter(colors[i] for i in tri).most_common(1)[0][0])
        output=[]
        for i in tri:
            normal=normals[i] if normals[i] is not None else face_normal
            uv = (float(raw_uvs[i][0]), float(raw_uvs[i][1])) if raw_uvs is not None else palette_uv(color)
            key=(i,uv,normal)
            if key not in dedup:
                dedup[key]=len(vertices)
                vertices.append((pos[i],normal,uv))
            output.append(dedup[key])
        indices.append(tuple(output))
    if not vertices or not indices or len(vertices)>=STRIP_RESTART:
        raise ValueError("Part exceeds native 15-bit vertex index range or contains no triangles")
    return vertices,indices


def snorm(value):
    return round(max(-1,min(1,value))*32767)


def vertex_stream(vertices,line):
    out=bytearray()
    for pos,n,uv in vertices:
        out.extend(struct.pack(">4f",*pos,1.0))
        if not line:
            # Select the least-parallel axis to obtain a stable tangent.
            axis=min(range(3),key=lambda i:abs(n[i]))
            tangent=unit(cross(n,tuple(float(i==axis) for i in range(3))))
            out.extend(struct.pack(">4h2f4h",*(snorm(x) for x in (*n,n[2])),*uv,
                                   *(snorm(x) for x in (*tangent,1))))
    return bytes(out)


def mesh_record(template,vertices,triangles,line):
    if u32(template,4)!=0xFC or u32(template,0x40)!=(1 if line else 0x207):
        raise ValueError("Unexpected PME record vertex layout")
    stream=vertex_stream(vertices,line)
    # The guest expects reversed winding and isolated triangle strips with
    # 0x7fff restart; the count excludes the final restart but retains padding.
    indices=b"".join(struct.pack(">4H",a,c,b,STRIP_RESTART) for a,b,c in triangles)
    count=4*len(triangles)-1
    total=len(stream)+len(indices)
    header=bytearray(template[:0xFC])
    extent=total+24
    fields={0x44:len(vertices),0x48:0,0x4C:len(stream),0x50:count,
            0x54:len(stream),0x58:len(indices),0x5C:1,0x60:total,0x64:24,
            0x68:0,0x6C:extent,0xB4:extent,0xCC:extent+4}
    for off,value in fields.items():
        struct.pack_into(">I",header,off,value)
    low=tuple(min(p[0][i] for p in vertices) for i in range(3))
    high=tuple(max(p[0][i] for p in vertices) for i in range(3))
    center=tuple((a+b)*0.5 for a,b in zip(low,high))
    radius=max(length(sub(p[0],center)) for p in vertices)
    struct.pack_into(">3f",header,0x90,*low)
    struct.pack_into(">3f",header,0xA0,*high)
    struct.pack_into(">6f",header,0xDC,*center,radius,radius,radius)
    node=u32(header,0x30)
    descriptor=struct.pack(">6I",0,0,count,1,0,len(vertices)-1)
    return bytes(header)+stream+indices+descriptor+struct.pack(">I",node)


def pmd_sections(raw):
    if raw[:4]!=b"PMD\x01":
        raise ValueError("Expected PMD sphere")
    p=u32(raw,8)
    while p+32<=len(raw):
        head_len=u32(raw,p+8)
        if head_len!=32:
            raise ValueError("Unknown PMD section header size")
        records,end=tables(raw,p,head_len)
        yield p,raw[p:p+4],records,end
        p=end
    if len(raw)-p>=16 or any(raw[p:]):
        raise ValueError("Unexpected PMD trailer")


def retarget_ptr(records,pivots,mesh_data):
    if len(records)!=12:
        raise ValueError("Expected 12 Phase 2 sphere nodes")
    out=[bytearray(r) for r in records]
    for i,key in enumerate(GROUPS,2):
        r=out[i]
        if len(r)!=0x11C:
            raise ValueError("Unknown PTR stride")
        parent=PARENTS[key]
        expected_parent=1 if parent is None else GROUPS.index(parent)+2
        if u32(r,0x2C)!=expected_parent:
            raise ValueError(f"Unexpected native parent for {key}")
        # These are rigid PME records (one node per mesh); the vertices are
        # already in that node's local coordinates. The three unit-matrix
        # blocks of the reference PTR are preserved, not recomputed as skin
        # inverse-bind matrices. Only the relative joint translation changes.
        point=pivots[key] if parent is None else sub(pivots[key],pivots[parent])
        struct.pack_into(">3f",r,0x3C,*scale(point,SCALE))
    # The head's painted eyes may sit elsewhere than Silent's. Match the
    # effect markers to the visible red vertices when they exist.
    vv=mesh_data["head"]["positions"]
    cc=mesh_data["head"]["swatches"]
    for node,sign in ((10,1),(11,-1)):
        red=[v for v,color in zip(vv,cc) if swatch(color)=="Red" and v[0]*sign>0]
        if red:
            mean=tuple(sum(r[i] for r in red)/len(red) for i in range(3))
            struct.pack_into(">3f",out[node],0x3C,*scale(sub(mean,pivots["head"]),SCALE))
    return [bytes(r) for r in out]


def build_pmd(template,meshes,pivots,mesh_data,line):
    result=bytearray(template[:u32(template,8)])
    for p,magic,records,end in pmd_sections(template):
        if magic==b"PTR\x01":
            result.extend(encode_table(template[p:p+32],retarget_ptr(records,pivots,mesh_data)))
        elif magic==b"PME\x01":
            if len(records)!=len(GROUPS):
                raise ValueError("Unexpected rigid skin record count")
            made=[mesh_record(r,*meshes[key],line) for r,key in zip(records,GROUPS)]
            result.extend(encode_table(template[p:p+32],made))
        else:
            result.extend(template[p:end])
    while len(result)%16:
        result.append(0)
    return bytes(result)


def channel_key(record):
    name=record[12:44].split(b"\0",1)[0].decode("ascii").lower()
    for key in GROUPS[1:]:
        suffix=f"_a_{key}_rotate"
        if suffix in name and name.endswith(("x","y","z")):
            return key,name[-1].upper()
    return None


def rebuild_motion(template,motions):
    """The supplied PMT graph has each existing joint and all 3 Euler axes."""
    outer=slots(template)
    # Slot 1 is the original unarticulated rolling *collision* sphere, not
    # the draw rig from 814. Keep its PCO/PCM data and pSphere1 node intact.
    p,n=outer[1]
    collision=dict((magic,records) for _,magic,records,_ in pmd_sections(template[p:p+n]))
    nodes=collision.get(b"PTR\x01",[])
    if (len(nodes)!=2 or nodes[1][12:44].split(b"\0",1)[0]!=b"pSphere1"
            or collision.get(b"PME\x01") or len(collision.get(b"PCO\x01",[]))!=1
            or len(collision.get(b"PCM\x01",[]))!=1):
        raise ValueError("Unknown Phase 2 rolling collision model")
    a,n=outer[0]
    packed=template[a:a+n]
    clips=slots(packed)
    c,m=clips[0]
    clip=packed[c:c+m]
    if clip[:4]!=b"PMT\x01":
        raise ValueError("Unexpected Phase 2 sphere motion")
    graph_pos=u32(clip,8)
    _,pcu=tables(clip,graph_pos,32)
    if clip[graph_pos:graph_pos+4]!=b"PCG\x01" or clip[pcu:pcu+4]!=b"PCU\x01":
        raise ValueError("Unexpected PMT graph")
    records,end=tables(clip,pcu,32)
    modified=[]
    channels=set()
    for rec in records:
        key=channel_key(rec)
        if key is None:
            modified.append(rec)
            continue
        part,axis=key
        channel=motions[part]
        values=channel["radians"]
        if len(values)!=16 or channel["axis"] not in "XYZ" or len(channel["axis"])!=1:
            raise ValueError(f"{part} must supply 16 native samples and a single axis")
        if not all(math.isfinite(x) and abs(x)<=math.tau for x in values):
            raise ValueError(f"Invalid motion samples for {part}")
        if abs(values[0])>1e-5:
            raise ValueError(f"{part} is not closed at first animation sample")
        if u32(rec,92)!=0x1010000 or u32(rec,88)!=4:
            # 0x58 is the encoding, 0x5c is the native flags.
            raise ValueError("Unsupported Phase 2 motion curve encoding")
        samples=values if channel["axis"]==axis else [0.0]*2
        if channel["axis"]==axis:
            channels.add(part)
        data=struct.pack(f">{len(samples)}h",*(round(r*2048) for r in samples))
        new=bytearray(rec[:96])
        struct.pack_into(">3I",new,76,len(samples),0,len(data))
        modified.append(bytes(new)+data)
    if channels != set(GROUPS[1:]):
        raise ValueError("Not all seven moving parts were found in the native PMT")
    updated=clip[:pcu]+encode_table(clip[pcu:pcu+32],modified)+clip[end:]
    return rewrite_slots(template,{0:rewrite_slots(packed,{0:updated},32)},64)


def build_sphere(model_path: Path,phase2_dir: Path) -> tuple[bytes,bytes]:
    model=json.loads(model_path.read_text(encoding="utf-8-sig"))
    if set(model["meshes"])!=set(GROUPS) or set(model["pivots"])!=set(GROUPS):
        raise ValueError("White Naga has eight expected rigid groups")
    pivots={key:vector(value) for key,value in model["pivots"].items()}
    if length(pivots["body"])>1e-5:
        raise ValueError("White Naga body pivot must be the sphere center")
    if "parents" in model:
        for key,parent in PARENTS.items():
            if model["parents"].get(key)!=parent:
                raise ValueError("The rigid group hierarchy disagrees with the guest")
    mesh_data=model["meshes"]
    meshes={key:prepare_mesh(mesh_data[key],pivots[key]) for key in GROUPS}
    template=rename_naga_sphere_textures(decompress_segs((phase2_dir/"814.bin").read_bytes()))
    motion=decompress_segs((phase2_dir/"813.bin").read_bytes())
    old=slots(template)
    source=[template[o:o+n] for o,n in old[:3]]
    textures=model.get("textures") or {}
    diffuse_path=(model_path.parent/textures["diffuse"]) if "diffuse" in textures else None
    normal_path=(model_path.parent/textures["normal"]) if "normal" in textures else None
    pmd=build_pmd(source[0],meshes,pivots,mesh_data,False)
    line=build_pmd(source[1],meshes,pivots,mesh_data,True)
    par=palette_par(source[2],diffuse_path=diffuse_path,normal_path=normal_path)
    packed=compress_segs(rewrite_slots(template,{0:pmd,1:line,2:par},128))
    result=rebuild_motion(motion,model["motions"])
    if len(packed)>0x400000 or len(result)>0x400000:
        raise ValueError("Sphere exceeds the D00 overlay stride")
    return result,packed


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--model",type=Path,required=True)
    parser.add_argument("--template",type=Path,default=Path("mods/naga-phase2"))
    parser.add_argument("--out",type=Path,required=True)
    args=parser.parse_args()
    motion,model=build_sphere(args.model,args.template)
    args.out.mkdir(parents=True,exist_ok=True)
    for name,value in (("813.bin",motion),("814.bin",model)):
        (args.out/name).write_bytes(value)
        print(f"{name}: {len(value)} bytes")


if __name__=="__main__":
    main()
