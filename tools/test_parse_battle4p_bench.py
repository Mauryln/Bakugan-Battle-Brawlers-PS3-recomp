#!/usr/bin/env python3
"""Unit tests for tools/parse_battle4p_bench.py using synthetic artifacts."""

import json
import struct
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))

import parse_battle4p_bench as bench  # noqa: E402

PERF_LINE = (
    "[PERF] 30.00 fps | draws 1750 verts 123k | dups 12/34 | vpc 56 hit (78k vtx) | "
    "tex 0.12s (3%, 45 calls) | vtx 0.34s (8%, 120k verts) | render_frame 0.50s (12%) | "
    "prepass 0.30s (7%) [srv 0.10s 2% | pso 0.05s 1% 200 calls 3 MISS 40KB hashed] | "
    "guest 20.00s (80%)\n"
)
DETAIL_LINE = ("[PERF detail] VS 0.010s | CB 0.020s | fence 0.030s | vertex flush 0.001s | "
               "vfetch 0.002s | def 0.000s | attr 0.004s\n")
FRAME_LINE = ("[FRAME] outer/s=15.6 due/s=30.0 pump/s=60 drain/s=60 | drain 0.100s of 2.00s | "
              "wait 0.050s | pres 0.300s (60) | pump 0.010s\n")
PACE_LINE = ("[AVSYNC][PACE] t=4.000s real_fps=29.90 est_pres_fps=29.90 fg_disp=0 "
             "mean_ms=33.44 max_ms=45.00 pres_ms=15.00 wait_ms=0.00 interp=0\n")
VCACHE_LINE = ("[PERF vcache] hits=10 evictions=2 | miss nokey=1 nogen=0 stale=3 | "
               "stores=8 emit0=0 | hitcheck=5 bad=0\n")
METRICS_LINE = ("[FRAME metrics] n=120 mean_ms=33.400 p50_ms=33.300 p95_ms=37.500 "
                "p99_ms=39.100 min_ms=31.000 max_ms=45.000\n")


def write_frames(path, intervals, start_ms=1_000_000.0):
    payload = bytearray(b"FTIME01\x00")  # el port escribe 8 bytes, con NUL
    end = start_ms
    for interval in intervals:
        end += interval
        payload += struct.pack("<dd", end, interval)
    Path(path).write_bytes(bytes(payload))


def test_percentile():
    values = [1.0, 2.0, 3.0, 4.0, 5.0]
    assert bench.percentile(values, 0.50) == 3.0
    assert bench.percentile(values, 0.0) == 1.0
    assert bench.percentile(values, 1.0) == 5.0
    assert bench.percentile([7.0], 0.99) == 7.0
    assert bench.percentile([], 0.5) is None


def test_frame_stats():
    intervals = [33.0] * 99 + [60.0]
    stats = bench.frame_stats([(i * 33.0, value) for i, value in enumerate(intervals)])
    assert stats["frames"] == 100
    assert stats["slow_frames"] == 1
    assert abs(stats["p50_ms"] - 33.0) < 0.001
    assert stats["max_ms"] == 60.0
    # 1% of 100 samples is a single sample: the slowest one.
    assert abs(stats["one_percent_low_ms"] - 60.0) < 0.001
    assert abs(stats["one_percent_low_fps"] - 1000.0 / 60.0) < 0.001


