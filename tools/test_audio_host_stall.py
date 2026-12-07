"""Check cellAudio host-stall audio sync guard without a game or audio device."""
import argparse
from pathlib import Path
import re
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--compiler", default="clang-cl")
    compiler = parser.parse_args().compiler
    root = Path(__file__).resolve().parent.parent
    src = (root / "ps3recomp-src/libs/audio/cellAudio.c").read_text(encoding="utf-8")

    m = re.search(
        r"static volatile LONG\s+s_host_stall_depth\s*=.*?^static int audio_host_stall_holding\([^\n]*\n\{.*?^\}",
        src,
        re.M | re.S,
    )
    if not m:
        raise RuntimeError("Failed to extract cellAudio host-stall guard from cellAudio.c")

    with tempfile.TemporaryDirectory(prefix="bakugan-audio-stall-") as directory:
        work = Path(directory)
        (work / "audio_host_stall.inc").write_text(m[0] + "\n", encoding="utf-8")
        subprocess.run(
            [
                compiler,
                "/nologo",
                "/O2",
                "/I" + str(work),
                str(root / "tools/tests/audio_host_stall_test.c"),
                "/Fe" + str(work / "test.exe"),
            ],
            cwd=work,
            check=True,
        )
        subprocess.run([str(work / "test.exe")], check=True)


if __name__ == "__main__":
    main()
