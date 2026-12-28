#!/usr/bin/env python3
"""Offline verification for White Naga Phase 2 DS-style energy orb + spiraling beam VFX."""
from __future__ import annotations

import argparse
from pathlib import Path

from build_naga_assets import compress_segs, decompress_segs
from white_naga_cinematics import channels, decode, read_slots
from white_naga_codec import pmd_sections, slots, u32
from white_naga_vfx import (
    EFFECT00_NODE,
    EFFECT01_NODE,
    VFX_TEX_NAME,
    apply_naga_attack_vfx_u1,
    inject_naga_attack_vfx,
)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--base", type=Path, default=Path("mods/naga-phase2"))
    args = parser.parse_args()

    p2_raw = decompress_segs((args.base / "814.bin").read_bytes())
    u2_raw = decompress_segs((args.base / "816.bin").read_bytes())
    u1_raw = decompress_segs((args.base / "815.bin").read_bytes())

    u2_vfx = inject_naga_attack_vfx(u2_raw, p2_raw)
    assert len(compress_segs(u2_vfx)) < 0x400000, "816.bin with VFX exceeds 4 MiB overlay limit"

    sl = slots(u2_vfx)
    # Slot 7 (Naga_U_line) must be byte-identical (no outline on VFX)
    old_sl = slots(u2_raw)
    assert u2_vfx[sl[7][0] : sl[7][0] + sl[7][1]] == u2_raw[old_sl[7][0] : old_sl[7][0] + old_sl[7][1]]

    # Slot 6 (Naga_U_Mesh): 4 PMEs (2 original + orb + beam), 6 PMAs, 6 PTEs
    pmd = u2_vfx[sl[6][0] : sl[6][0] + sl[6][1]]
    secs = {m: r for _, m, r, _ in pmd_sections(pmd)}
    assert len(secs[b"PME\x01"]) == 4
    assert len(secs[b"PMA\x01"]) == 6
    assert len(secs[b"PTE\x01"]) == 6
    assert u32(secs[b"PME\x01"][2], 0x30) == EFFECT00_NODE
    assert u32(secs[b"PME\x01"][3], 0x30) == EFFECT01_NODE

    # Slot 8 (PAR): 6 textures including 66_Naga_VFX_FI.gtf
    par = u2_vfx[sl[8][0] : sl[8][0] + sl[8][1]]
    assert par[:4] == b"PAR\x02" and u32(par, 8) == 6
    assert VFX_TEX_NAME.encode("ascii") in par

    # U_1 (815.bin): orb peaks during charge (1.5..2.4s), beam peaks during fire (2.8..3.6s),
    # and both are hidden (<= 0.001) in non-attack slots (0, 1, 10, 11, 12)
    u1_vfx = apply_naga_attack_vfx_u1(u1_raw, u2_vfx)
    assert len(compress_segs(u1_vfx)) < 0x400000
    base, table = read_slots(u1_vfx)

    # Check attack slot 6
    c6 = u1_vfx[base + table[6][0] : base + table[6][0] + table[6][1]]
    _, r6 = channels(c6)
    orb_s = decode(c6, r6["effect00_scaleX"])
    beam_sz = decode(c6, r6["effect01_scaleZ"])
    assert orb_s.at(0.5) < 0.01 and orb_s.at(2.0) > 1.0 and orb_s.at(3.2) < 0.01
    assert beam_sz.at(1.8) < 0.01 and beam_sz.at(3.2) > 1.0

    # Check non-attack slots hide both VFX
    for s in (0, 1, 10, 11, 12):
        cs = u1_vfx[base + table[s][0] : base + table[s][0] + table[s][1]]
        _, rs = channels(cs)
        assert max(decode(cs, rs["effect00_scaleX"]).values) <= 0.001
        assert max(decode(cs, rs["effect01_scaleX"]).values) <= 0.001

    print(
        f"PASS: White Naga Phase 2 VFX verified "
        f"(816 SEGS={len(compress_segs(u2_vfx))} B, 815 SEGS={len(compress_segs(u1_vfx))} B, "
        f"orb_peak={max(orb_s.values):.2f}, beam_peak={max(beam_sz.values):.2f})"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