def test_parse_stderr():
    text = (
        PERF_LINE + PERF_LINE + DETAIL_LINE + FRAME_LINE + PACE_LINE + VCACHE_LINE
        + METRICS_LINE
        + "[VPVB] per-frame vertex buffer: 40 MB (160000 verts, x2 parity)\n"
        + "[VPVB] ALLOCATION FAILED -- no VP geometry will render\n"
        + "[AVSYNC][FG] t=1.2s frame=3 history_reset=1 reason=gap dt_ms=50.0 consecutive=2\n"
        + "[cellPad] PAD_REPLAY: 587 sample(s) from x (clock=flips)\n"
        + "[cellPad] PAD_REPLAY done: 587 sample(s) played, host pad takes over\n"
        + "[OUTPUT] native 1280x720, AA=smaa\n"
        + "[input] ruido de otro hilo que no debe romper nada\n"
        + "[PERF] linea rota sin campos\n"
    )
    breakdown, counters = bench.parse_stderr_text(text)
    assert breakdown["fps"]["mean"] == 30.0
    assert breakdown["draws"]["mean"] == 1750.0
    assert breakdown["verts_k"]["mean"] == 123.0
    assert breakdown["pso_miss"]["sum"] == 6
    assert breakdown["vs_s"]["mean"] == 0.01
    assert breakdown["cb_s"]["mean"] == 0.02
    assert breakdown["fence_s"]["mean"] == 0.03
    assert breakdown["vfetch_s"]["mean"] == 0.002
    assert breakdown["frame"]["drain_s"]["mean"] == 0.1
    assert breakdown["frame"]["pres_s"]["mean"] == 0.3
    assert breakdown["pace"]["wait_ms"]["mean"] == 0.0
    assert breakdown["pace"]["pres_ms"]["mean"] == 15.0
    assert breakdown["vcache"]["evictions"] == 2
    assert breakdown["frame_metrics"]["batches"] == 1
    assert breakdown["pso_miss"]["sum"] == 6
    assert counters["fg_history_resets"] == 1
    assert counters["vpvb_lines"] == 2
    assert counters["vpvb_failures"] == 1
    assert counters["replay_done"] == 1
    assert counters["replay_samples_loaded"] == 587
    assert counters["replay_samples_played"] == 587
    assert counters["output"] == {"width": 1280, "height": 720, "aa": "smaa", "fsr": False}
    # One PERF line is unparsable on purpose.
    assert counters["perf_unparsed"] == 1


def test_window_is_the_tail():
    """A slow menu at the start must not leak into the battle window."""
    intervals = [16.0] * 600 + [33.0] * 900
    with tempfile.TemporaryDirectory() as directory:
        run = Path(directory) / "run1"
        run.mkdir()
        write_frames(run / "frames.bin", intervals)
        padrec = Path(directory) / "battle4p.padrec"
        rows = ["# ps3recomp pad recording v1", "# t_ms flips mask lx ly rx ry"]
        for i in range(0, 40):
            rows.append(f"{i * 3333} {i * 100} 0 128 128 128 128")
        padrec.write_text("\n".join(rows) + "\n", encoding="ascii")
        (run / "boot.txt").write_text(
            "PS3_FPS_CAP=30\nPS3_FSR=off\nPS3_FRAME_GEN=off\n"
            f"PAD_REPLAY={padrec}\n", encoding="utf-8")
        (run / "stderr.log").write_text(PERF_LINE * 75 + FRAME_LINE + PACE_LINE,
                                        encoding="utf-8")
        (run / "stdout.log").write_text(
            "[cellPad] PAD_REPLAY: 40 sample(s) from x (clock=flips)\n"
            "[cellPad] PAD_REPLAY done: 40 sample(s) played\n", encoding="utf-8")
        data = bench.build_run(run, battle_seconds=20.0, guard_seconds=4.0)
        stats = data["frame_times"]
        # 1500 frames at 30 fps = 50 s; window = 20 s of the tail. The 16 ms
        # menu prefix shifts the alignment, so the count is ~20 s / 33 ms.
        assert 590 <= stats["frames"] <= 610, stats["frames"]
        assert abs(stats["p50_ms"] - 33.0) < 0.01, stats["p50_ms"]
        assert data["counters"]["replay_samples_loaded"] == 40
        assert not data["warnings"], data["warnings"]


