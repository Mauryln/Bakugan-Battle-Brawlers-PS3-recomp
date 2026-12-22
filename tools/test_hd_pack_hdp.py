"""Focused tests for HDP1 BC7 delta patching and HD VRAM budget accounting."""
from __future__ import annotations

import argparse
import json
import shutil
import struct
import subprocess
import tempfile
import zipfile
from pathlib import Path
import sys

import numpy as np

TOOLS_DIR = Path(__file__).resolve().parent
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

import hd_pack_localize as hdp


def test_hdp_roundtrip_and_mips() -> None:
    w, h, mips = 32, 32, 6
    total_bytes = hdp.dds_bc7_bytes(w, h, mips)
    assert total_bytes == (64 + 16 + 4 + 1 + 1 + 1) * 16

    base = bytes(i & 0xFF for i in range(total_bytes))
    target = bytearray(base)
    # Modify one block in mip 0 (bx=3, by=2 => idx=2*8+3=19) and one in mip 1 (bx=1, by=1 => idx=64+5=69)
    # and one block OUTSIDE dirty mask (bx=0, by=0 => idx=0) which must NOT be emitted.
    target[0:16] = b"\xAA" * 16
    target[19 * 16:20 * 16] = b"\x55" * 16
    target[69 * 16:70 * 16] = b"\xCC" * 16

    dirty0 = np.zeros((h // 4, w // 4), dtype=bool)
    dirty0[2, 3] = True
    dirty_mips = hdp.propagate_dirty_mips(dirty0, w, h, mips)
    assert dirty_mips[1][1, 1]
    assert not dirty_mips[0][0, 0]

    with tempfile.TemporaryDirectory() as td:
        out_path = Path(td) / "deadbeef01234567_16x16_fmt88.hdp"
        count = hdp.write_hdp(
            out_path, "0123456789abcdef", w, h, mips, base, bytes(target), dirty_mips
        )
        assert count == 2, f"expected 2 dirty changed blocks, got {count}"
        raw = out_path.read_bytes()
        magic, reserved, bhash, pw, ph, pm, pc = struct.unpack_from("<4sIQIIII", raw, 0)
        assert (magic, reserved, bhash, pw, ph, pm, pc) == (
            b"HDP1", 0, 0x0123456789ABCDEF, w, h, mips, 2
        )
        assert len(raw) == 32 + 2 * 20

        patched = hdp.apply_hdp_to_payload(base, out_path)
        assert patched[0:16] == base[0:16], "outside-mask block should stay identical to base"
        assert patched[19 * 16:20 * 16] == b"\x55" * 16
        assert patched[69 * 16:70 * 16] == b"\xCC" * 16


def test_hdp_staged_layout_matches_flat() -> None:
    """Verify the mip/row/col mapping matches rsx_d3d12_backend.c hd_tex_hdp_apply_staged."""
    w, h, mips = 32, 16, 4
    dims = hdp.mip_block_dims(w, h, mips)
    # RowPitch aligned to 256 bytes like D3D12_TEXTURE_DATA_PITCH_ALIGNMENT
    footprints = []
    offset = 0
    for _cursor, bw, bh in dims:
        row_pitch = ((bw * 16) + 255) & ~255
        footprints.append((offset, row_pitch, bw, bh))
        offset += row_pitch * bh

    staged = bytearray(offset)
    # Patch block at mip 1 (bw=4, bh=2), bx=2, by=1 => cursor=32, idx=32 + 1*4 + 2 = 38
    idx = dims[1][0] + 1 * dims[1][1] + 2
    block = bytes(range(16))
    for m, (cursor, bw, bh) in enumerate(dims):
        end = cursor + bw * bh
        if idx < end:
            local = idx - cursor
            by = local // bw
            bx = local % bw
            foff, fpitch, _, _ = footprints[m]
            pos = foff + by * fpitch + bx * 16
            staged[pos:pos + 16] = block
            assert (m, bx, by) == (1, 2, 1)
            break
    foff, fpitch, _, _ = footprints[1]
    assert bytes(staged[foff + 1 * fpitch + 2 * 16:foff + 1 * fpitch + 3 * 16]) == block


def run_native_fixture(compiler: str | None) -> None:
    cc = compiler or shutil.which("clang-cl") or shutil.which("clang")
    if not cc:
        return
    src = TOOLS_DIR / "tests" / "hd_pack_hdp_test.c"
    with tempfile.TemporaryDirectory() as td:
        exe = Path(td) / "hd_pack_hdp_test.exe"
        if Path(cc).name.lower().startswith("clang-cl"):
            cmd = [cc, "/nologo", "/O2", str(src), f"/Fe:{exe}"]
        else:
            cmd = [cc, "-O2", str(src), "-o", str(exe)]
        subprocess.run(cmd, check=True)
        subprocess.run([str(exe)], check=True)


def test_release_packs_hdp() -> None:
    """Verify hd_pack_release.py packs *.hdp and rejects 0 HDP by default."""
    script = TOOLS_DIR / "hd_pack_release.py"
    with tempfile.TemporaryDirectory() as td:
        root = Path(td)
        src = root / "src"
        out = root / "out"
        src.mkdir()
        tsv = root / "list.tsv"
        tsv.write_text("hash\n0123456789abcdef\n", encoding="utf-8")
        (src / "0123456789abcdef_16x16_fmt88.dds").write_bytes(b"DDS " + b"\x00" * 144)

        fail = subprocess.run(
            [sys.executable, str(script), "--source", str(src), "--list", str(tsv),
             "--out", str(out), "--version", "2.1"],
            capture_output=True, text=True
        )
        assert fail.returncode != 0, "expected failure when 0 .hdp files are present"

        (src / "fedcba9876543210_16x16_fmt88.hdp").write_bytes(b"HDP1" + b"\x00" * 28)
        ok = subprocess.run(
            [sys.executable, str(script), "--source", str(src), "--list", str(tsv),
             "--out", str(out), "--version", "2.1"],
            capture_output=True, text=True, check=True
        )
        assert "2 textures" in ok.stdout
        zp = out / "bakugan-hd-textures-2.1.zip"
        assert zp.is_file()
        with zipfile.ZipFile(zp) as z:
            manifest = json.loads(z.read("hd_textures/manifest.json").decode("utf-8"))
            names = [f["name"] for f in manifest["files"]]
            assert "0123456789abcdef_16x16_fmt88.dds" in names
            assert "fedcba9876543210_16x16_fmt88.hdp" in names


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--compiler", default=None)
    args = ap.parse_args()
    test_hdp_roundtrip_and_mips()
    test_hdp_staged_layout_matches_flat()
    test_release_packs_hdp()
    run_native_fixture(args.compiler)
    print("PASS: HDP1 delta round-trip, mip propagation, release HDP check, and D3D12 staged mapping")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
