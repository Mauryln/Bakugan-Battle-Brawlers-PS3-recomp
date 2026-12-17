"""Test the D3D12 display-copy and texture selection paths without booting the game."""
import argparse
from pathlib import Path
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--compiler", default="clang-cl")
    compiler = parser.parse_args().compiler
    root = Path(__file__).resolve().parent.parent
    backend = root / "ps3recomp-src/libs/video/rsx_d3d12_backend.c"
    source = backend.read_text(encoding="utf-8")
    tile = source.index("void rsx_d3d12_backend_display_tile(")
    tile_end = source.index("\n}", tile) + 2
    bind = source.index("dr->tex_rt[_u] = -1;", source.index("/* Fill this draw"))
    bind_end = source.index("u32 _bf =", bind)
    with tempfile.TemporaryDirectory(prefix="bakugan-rsx-source-") as directory:
        work = Path(directory)
        (work / "display_tile.inc").write_text(source[tile:tile_end], encoding="utf-8")
        (work / "texture_source.inc").write_text(source[bind:bind_end], encoding="utf-8")
        fixture = root / "tools/tests/rsx_texture_source_test.cpp"
        args = [compiler, "/nologo", "/std:c++20", "/O2", "/D_CRT_SECURE_NO_WARNINGS",
                "/I" + str(work), str(fixture), "/Fetest.exe"]
        subprocess.run(args, cwd=work, check=True)
        subprocess.run([str(work / "test.exe")], cwd=work, check=True)


if __name__ == "__main__":
    main()