def test_perf_window_excludes_menus():
    """The [PERF] breakdown must come from the battle window, not the menus."""
    def perf_block(draws, miss):
        return (f"[PERF] 30.00 fps | draws {draws} verts 1k | dups 0/0 | vpc 0 hit (0k vtx) | "
                f"tex 0.00s (0%, 0 calls) | vtx 0.00s (0%, 0k verts) | render_frame 0.00s (0%) | "
                f"prepass 0.00s (0%) [srv 0.00s 0% | pso 0.00s 0% 10 calls {miss} MISS 0KB hashed] | "
                f"guest 0.66s (99%)\n")

    with tempfile.TemporaryDirectory() as directory:
        run = Path(directory) / "run1"
        run.mkdir()
        write_frames(run / "frames.bin", [33.3] * 2000)
        padrec = Path(directory) / "battle4p.padrec"
        padrec.write_text("# ps3recomp pad recording v1\n0 0 0 128 128 128 128\n"
                          "30000 900 0 128 128 128 128\n", encoding="ascii")
        (run / "boot.txt").write_text(
            "PS3_FPS_CAP=30\nPS3_FSR=off\nPS3_FRAME_GEN=off\n"
            f"PAD_REPLAY={padrec}\n", encoding="utf-8")
        (run / "stderr.log").write_text(perf_block(10, 3) * 60 + perf_block(1000, 0) * 40,
                                        encoding="utf-8")
        (run / "stdout.log").write_text(
            "[cellPad] PAD_REPLAY done: 10 sample(s) played\n", encoding="utf-8")
        data = bench.build_run(run, battle_seconds=20.0, guard_seconds=4.0)
        assert data["coverage"]["perf_blocks_total"] == 100
        # Ventana = ultimos 20 s de 66.6 s: solo los bloques del combate.
        assert 25 <= data["coverage"]["perf_blocks_used"] <= 35, data["coverage"]
        assert data["breakdown"]["draws"]["mean"] == 1000.0, data["breakdown"]["draws"]
        assert data["breakdown"]["pso_miss"]["sum"] == 0
        assert not data["warnings"], data["warnings"]


def test_compact_vertex_traffic():
    """[PERF vertex] MiB/frame replaces the verts x 256 B estimate."""
    def block(vb, ib):
        return (f"[PERF] 30.00 fps | draws 1700 verts 400k | dups 0/0 | vpc 0 hit (0k vtx) | "
                f"tex 0.01s (1%, 10 calls) | vtx 0.01s (1%, 400k verts) | render_frame 0.08s (12%) | "
                f"prepass 0.06s (9%) [srv 0.01s 2% | pso 0.01s 1% 10 calls 0 MISS 0KB hashed] | "
                f"guest 0.58s (88%)\n"
                f"[PERF vertex] compact_vb={vb} ib={ib} bytes/frame\n")

    with tempfile.TemporaryDirectory() as directory:
        run = Path(directory) / "run1"
        run.mkdir()
        write_frames(run / "frames.bin", [33.3] * 2000)
        padrec = Path(directory) / "battle4p.padrec"
        padrec.write_text("# ps3recomp pad recording v1\n0 0 0 128 128 128 128\n"
                          "30000 900 0 128 128 128 128\n", encoding="ascii")
        (run / "boot.txt").write_text(
            "PS3_FPS_CAP=30\nPS3_FSR=off\nPS3_FRAME_GEN=off\n"
            f"PAD_REPLAY={padrec}\n", encoding="utf-8")
        menu = block(1024, 512) * 60
        battle = block(2 * 1024 * 1024, 1024 * 1024) * 40
        (run / "stderr.log").write_text(menu + battle, encoding="utf-8")
        (run / "stdout.log").write_text(
            "[cellPad] PAD_REPLAY done: 10 sample(s) played\n", encoding="utf-8")
        data = bench.build_run(run, battle_seconds=20.0, guard_seconds=4.0)
        breakdown = data["breakdown"]
        assert breakdown["vertex_source"] == "compact", breakdown.get("vertex_source")
        assert abs(breakdown["compact_vb_mib"]["mean"] - 2.0) < 1e-9
        assert abs(breakdown["ib_mib"]["mean"] - 1.0) < 1e-9
        assert abs(breakdown["vb_ib_mib"]["mean"] - 3.0) < 1e-9
        assert abs(breakdown["compact_vb_mib"]["max"] - 2.0) < 1e-9
        assert "legacy_vb_mib" not in breakdown
        bench.write_summary([data], Path(directory) / "out", 20.0, 4.0)
        summary_md = (Path(directory) / "out" / "summary.md").read_text(encoding="utf-8")
        assert "Fuente: `[PERF vertex]" in summary_md
        assert "compact_vb + ib (MiB/frame)" in summary_md
        assert "3.00 / 3.00" in summary_md


