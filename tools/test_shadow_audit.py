"""Focused regression checks for the RSX D3D12 shadow pipeline fixes."""

from __future__ import annotations

import argparse
from pathlib import Path
import re
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parent.parent
BACKEND = ROOT / "ps3recomp-src" / "libs" / "video" / "rsx_d3d12_backend.c"
TEST_SRC = ROOT / "tools" / "tests" / "rsx_shadow_audit_test.c"


def extract_function(source: str, signature_prefix: str) -> str:
    start = source.index(signature_prefix)
    brace = source.index("{", start)
    depth = 0
    for idx in range(brace, len(source)):
        ch = source[idx]
        if ch == "{":
            depth += 1
        elif ch == "}":
            depth -= 1
            if depth == 0:
                return source[start : idx + 1]
    raise RuntimeError(f"Unclosed function for {signature_prefix}")


def verify_source_invariants(source: str) -> None:
    # 1. rsx_prepare_samplers must force POINT filter, aniso=1, bias=0 for raw depth units.
    samplers_fn = extract_function(source, "static int rsx_prepare_samplers(void)")
    assert "dr->tex_depth[u] >= 0" in samplers_fn, "rsx_prepare_samplers must detect raw depth textures"
    assert "D3D12_FILTER_MIN_MAG_MIP_POINT" in samplers_fn, "raw depth/shadow textures must use point filtering"
    assert "table[u].MipLODBias = 0.0f;" in samplers_fn, "raw depth/shadow textures must zero MipLODBias"

    # 2. render_frame_impl must call rsx_prepare_samplers AFTER populating dr->shadow / dr->tex_depth.
    render_fn = extract_function(source, "static void render_frame_impl(void)")
    shadow_pos = render_fn.index("rsx_fp_shadow_desc_from_texture(")
    prep_pos = render_fn.index("rsx_prepare_samplers()")
    assert prep_pos > shadow_pos, "rsx_prepare_samplers() must run after SRV/shadow pre-pass"
    assert "render_frame_abort(1)" in render_fn[prep_pos : prep_pos + 80], (
        "rsx_prepare_samplers() abort after Reset must close open command list"
    )

    # 3. Depth-only PSO must set nrt = 0 and rtfmt = DXGI_FORMAT_UNKNOWN for !cmask.
    pso_fn = extract_function(source, "static ID3D12PipelineState* vp_get_fp_pso(")
    assert re.search(r"if \(!cmask\)\s*\{[^}]*nrt = 0;[^}]*rtfmt = DXGI_FORMAT_UNKNOWN;", pso_fn, re.S), (
        "vp_get_fp_pso must build 0-RTV PSOs for depth-only shadow passes"
    )
    assert "rsx_shadow_depth_bias_clamp(" in pso_fn, "vp_get_fp_pso must use rsx_shadow_depth_bias_clamp"

    # 4. OMSetRenderTargets tracking must include readonly_depth and depth_only without wiping default_dsv.
    assert "cur_readonly_depth" in render_fn and "cur_depth_only" in render_fn, (
        "render_frame must track readonly_depth and depth_only in OM state"
    )
    assert "if (want_zeta < 0 && target_changed)" in render_fn, (
        "default_dsv clear must remain gated on target_changed"
    )


def run_native_fixture(source: str, compiler: str) -> None:
    clamp_fn = extract_function(source, "static float rsx_shadow_depth_bias_clamp(")
    with tempfile.TemporaryDirectory() as tmp:
        tmp_dir = Path(tmp)
        (tmp_dir / "shadow_bias_clamp.inc").write_text(clamp_fn + "\n", encoding="utf-8", newline="\n")
        exe = tmp_dir / "rsx_shadow_audit_test.exe"
        cmd = [
            compiler,
            "/nologo",
            "/O2",
            f"/I{tmp_dir}",
            str(TEST_SRC),
            f"/Fe:{exe}",
        ]
        subprocess.run(cmd, check=True)
        subprocess.run([str(exe)], check=True)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--compiler", default="clang-cl")
    args = parser.parse_args()

    source = BACKEND.read_text(encoding="utf-8", errors="replace")
    verify_source_invariants(source)
    run_native_fixture(source, args.compiler)
    print("PASS: shadow audit source invariants and native clamp tests succeeded")
    return 0


if __name__ == "__main__":
    sys.exit(main())
