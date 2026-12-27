"""Offline checks for the White Naga native sphere encoder.

Uses the supplied local Phase 2 format template and exported articulated mesh.
This deliberately does not launch the title or require the proprietary dump.
"""
from __future__ import annotations

import argparse
import json
import math
import struct
from pathlib import Path

from build_naga_assets import decompress_segs
from white_naga_codec import GROUPS, PARENTS, SCALE, SWATCHES, build_sphere


def words(buf, offset, count):
    return struct.unpack_from(f">{count}I",buf,offset)


def get_slots(buf):
    count,=words(buf,0,1)
    assert count in (2,12,24)
    out=[]
    for i in range(count//2):
        p,n=words(buf,4+i*8,2)
        assert p+n<=len(buf)
        out.append(buf[p:p+n])
    return out


def chunks(buf,start):
    header,extent,n=words(buf,start+8,3)
    assert header==32
    off=words(buf,start+32,n)
    lens=words(buf,start+32+4*n,n)
    base=start+32+8*n
    assert base+extent<=len(buf)
    cursor=0
    records=[]
    for offset,size in zip(off,lens):
        assert offset==cursor
        cursor+=size
        records.append(buf[base+offset:base+cursor])
    assert cursor==extent
    return records,base+extent


def equal(a,b,epsilon):
    return all(abs(x-y)<=epsilon for x,y in zip(a,b))


def inspect_pmd(pmd,exported,line):
    assert pmd[:4]==b"PMD\x01"
    at=16
    assert pmd[at:at+4]==b"PTR\x01"
    nodes,at=chunks(pmd,at)
    assert len(nodes)==12
    pivots=exported["pivots"]
    meshes=exported["meshes"]
    for i,part in enumerate(GROUPS,2):
        node=nodes[i]
        parent=PARENTS[part]
        origin=pivots[parent] if parent is not None else (0,0,0)
        target=tuple((x-y)*SCALE for x,y in zip(pivots[part],origin))
        loc=struct.unpack_from(">3f",node,0x3c)
        assert equal(loc,target,1e-6),part
    assert pmd[at:at+4]==b"PME\x01"
    records,at=chunks(pmd,at)
    assert len(records)==len(GROUPS)
    counts={}
    for i,(part,record) in enumerate(zip(GROUPS,records),2):
        header,=words(record,4,1)
        assert header==252
        node,=words(record,0x30,1)
        assert node==i
        fmt,n,vpos,vsize,ni,ipos,isize,npr,prpos,prsize=words(record,0x40,10)
        assert fmt==(1 if line else 0x207)
        stride=16 if line else 40
        assert vsize==n*stride and vpos==0 and ipos==vsize
        assert ni%4==3 and isize==(ni+1)*2
        assert npr==1 and prpos==vsize+isize and prsize==24
        assert len(record)==header+prpos+prsize+4
        assert words(record,header+prpos,7)==(0,0,ni,1,0,n-1,node)
        vertices=[]
        for j in range(n):
            x,y,z,w=struct.unpack_from(">4f",record,header+j*stride)
            p=(x,y,z)
            assert math.isfinite(x+y+z) and w==1.0
            vertices.append(p)
            if not line:
                nx,ny,nz,dz=struct.unpack_from(">4h",record,header+j*stride+16)
                assert nz==dz and abs(math.sqrt(nx*nx+ny*ny+nz*nz)-32767)<2
                u,v=struct.unpack_from(">2f",record,header+j*stride+24)
                if meshes[part].get("uvs") is not None:
                    assert 0.0<=u<=1.0 and 0.0<=v<=1.0
                else:
                    assert 0<u<1 and v==0.5
        source={tuple(round((x-y)*SCALE,4) for x,y in zip(p,pivots[part]))
                for p in meshes[part]["positions"]}
        # The stored rigid vertices correspond to actual model coordinates.
        for p in vertices:
            assert tuple(round(x,4) for x in p) in source or any(equal(p,q,0.0002) for q in source)
        for j in range((ni+1)//4):
            a,b,c,restart=struct.unpack_from(">4H",record,header+ipos+8*j)
            assert restart==0x7fff and max(a,b,c)<n and len({a,b,c})==3
            if not line and meshes[part].get("uvs") is None:
                uv=[struct.unpack_from(">2f",record,header+k*stride+24) for k in (a,b,c)]
                assert uv[0]==uv[1]==uv[2]
        counts[part]=(n,(ni+1)//4)
    # The remaining section headers must remain structurally complete.
    while at+32<=len(pmd):
        _,at=chunks(pmd,at)
    assert len(pmd)-at<16 and not any(pmd[at:])
    return counts


def inspect_pmt(raw,exported):
    clip=get_slots(get_slots(raw)[0])[0]
    assert clip[:4]==b"PMT\x01"
    graph,=words(clip,8,1)
    assert clip[graph:graph+4]==b"PCG\x01"
    _,then=chunks(clip,graph)
    assert clip[then:then+4]==b"PCU\x01"
    channels,extent=chunks(clip,then)
    assert extent==len(clip)
    found=set()
    for record in channels:
        name=record[12:44].split(b"\x00",1)[0].decode("ascii").lower()
        for part in GROUPS[1:]:
            if f"_a_{part}_rotate" not in name:
                continue
            n,_,size,encoding=words(record,76,4)
            assert encoding==4 and size==2*n and len(record)==96+size
            data=struct.unpack_from(f">{n}h",record,96)
            if name.endswith(exported["motions"][part]["axis"].lower()):
                expected=exported["motions"][part]["radians"]
                assert tuple(data)==tuple(round(x*2048) for x in expected)
                assert data[0]==0
                found.add(part)
            else:
                assert n==2 and not any(data),name
    assert found==set(GROUPS[1:])


def inspect_rigs(motion,appearance,template):
    # 813 slot 1 contains rolling collision, never the draw skeleton. A
    # successful pop-out must leave the original rolling collision intact.
    collider=get_slots(motion)[1]
    native=get_slots(decompress_segs((template/"813.bin").read_bytes()))[1]
    assert collider==native
    assert collider[:4]==b"PMD\x01"
    records,at=chunks(collider,16)
    assert len(records)==2
    assert [r[12:44].split(b"\0",1)[0] for r in records]==[b"",b"pSphere1"]
    collision_sections={}
    while at+32<=len(collider):
        kind=collider[at:at+4]
        parts,at=chunks(collider,at)
        collision_sections[kind]=parts
    assert not collision_sections[b"PME\x01"]
    assert len(collision_sections[b"PCO\x01"])==len(collision_sections[b"PCM\x01"])==1
    assert not any(collider[at:])

    # 814 contains both draw skeletons. Verify they match each other and
    # that retargeting preserved their native parent links, rotations,
    # scale and rigid-local transform blocks. The final 4x4 matrix of each
    # rigid PTR record in the custom template is identity, even with
    # nonzero parent-relative translations; it is not a skin inverse bind.
    main,line=appearance[:2]
    main_ptr,_=chunks(main,16)
    line_ptr,_=chunks(line,16)
    assert len(main_ptr)==len(line_ptr)==12
    native_appearance=get_slots(decompress_segs((template/"814.bin").read_bytes()))
    native_main,_=chunks(native_appearance[0],16)
    native_line,_=chunks(native_appearance[1],16)
    ident=tuple(float(i%5==0) for i in range(16))
    basis=tuple(float(i%4==0) for i in range(9))
    for i,(node,line_node,before_main,before_line) in enumerate(zip(main_ptr,line_ptr,native_main,native_line)):
        # Only translations (and their unchanged homogeneous component)
        # are permitted to differ between generated and template nodes.
        assert node[:0x3c]==before_main[:0x3c]
        assert node[0x48:]==before_main[0x48:]
        assert line_node[:0x3c]==before_line[:0x3c]
        assert line_node[0x48:]==before_line[0x48:]
        # The native line and main nodes differ only in the 0x68 control
        # value (including the original infinity flags). Skip that field
        # while comparing their complete pose and all matrix bytes.
        assert node[:0x68]==line_node[:0x68] and node[0x6c:]==line_node[0x6c:]
        if 2<=i<10:
            assert struct.unpack_from(">9f",node,0x78)==basis
            assert struct.unpack_from(">9f",node,0xA8)==basis
            assert struct.unpack_from(">16f",node,0xCC)==ident
            key=GROUPS[i-2]
            parent=PARENTS[key]
            parent_index=1 if parent is None else GROUPS.index(parent)+2
            assert words(node,0x2c,1)==(parent_index,)


def inspect_par(par, has_baked_textures=False):
    assert par[:4]==b"PAR\x02"
    assert b"00_Dragonoid" not in par
    assert b"66_Naga_P_FI.gtf\x00" in par and b"66_Naga_P_n_FI.gtf\x00" in par
    gtf,=words(par,0x10,1)
    rel,size=words(par,gtf+0x10,2)
    w,h=struct.unpack_from(">HH",par,gtf+0x20)
    assert (w,h)==(1024,1024) and par[gtf+0x18]==0x86
    if has_baked_textures:
        # Verify baked DXT1 diffuse + DXT5nm normal have non-trivial encoded payloads
        assert size > 0 and gtf + rel + size <= len(par)
        diff_slice = par[gtf + rel : gtf + rel + size]
        assert len(set(diff_slice[::64])) > 32
        gtf_n,=words(par,0x14,1)
        rel_n,size_n=words(par,gtf_n+0x10,2)
        assert size_n > 0 and gtf_n + rel_n + size_n <= len(par)
        norm_slice = par[gtf_n + rel_n : gtf_n + rel_n + size_n]
        assert len(set(norm_slice[::64])) > 16
        return
    for i,(key,rgb) in enumerate(SWATCHES.items()):
        u=(i+0.5)/len(SWATCHES)
        block=int(u*w)//4
        p=gtf+rel+8*block
        assert gtf+rel<=p<gtf+rel+size
        c0,c1,index=struct.unpack_from("<HHI",par,p)
        r,g,b=rgb
        expected=(round(r*31/255)<<11)|(round(g*63/255)<<5)|round(b*31/255)
        assert (c0,c1,index)==(expected,expected,0),key


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--model",required=True,type=Path)
    parser.add_argument("--template",type=Path,default=Path("mods/naga-phase2"))
    args=parser.parse_args()
    exported=json.loads(args.model.read_text(encoding="utf-8-sig"))
    motion,appearance=build_sphere(args.model,args.template)
    inspect_pmt(motion,exported)
    meshes=get_slots(decompress_segs(appearance))
    native_meshes=get_slots(decompress_segs((args.template/"814.bin").read_bytes()))
    native_pmd=native_meshes[0]
    nat=16
    while nat+32<=len(native_pmd):
        kind=native_pmd[nat:nat+4]
        recs,nat=chunks(native_pmd,nat)
        if kind==b"PME\x01":
            r0=recs[0]
            hdr,=words(r0,4,1)
            nd0,=words(r0,0x30,1)
            _,nv0,_,_,ni0,_,_,npr0,prp0,prs0=words(r0,0x40,10)
            assert npr0==1 and prs0==24 and len(r0)==hdr+prp0+prs0+4
            assert words(r0,hdr+prp0,7)==(0,0,ni0,1,0,nv0-1,nd0)
            break
    else:
        raise AssertionError("Template 814.bin lacks PME section")
    inspect_rigs(motion,meshes,args.template)
    counts=inspect_pmd(meshes[0],exported,False)
    assert inspect_pmd(meshes[1],exported,True)==counts
    inspect_par(meshes[2], has_baked_textures=bool(exported.get("textures")))
    print("Native PMD/PMT/PAR verified. Vertices and triangles by rigid part:",counts)
    print("SEGS bytes:",len(appearance),"; motion bytes:",len(motion))


if __name__=="__main__":
    main()