def test_summary_and_json():
    with tempfile.TemporaryDirectory() as directory:
        run = Path(directory) / "run1"
        run.mkdir()
        write_frames(run / "frames.bin", [33.3] * 1200)
        (run / "boot.txt").write_text(
            "PAD_REPLAY=C:\\\\tmp\\\\battle4p.padrec\nPS3_FPS_CAP=30\nPS3_FSR=off\n"
            "PS3_FRAME_GEN=off\nPS3_AA=smaa\n", encoding="utf-8")
        (run / "stderr.log").write_text(
            PERF_LINE * 60 + DETAIL_LINE + FRAME_LINE + PACE_LINE, encoding="utf-8")
        (run / "stdout.log").write_text(
            "[cellPad] PAD_REPLAY: 10 sample(s) from x (clock=flips)\n"
            "[cellPad] PAD_REPLAY done: 10 sample(s) played\n", encoding="utf-8")
        exit_code = bench.main(["--run", str(run), "--battle-seconds", "20",
                                "--guard-seconds", "4", "--out", str(Path(directory) / "out")])
        assert exit_code == 0
        summary_md = (Path(directory) / "out" / "summary.md").read_text(encoding="utf-8")
        summary_json = json.loads((Path(directory) / "out" / "summary.json").read_text(encoding="utf-8"))
        assert "## Frame times" in summary_md
        assert "1% low" in summary_md
        assert "MiB/frame" in summary_md
        assert summary_json["runs"][0]["frame_times"]["frames"] == 600
        assert summary_json["runs"][0]["counters"]["replay_done"] == 1


def test_guest_breakdown_and_timestamp_attribution():
    with tempfile.TemporaryDirectory() as directory:
        run = Path(directory) / "run1"
        run.mkdir()
        intervals = [33.3] * 120
        for index, duration in ((2, 84.0), (54, 60.0), (58, 66.0), (64, 48.0), (66, 55.0), (119, 66.0)):
            intervals[index] = duration
        write_frames(run / "frames.bin", intervals, start_ms=1_000_000.0004)
        samples, _ = bench.read_frame_times(run / "frames.bin")

        def block(first, last, value):
            end, dt = samples[first]
            return (f"[PERF guest] n=20 qpc_start_ms={end - dt:.3f} qpc_end_ms={samples[last][0]:.3f} "
                    f"ppu_exec={value} fifo_other=.045 tex_upload=.003 nv3089_blit=.008 "
                    "spu_wait=.123 spu_wait_main=.020 guest_sleep=.051")

        def spike(index, offset=0.0, dt=66.2, extra=""):
            return (f"[RSX stall] qpc_end_ms={samples[index][0] + offset:.3f} flip={index} phase=guest-spike "
                    f"dt_ms={dt} ppu_ms=25.5 fifo_other_ms=6.5 tex_ms=0.2 blit_ms=0.3 "
                    f"spu_wait_ms=26.0 spu_main_ms=6.3 sleep_ms=12.0{extra}")

        def wait(index, depth, ms, field="flip_id"):
            return (f"[RSX stall] qpc_end_ms={samples[index][0]:.3f} {field}={index} "
                    f"phase=present-wait ms={ms} arg={depth}")

        (run / "stderr.log").write_text("\n".join((
            block(0, 19, 9.9), block(40, 59, 8.8), block(60, 79, 0.41),
            block(100, 119, 7.7),
            spike(2), spike(54), spike(58), spike(58, dt=34.501, extra=" fifo_top_method=0x1F00 fifo_words=128"),
            spike(64), spike(66, offset=0.02),
            spike(119),
            wait(2, 1, 17.0), wait(54, 1, 21.0), wait(66, 2, 30.0),
            wait(67, 1, 12.0, field="flip"), wait(68, 2, "nan"), wait(119, 2, 55.0),
        )), encoding="utf-8")
        out = Path(directory) / "out"
        result = bench.build_run(run, battle_seconds=2.8, guard_seconds=0.1,
                                 capture_flip=54, capture_guard_seconds=0.08)
        assert result["breakdown"]["ppu_exec"] == {"mean": 0.41, "max": 0.41, "n": 1}
        assert result["breakdown"]["fifo_other"]["mean"] == .045
        assert result["coverage"]["guest_blocks_used"] == 1
        assert [entry["flip"] for entry in result["guest_spikes"]] == [58]
        assert result["guest_spikes"][0]["frame_ms"] == 66.0
        assert result["guest_spikes"][0]["spu_main_ms"] == 6.3
        assert result["guest_spikes"][0]["dt_ms"] == 34.501
        assert result["guest_spikes"][0]["fifo_top_method"] == 0x1F00
        assert result["guest_spikes"][0]["fifo_words"] == 128
        assert result["frame_times"]["slow_frames_coalesced"] is None
        assert result["frame_times"]["slow_frames_guest"] == 1
        assert result["frame_times"]["slow_frames_unattributed"] == 1
        assert [(row["flip_id"], row["in_flight"], row["ms"]) for row in result["present_waits"]] == [
            (66, 2, 30.0), (None, 1, 12.0),
        ]
        out.mkdir()
        bench.write_summary([result], out, battle_seconds=2.8, guard_seconds=0.1)
        report = (out / "summary.md").read_text(encoding="utf-8")
        assert "ppu_exec" in report and "tex_upload" in report
        assert "1 de 2 cuadros > 50 ms atribuidos al guest (50.0 %)" in report
        assert "0x1F00 | 128" in report
        assert "| run1 | 2 | 0 | 1 | 1 | 30.000 | 66 |" in report


def test_coalesced_flip_attribution():
    with tempfile.TemporaryDirectory() as directory:
        run = Path(directory) / "run1"
        run.mkdir()
        intervals = [33.3] * 120
        for index, duration in ((50, 70.0), (51, 65.0), (52, 72.0), (53, 75.0), (54, 50.0)):
            intervals[index] = duration
        write_frames(run / "frames.bin", intervals, start_ms=1_000_000.0004)
        samples, _ = bench.read_frame_times(run / "frames.bin")

        def coalesced(index, count, offset=0.0):
            return (f"[AVSYNC][FLIP] qpc_end_ms={samples[index][0] + offset:.3f} "
                    f"flip={index} coalesced={count}")

        def guest(index):
            return (f"[RSX stall] qpc_end_ms={samples[index][0]:.3f} flip={index} phase=guest-spike "
                    "dt_ms=41.7 ppu_ms=15.6 fifo_other_ms=7.4 tex_ms=0.0 spu_wait_ms=0.0 sleep_ms=25.5")

        (run / "stderr.log").write_text("\n".join((
            PACE_LINE.replace("t=4.000s", "t=1.000s").rstrip(),
            PACE_LINE.replace("t=4.000s", "t=2.000s").rstrip() + " deferred=6 coalesced=5 delayed=3",
            PACE_LINE.replace("t=4.000s", "t=3.000s").rstrip() + " deferred=0 coalesced=0 delayed=0",
            coalesced(50, 2), coalesced(50, 2), coalesced(52, 1),
            coalesced(53, 1, offset=0.02), coalesced(54, 1), coalesced(55, 1),
            guest(51), guest(52),
        )), encoding="utf-8")
        result = bench.build_run(run, battle_seconds=0.0, guard_seconds=0.0)
        stats = result["frame_times"]
        assert stats["slow_frames"] == 4
        assert stats["slow_frames_coalesced"] == 2
        assert stats["slow_frames_guest"] == 1
        assert stats["slow_frames_both"] == 1
        assert stats["slow_frames_unattributed"] == 1
        assert [row["flip"] for row in result["coalesced_flips"]] == [50, 52]
        assert result["coalesced_flips"][0]["coalesced"] == 2
        assert result["breakdown"]["pace"]["deferred"] == {"mean": 3.0, "max": 6.0, "n": 2}
        assert result["breakdown"]["pace"]["coalesced"]["max"] == 5.0
        assert result["breakdown"]["pace"]["delayed"] == {"mean": 1.5, "max": 3.0, "n": 2}
        out = Path(directory) / "out"
        bench.write_summary([result], out, battle_seconds=0.0, guard_seconds=0.0)
        report = (out / "summary.md").read_text(encoding="utf-8")
        assert "2 con coalesced > 0 (1 tambien con traza del guest)" in report
        assert "1 con traza del guest solamente y 1 sin atribuir" in report
        assert "delayed (flips con espera de slot > 16,7 ms por bloque)" in report
        summary = json.loads((out / "summary.json").read_text(encoding="utf-8"))
        assert summary["runs"][0]["frame_times"]["slow_frames_coalesced"] == 2

        # A block total cannot assign a coalesced flip to a specific frame.
        for block_count, expected in ((4, None), (0, 0)):
            (run / "stderr.log").write_text(
                PACE_LINE.rstrip() + f" deferred=6 coalesced={block_count}", encoding="utf-8")
            result = bench.build_run(run, battle_seconds=0.0, guard_seconds=0.0)
            assert result["frame_times"]["slow_frames_coalesced"] == expected
            assert result["breakdown"]["pace"]["delayed"] is None


def test_missing_frames_is_reported():
    with tempfile.TemporaryDirectory() as directory:
        run = Path(directory) / "run1"
        run.mkdir()
        (run / "stderr.log").write_text(PERF_LINE, encoding="utf-8")
        (run / "boot.txt").write_text("PS3_FPS_CAP=30\n", encoding="utf-8")
        exit_code = bench.main(["--run", str(run), "--out", str(Path(directory) / "out")])
        assert exit_code == 2
        summary_md = (Path(directory) / "out" / "summary.md").read_text(encoding="utf-8")
        assert "frames.bin" in summary_md


def test_bad_magic():
    with tempfile.TemporaryDirectory() as directory:
        path = Path(directory) / "frames.bin"
        path.write_bytes(b"NOTAFILE" + b"\0" * 16)
        try:
            bench.read_frame_times(path)
        except ValueError as error:
            assert "FTIME01" in str(error)
        else:
            raise AssertionError("read_frame_times accepted a bad header")


def test_header_variants():
    """The port writes "FTIME01\\0"; a bare "FTIME01" must parse the same."""
    with tempfile.TemporaryDirectory() as directory:
        path = Path(directory) / "frames.bin"
        write_frames(path, [33.0, 33.0])
        with_nul, count = bench.read_frame_times(path)
        path.write_bytes(path.read_bytes()[:7] + path.read_bytes()[8:])
        without_nul, count2 = bench.read_frame_times(path)
        assert count == count2 == 2
        assert with_nul == without_nul, (with_nul, without_nul)


def main():
    tests = [value for name, value in sorted(globals().items()) if name.startswith("test_")]
    failures = 0
    for test in tests:
        try:
            test()
        except AssertionError as error:
            failures += 1
            print(f"FAIL {test.__name__}: {error}")
        else:
            print(f"PASS {test.__name__}")
    print(f"{len(tests) - failures}/{len(tests)} parser tests passed")
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())
