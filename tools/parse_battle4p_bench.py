#!/usr/bin/env python3
"""Summarise a battle4p AutoPad benchmark run.

Reads what the port already writes during a run and produces summary.md and
summary.json:

  frames.bin   FRAME_TIMES binary: "FTIME01" plus records of two little-endian
               doubles (QPC end in ms, interval in ms). The port writes the
               header with fwrite(..., 1, 8, ...), so it carries a trailing NUL.
               Only complete batches of 120 samples reach the file.
  stderr.log   [PERF], [PERF detail], [PERF vertex], [PERF submit],
               [PERF vcache], [PERF guest], [RSX stall], [FRAME],
               [FRAME metrics], [AVSYNC][PACE], [AVSYNC][FLIP], [VPVB].
  stdout.log   [cellPad] PAD_REPLAY load/done lines.
  boot.txt     BAKUGAN_BOOT_REPORT key=value dump of the environment.

The analysed window is the last `--battle-seconds` of complete frames, minus
`--guard-seconds` so the replay-finalising frames stay out. No markers are
needed: a battle4p recording ends inside the battle.

Windowed series:
  * frame times      exact, by sample position.
  * [PERF] blocks    one block per 20 presented frames, mapped by position.
  * [PERF guest]     20-present blocks windowed by QPC.
  * guest-spike and coalesced flips match the frame end in frames.bin by QPC.
  * present-wait spans use QPC for windowing and carry the flip ID when logged.
  * [AVSYNC][PACE]   one line per second, mapped by its t= field.
  * [FRAME]          has no timestamp, so it is reported for the whole run and
                     labelled as such.
"""

import argparse
import array
from bisect import bisect_left
import datetime
import json
import math
import re
import sys
from pathlib import Path

FTIME_MAGIC = b"FTIME01"
FRAME_RECORD = 16
PERF_BLOCK_FRAMES = 20
METRICS_BLOCK_FRAMES = 120


def read_frame_times(path):
    """Return ([(end_ms, interval_ms)], record_count) from a FRAME_TIMES file."""
    data = Path(path).read_bytes()
    if not data.startswith(FTIME_MAGIC):
        raise ValueError(f"{path}: missing FTIME01 header")
    # El port escribe "FTIME01" con fwrite(..., 1, 8, ...): el byte 7 es NUL.
    # Se elige el desplazamiento que deja un numero entero de registros.
    offset = None
    for candidate in (8, 7):
        if (len(data) - candidate) % FRAME_RECORD == 0:
            offset = candidate
            break
    if offset is None:
        raise ValueError(f"{path}: truncated frame record")
    body = data[offset:]
    count = len(body) // FRAME_RECORD
    samples = array.array("d")
    samples.frombytes(body[: count * FRAME_RECORD])
    if sys.byteorder != "little":
        samples.byteswap()
    return [(samples[i], samples[i + 1]) for i in range(0, len(samples), 2)], count


def percentile(sorted_values, q):
    if not sorted_values:
        return None
    if len(sorted_values) == 1:
        return sorted_values[0]
    position = (len(sorted_values) - 1) * q
    low = int(math.floor(position))
    high = min(low + 1, len(sorted_values) - 1)
    return sorted_values[low] + (sorted_values[high] - sorted_values[low]) * (position - low)


def frame_stats(window, slow_ms=50.0):
    intervals = sorted(interval for _, interval in window)
    if not intervals:
        return None
    mean = sum(intervals) / len(intervals)
    worst = max(1, int(math.ceil(len(intervals) * 0.01)))
    one_percent_low_ms = sum(intervals[-worst:]) / worst
    return {
        "frames": len(intervals),
        "mean_ms": mean,
        "min_ms": intervals[0],
        "p50_ms": percentile(intervals, 0.50),
        "p90_ms": percentile(intervals, 0.90),
        "p95_ms": percentile(intervals, 0.95),
        "p99_ms": percentile(intervals, 0.99),
        "max_ms": intervals[-1],
        "mean_fps": 1000.0 / mean,
        "p50_fps": 1000.0 / percentile(intervals, 0.50),
        "p99_fps": 1000.0 / percentile(intervals, 0.99),
        "min_fps": 1000.0 / intervals[-1],
        "one_percent_low_ms": one_percent_low_ms,
        "one_percent_low_fps": 1000.0 / one_percent_low_ms,
        "slow_frames": sum(1 for value in intervals if value > slow_ms),
        "slow_threshold_ms": slow_ms,
    }


PERF_RE = re.compile(
    r"""\[PERF\]\s+(?P<fps>[\d.]+)\s+fps\s*\|\s*draws\s+(?P<draws>[\d.]+)
    \s+verts\s+(?P<verts_k>[\d.]+)k\s*\|\s*dups\s+(?P<dup_hits>\d+)/(?P<dup_total>\d+)
    \s*\|\s*vpc\s+(?P<vpc_hits>\d+)\s+hit\s+\((?P<vpc_kvtx>\d+)k\s+vtx\)
    \s*\|\s*tex\s+(?P<tex_s>[\d.]+)s\s+\((?P<tex_pct>[\d.]+)%,\s+(?P<tex_calls>\d+)\s+calls\)
    \s*\|\s*vtx\s+(?P<vtx_s>[\d.]+)s\s+\((?P<vtx_pct>[\d.]+)%,\s+(?P<vtx_kverts>[\d.]+)k\s+verts\)
    \s*\|\s*render_frame\s+(?P<rf_s>[\d.]+)s\s+\((?P<rf_pct>[\d.]+)%\)
    \s*\|\s*prepass\s+(?P<pre_s>[\d.]+)s\s+\((?P<pre_pct>[\d.]+)%\)
    \s*\[srv\s+(?P<srv_s>[\d.]+)s\s+(?P<srv_pct>[\d.]+)%
    \s*\|\s*pso\s+(?P<pso_s>[\d.]+)s\s+(?P<pso_pct>[\d.]+)%
    \s+(?P<pso_calls>\d+)\s+calls\s+(?P<pso_miss>\d+)\s+MISS\s+(?P<pso_kb>\d+)KB\s+hashed\]
    \s*\|\s*guest\s+(?P<guest_s>[\d.]+)s\s+\((?P<guest_pct>[\d.]+)%\)""",
    re.X,
)

DETAIL_RE = re.compile(
    r"""\[PERF\s+detail\]\s+VS\s+(?P<vs_s>[\d.]+)s\s*\|\s*CB\s+(?P<cb_s>[\d.]+)s
    \s*\|\s*fence\s+(?P<fence_s>[\d.]+)s\s*\|\s*vertex\s+flush\s+(?P<flush_s>[\d.]+)s
    \s*\|\s*vfetch\s+(?P<vfetch_s>[\d.]+)s\s*\|\s*def\s+(?P<def_s>[\d.]+)s
    \s*\|\s*attr\s+(?P<attr_s>[\d.]+)s""",
    re.X,
)

FRAME_RE = re.compile(
    r"""\[FRAME\]\s+outer/s=(?P<outer>[\d.]+)\s+due/s=(?P<due>[\d.]+)
    \s+pump/s=(?P<pump_hz>[\d.]+)\s+drain/s=(?P<drain_hz>[\d.]+)
    \s*\|\s*drain\s+(?P<drain_s>[\d.]+)s\s+of\s+(?P<window_s>[\d.]+)s
    \s*\|\s*wait\s+(?P<wait_s>[\d.]+)s\s*\|\s*pres\s+(?P<pres_s>[\d.]+)s\s+\((?P<pres_n>\d+)\)
    \s*\|\s*pump\s+(?P<pump_s>[\d.]+)s""",
    re.X,
)

PACE_RE = re.compile(
    r"""\[AVSYNC\]\[PACE\]\s+t=(?P<t_s>[\d.]+)s\s+real_fps=(?P<real_fps>[\d.]+)
    \s+est_pres_fps=(?P<est_pres_fps>[\d.]+)\s+fg_disp=(?P<fg_disp>\d+)
    \s+mean_ms=(?P<mean_ms>[\d.]+)\s+max_ms=(?P<max_ms>[\d.]+)
    \s+pres_ms=(?P<pres_ms>[\d.]+)\s+wait_ms=(?P<wait_ms>[\d.]+)
    \s+interp=(?P<interp>\d)(?:\s+deferred=(?P<deferred>\d+)\s+coalesced=(?P<coalesced>\d+))?
    (?:\s+delayed=(?P<delayed>\d+))?""",
    re.X,
)

VCACHE_RE = re.compile(
    r"""\[PERF\s+vcache\]\s+hits=(?P<hits>\d+)\s+evictions=(?P<evictions>\d+)
    \s*\|\s*miss\s+nokey=(?P<nokey>\d+)\s+nogen=(?P<nogen>\d+)\s+stale=(?P<stale>\d+)
    \s*\|\s*stores=(?P<stores>\d+)\s+emit0=(?P<emit0>\d+)
    \s*\|\s*hitcheck=(?P<hitcheck>\d+)\s+bad=(?P<bad>\d+)""",
    re.X,
)

SUBMIT_RE = re.compile(r"\[PERF submit\]\s+(?P<submit_s>[\d.]+)s")
VERTEX_RE = re.compile(
    r"""\[PERF\s+vertex\]\s+compact_vb=(?P<compact_vb>\d+)\s+ib=(?P<ib>\d+)\s+bytes/frame""",
    re.X,
)
MIB = 1024.0 * 1024.0
METRICS_RE = re.compile(
    r"""\[FRAME\s+metrics\]\s+n=(?P<n>\d+)\s+mean_ms=(?P<mean_ms>[\d.]+)
    \s+p50_ms=(?P<p50_ms>[\d.]+)\s+p95_ms=(?P<p95_ms>[\d.]+)
    \s+p99_ms=(?P<p99_ms>[\d.]+)\s+min_ms=(?P<min_ms>[\d.]+)
    \s+max_ms=(?P<max_ms>[\d.]+)""",
    re.X,
)

REPLAY_LOAD_RE = re.compile(r"\[cellPad\] PAD_REPLAY:\s+(?P<samples>\d+)\s+sample\(s\)")
REPLAY_DONE_RE = re.compile(r"\[cellPad\] PAD_REPLAY done:\s+(?P<samples>\d+)\s+sample\(s\)")
NATIVE_OUTPUT_RE = re.compile(r"\[OUTPUT\] native\s+(?P<width>\d+)x(?P<height>\d+),\s+AA=(?P<aa>\w+)")
FSR_OUTPUT_RE = re.compile(
    r"\[OUTPUT\]\s+(?P<internal>\d+)p internal ->\s+(?P<width>\d+)x(?P<height>\d+),\s+AA=(?P<aa>\w+)")
FG_RESET_RE = re.compile(r"\[AVSYNC\]\[FG\].*history_reset=1")
FG_ACTIVE_RE = re.compile(r"\[AVSYNC\]\[FG\].*active\s+(?P<from>\d+)->(?P<to>\d+)")


GUEST_KEYS = ("ppu_exec", "fifo_other", "tex_upload", "spu_wait", "guest_sleep")
GUEST_OPTIONAL_KEYS = ("nv3089_blit", "spu_wait_main")
SPIKE_KEYS = ("dt_ms", "ppu_ms", "fifo_other_ms", "tex_ms", "spu_wait_ms", "sleep_ms")
DIAGNOSTIC_FIELDS_RE = re.compile(r"(\w+)=([^\s]+)")


def _guest_row(fields, keys, optional=()):
    try:
        row = {key: float(fields[key]) for key in keys}
        row.update((key, float(fields[key])) for key in optional if key in fields)
    except (KeyError, ValueError):
        return None
    return row if all(math.isfinite(value) for value in row.values()) else None


def match_slow_frame_events(events, window, slow_ms):
    """Join against all retained frame ends, then test the frame's interval."""
    if not window:
        return []
    ends = [end for end, _ in window]
    matched = {}
    for event in events:
        target = event["qpc_end_ms"]
        index = bisect_left(ends, target)
        neighbors = range(max(0, index - 1), min(len(ends), index + 1))
        index = min(neighbors, key=lambda i: abs(ends[i] - target))
        # stderr rounds QPC to 0.001 ms while the binary preserves the double.
        if abs(ends[index] - target) <= 0.001 and window[index][1] > slow_ms:
            matched[index] = {**event, "frame_end_ms": ends[index], "frame_ms": window[index][1]}
    return [matched[index] for index in sorted(matched)]


def _mean_max(rows, key):
    values = [row[key] for row in rows if row.get(key) is not None]
    if not values:
        return None
    return {"mean": sum(values) / len(values), "max": max(values), "n": len(values)}


def _sum(rows, key):
    values = [row[key] for row in rows if row.get(key) is not None]
    return sum(values) if values else None


def collect_stderr(text):
    """Parse diagnostics into per-block rows, preserving order for windowing.

    [PERF], [PERF detail], [PERF vertex] and [PERF vcache] arrive once per 20
    presented frames, [FRAME metrics] once per 120, [AVSYNC][PACE] once per
    second.
    """
    rows = {name: [] for name in ("perf", "detail", "vertex", "vcache",
                                  "metrics", "frame", "pace", "guest", "guest_spike",
                                  "coalesced_flip", "present_wait")}
    counters = {
        "perf_unparsed": 0,
        "fg_history_resets": 0,
        "fg_active_transitions": 0,
        "vpvb_lines": 0,
        "vpvb_failures": 0,
        "replay_done": 0,
        "replay_samples_loaded": None,
        "replay_samples_played": None,
        "output": None,
    }

    for line in text.splitlines():
        if "[PERF guest]" in line:
            fields = dict(DIAGNOSTIC_FIELDS_RE.findall(line))
            row = _guest_row(fields, ("qpc_start_ms", "qpc_end_ms", *GUEST_KEYS), GUEST_OPTIONAL_KEYS)
            if row:
                rows["guest"].append(row)
            continue
        if "[RSX stall]" in line and "phase=guest-spike" in line:
            fields = dict(DIAGNOSTIC_FIELDS_RE.findall(line))
            row = _guest_row(fields, ("qpc_end_ms", "flip", *SPIKE_KEYS), ("blit_ms", "spu_main_ms"))
            if row:
                row["flip"] = int(row["flip"])
                if "fifo_top_method" in fields and "fifo_words" in fields:
                    try:
                        method = int(fields["fifo_top_method"], 16)
                        words = int(fields["fifo_words"])
                    except ValueError:
                        pass
                    else:
                        row.update(fifo_top_method=method, fifo_words=words)
                rows["guest_spike"].append(row)
            continue
        if "[RSX stall]" in line and "phase=present-wait" in line:
            fields = dict(DIAGNOSTIC_FIELDS_RE.findall(line))
            row = _guest_row(fields, ("qpc_end_ms", "ms"))
            if row is None or row["ms"] < 0:
                continue
            try:
                in_flight = int(fields["arg"])
                flip_id = int(fields["flip_id"]) if "flip_id" in fields else None
            except (KeyError, ValueError):
                continue
            if in_flight >= 0 and (flip_id is None or flip_id >= 0):
                rows["present_wait"].append({**row, "in_flight": in_flight, "flip_id": flip_id})
            continue
        if "[AVSYNC][FLIP]" in line:
            fields = dict(DIAGNOSTIC_FIELDS_RE.findall(line))
            try:
                end = float(fields["qpc_end_ms"])
                flip = int(fields["flip"])
                coalesced = int(fields["coalesced"])
            except (KeyError, ValueError):
                continue
            if math.isfinite(end) and flip >= 0 and coalesced > 0:
                rows["coalesced_flip"].append({"qpc_end_ms": end, "flip": flip, "coalesced": coalesced})
            continue
        if "[PERF] " in line:
            match = PERF_RE.search(line)
            if match:
                rows["perf"].append({key: float(value) for key, value in match.groupdict().items()})
            else:
                counters["perf_unparsed"] += 1
            continue
        if "[PERF detail]" in line:
            match = DETAIL_RE.search(line)
            if match:
                rows["detail"].append({key: float(value) for key, value in match.groupdict().items()})
            continue
        if "[PERF vcache]" in line:
            match = VCACHE_RE.search(line)
            if match:
                rows["vcache"].append({key: int(value) for key, value in match.groupdict().items()})
            continue
        if "[PERF vertex]" in line:
            match = VERTEX_RE.search(line)
            if match:
                rows["vertex"].append({key: int(value) for key, value in match.groupdict().items()})
            continue
        if "[FRAME metrics]" in line:
            match = METRICS_RE.search(line)
            if match:
                rows["metrics"].append({key: float(value) for key, value in match.groupdict().items()})
            continue
        if "[FRAME]" in line:
            match = FRAME_RE.search(line)
            if match:
                rows["frame"].append({key: float(value) for key, value in match.groupdict().items()})
            continue
        if "[AVSYNC][PACE]" in line:
            match = PACE_RE.search(line)
            if match:
                row = {key: float(value) if value is not None else None
                       for key, value in match.groupdict().items()}
                rows["pace"].append(row)
            continue
        if "[AVSYNC][FG]" in line:
            if FG_RESET_RE.search(line):
                counters["fg_history_resets"] += 1
            elif FG_ACTIVE_RE.search(line):
                counters["fg_active_transitions"] += 1
            continue
        if "[VPVB]" in line:
            counters["vpvb_lines"] += 1
            if "FAILED" in line or "failed" in line:
                counters["vpvb_failures"] += 1
            continue
        if "PAD_REPLAY done" in line:
            match = REPLAY_DONE_RE.search(line)
            counters["replay_done"] = 1
            if match:
                counters["replay_samples_played"] = int(match["samples"])
            continue
        if "PAD_REPLAY:" in line:
            match = REPLAY_LOAD_RE.search(line)
            if match:
                counters["replay_samples_loaded"] = int(match["samples"])
            continue
        if "[OUTPUT]" in line:
            match = NATIVE_OUTPUT_RE.search(line) or FSR_OUTPUT_RE.search(line)
            if match:
                counters["output"] = {
                    "width": int(match["width"]),
                    "height": int(match["height"]),
                    "aa": match["aa"],
                    "fsr": bool(match.re is FSR_OUTPUT_RE),
                }
            continue

    counters["submit_s"] = [float(match["submit_s"]) for match in SUBMIT_RE.finditer(text)]
    return rows, counters


def _block_bounds(count, first_frame, last_frame, block):
    """Indices of blocks touching [first_frame, last_frame]; None if empty."""
    if count <= 0:
        return None
    first = max(0, int(first_frame) // block)
    last = min(count - 1, int(last_frame) // block)
    if last < first:
        return None
    return first, last


def aggregate(rows, counters, window=None):
    """Build the breakdown, optionally restricted to a window of the run.

    window = {"first_frame", "last_frame", "pace_t0", "pace_t1",
              "skip_frames", "skip_pace"} with frame indices counted from the
    first presented frame and pace seconds since the first present. skip_* is
    the verification-capture region, whose stall must not enter the statistics.
    None aggregates the whole run.
    """
    perf = rows["perf"]
    detail = rows["detail"]
    vertex = rows["vertex"]
    vcache = rows["vcache"]
    metrics = rows["metrics"]
    pace = rows["pace"]
    frame = rows["frame"]

    perf_used = perf
    detail_used = detail
    vertex_used = vertex
    vcache_used = vcache
    metrics_used = metrics
    pace_used = pace
    if window:
        skip_lo, skip_hi = window.get("skip_frames") or (None, None)
        bounds = _block_bounds(len(perf), window["first_frame"], window["last_frame"],
                               PERF_BLOCK_FRAMES)
        perf_used, detail_used, vertex_used, vcache_used = [], [], [], []
        if bounds:
            aligned = len(detail) == len(perf) == len(vcache)
            vertex_aligned = len(vertex) == len(perf)
            for index in range(bounds[0], bounds[1] + 1):
                if skip_lo is not None and skip_lo <= index <= skip_hi:
                    continue
                perf_used.append(perf[index])
                if aligned:
                    detail_used.append(detail[index])
                    vcache_used.append(vcache[index])
                if vertex_aligned:
                    vertex_used.append(vertex[index])
        metric_bounds = _block_bounds(len(metrics), window["first_frame"],
                                      window["last_frame"], METRICS_BLOCK_FRAMES)
        metrics_used = metrics[metric_bounds[0]:metric_bounds[1] + 1] if metric_bounds else []
        pace_skip = window.get("skip_pace") or (None, None)
        pace_used = [row for row in pace
                     if window["pace_t0"] <= row["t_s"] <= window["pace_t1"]
                     and not (pace_skip[0] is not None
                              and pace_skip[0] <= row["t_s"] <= pace_skip[1])]

    guest_used = rows["guest"]
    if window is not None:
        capture = window.get("skip_guest")
        guest_t0 = window.get("guest_t0", -math.inf)
        guest_t1 = window.get("guest_t1", math.inf)
        guest_used = [
            row for row in guest_used
            if guest_t0 - 0.001 <= row["qpc_end_ms"] <= guest_t1 + 0.001
            and not (capture and row["qpc_start_ms"] < capture[1] - 0.001
                     and row["qpc_end_ms"] > capture[0] + 0.001)
        ]
    breakdown = {key: _mean_max(guest_used, key) for key in GUEST_KEYS + GUEST_OPTIONAL_KEYS if guest_used}
    for key in (perf_used[0] if perf_used else {}):
        if key == "pso_miss":
            breakdown[key] = {"sum": _sum(perf_used, key) or 0.0, "n": len(perf_used)}
        else:
            breakdown[key] = _mean_max(perf_used, key)
    for key in (detail_used[0] if detail_used else {}):
        breakdown[key] = _mean_max(detail_used, key)
    if counters["submit_s"]:
        breakdown["submit_s"] = {"mean": sum(counters["submit_s"]) / len(counters["submit_s"]),
                                 "max": max(counters["submit_s"])}
    if frame:
        breakdown["frame"] = {key: _mean_max(frame, key) for key in frame[0]}
    if pace_used:
        breakdown["pace"] = {key: _mean_max(pace_used, key) for key in pace_used[0]}
    if vcache_used:
        breakdown["vcache"] = {key: _sum(vcache_used, key) for key in vcache_used[0]}
    if metrics_used:
        breakdown["frame_metrics"] = {key: _mean_max(metrics_used, key) for key in metrics_used[0]}
        breakdown["frame_metrics"]["batches"] = len(metrics_used)

    # Trafico por frame. Fuente principal: "[PERF vertex] compact_vb/ib
    # bytes/frame" (ancho de banda real del staging compacto). Respaldo legacy
    # para logs del baseline: [PERF] verts k/frame * VP_VERT_STRIDE (256 B).
    if vertex_used:
        vb = [row["compact_vb"] / MIB for row in vertex_used]
        ib = [row["ib"] / MIB for row in vertex_used]
        total = [a + b for a, b in zip(vb, ib)]
        breakdown["compact_vb_mib"] = {"mean": sum(vb) / len(vb), "max": max(vb), "n": len(vb)}
        breakdown["ib_mib"] = {"mean": sum(ib) / len(ib), "max": max(ib), "n": len(ib)}
        breakdown["vb_ib_mib"] = {"mean": sum(total) / len(total), "max": max(total)}
        breakdown["vertex_source"] = "compact"
    elif perf_used:
        legacy = [row["verts_k"] * 1000.0 * 256.0 / MIB for row in perf_used]
        breakdown["legacy_vb_mib"] = {"mean": sum(legacy) / len(legacy),
                                      "max": max(legacy), "n": len(legacy)}
        breakdown["vertex_source"] = "legacy"
    else:
        breakdown["vertex_source"] = None

    coverage = {
        "perf_blocks_total": len(perf),
        "perf_blocks_used": len(perf_used),
        "guest_blocks_used": len(guest_used),
        "pace_lines_total": len(pace),
        "pace_lines_used": len(pace_used),
        "metrics_batches_total": len(metrics),
        "metrics_batches_used": len(metrics_used),
        "windowed": window is not None,
    }
    return breakdown, counters, coverage


def parse_stderr_text(text):
    """Whole-run aggregate (compatibility helper for tests and quick checks)."""
    rows, counters = collect_stderr(text)
    breakdown, counters, _ = aggregate(rows, counters, None)
    return breakdown, counters


def parse_boot(path):
    values = {}
    path = Path(path)
    if not path.is_file():
        return values
    for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
        if "=" not in line:
            continue
        key, value = line.split("=", 1)
        values[key.strip()] = value.strip()
    return values


def padrec_flips_window(path, seconds):
    """Flips covered by the last `seconds` of the recording, for sanity."""
    path = Path(path)
    if not path.is_file():
        return None
    rows = []
    for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
        if not line or line.startswith("#"):
            continue
        fields = line.split()
        if len(fields) < 2:
            continue
        try:
            rows.append((int(fields[0]), int(fields[1])))
        except ValueError:
            continue
    if not rows:
        return None
    last_t, last_flip = rows[-1]
    first_t, first_flip = rows[0]
    cut = last_t - int(seconds * 1000)
    window = [row for row in rows if row[0] >= cut]
    return {
        "samples": len(rows),
        "duration_s": (last_t - first_t) / 1000.0,
        "last_flip": last_flip,
        "window_samples": len(window),
        "window_flips": (window[0][1], last_flip) if window else None,
    }


def build_run(run_dir, battle_seconds, guard_seconds, slow_ms=50.0,
              capture_flip=0, capture_guard_seconds=3.0):
    run_dir = Path(run_dir)
    run = {"name": run_dir.name, "path": str(run_dir), "warnings": []}

    boot = parse_boot(run_dir / "boot.txt")
    run["boot"] = boot

    parts = []
    for name in ("stdout.log", "stderr.log"):
        path = run_dir / name
        if path.is_file():
            parts.append(path.read_text(encoding="utf-8", errors="replace"))
        else:
            run["warnings"].append(f"falta {name}")
    rows, counters = collect_stderr("\n".join(parts))
    run["counters"] = counters

    frames_error = None
    window = []
    window_spec = None
    try:
        samples, records = read_frame_times(run_dir / "frames.bin")
        if not samples:
            raise ValueError("frames.bin vacio")
        cut_ms = samples[-1][0] - guard_seconds * 1000.0
        start_ms = cut_ms - battle_seconds * 1000.0 if battle_seconds > 0 else samples[0][0]
        first_index = next(i for i, sample in enumerate(samples) if sample[0] >= start_ms)
        last_index = max(i for i, sample in enumerate(samples) if sample[0] <= cut_ms)
        base_ms = samples[0][0] - samples[0][1]  # inicio del primer frame presentado
        window = samples[first_index:last_index + 1]
        excluded = 0
        skip_frames = None
        skip_pace = None
        skip_guest = None
        if capture_flip > 0:
            # La captura de verificacion cuesta un frame; su indice de
            # presentacion sigue al flip del replay (ambos cuentan desde el
            # mismo primer frame), con holgura de unos frames.
            guard_frames = int(capture_guard_seconds * 30)
            skip_frames = ((capture_flip - guard_frames) // PERF_BLOCK_FRAMES,
                           (capture_flip + guard_frames) // PERF_BLOCK_FRAMES)
            skip_pace = (max(0.0, (capture_flip - guard_frames) / 30.0),
                         (capture_flip + guard_frames) / 30.0)
            capture_first = max(0, capture_flip - guard_frames)
            capture_last = min(len(samples) - 1, capture_flip + guard_frames)
            if capture_first <= capture_last:
                capture_end, capture_dt = samples[capture_first]
                skip_guest = (capture_end - capture_dt, samples[capture_last][0])
            window = [sample for index, sample in enumerate(window, start=first_index)
                      if not capture_first <= index <= capture_last]
            excluded = (last_index - first_index + 1) - len(window)
        run["capture"] = {"flip": capture_flip, "excluded_frames": excluded}
        window_spec = {
            "first_frame": first_index,
            "last_frame": last_index,
            "pace_t0": max(0.0, (start_ms - base_ms) / 1000.0),
            "pace_t1": (cut_ms - base_ms) / 1000.0,
            "skip_frames": skip_frames,
            "skip_pace": skip_pace,
            "guest_t0": start_ms,
            "guest_t1": cut_ms,
            "skip_guest": skip_guest,
        }
        run["records_read"] = records
        run["window"] = {
            "start_ms": start_ms,
            "end_ms": cut_ms,
            "first_frame": first_index,
            "last_frame": last_index,
            "frames_excluded_capture": excluded,
        }
    except (OSError, ValueError, StopIteration) as error:
        frames_error = str(error)
        run["warnings"].append(f"frames.bin: {error}")

    breakdown, counters, coverage = aggregate(rows, counters, window_spec)
    run["breakdown"] = breakdown
    run["counters"] = counters
    run["coverage"] = coverage
    run["frame_times"] = frame_stats(window, slow_ms=slow_ms) if not frames_error else {}
    if frames_error:
        run["frame_times"]["error"] = frames_error
    run["guest_spikes"] = match_slow_frame_events(rows["guest_spike"], window, slow_ms)
    run["coalesced_flips"] = match_slow_frame_events(rows["coalesced_flip"], window, slow_ms)
    run["present_waits"] = rows["present_wait"]
    if window_spec is not None:
        capture = window_spec["skip_guest"]
        run["present_waits"] = [
            row for row in run["present_waits"]
            if start_ms - 0.001 <= row["qpc_end_ms"] <= cut_ms + 0.001
            and not (capture and row["qpc_end_ms"] - row["ms"] < capture[1] - 0.001
                     and row["qpc_end_ms"] > capture[0] + 0.001)
        ]
    stats = run["frame_times"]
    if stats and "slow_frames" in stats:
        guest_ends = {row["frame_end_ms"] for row in run["guest_spikes"]}
        coalesced_ends = {row["frame_end_ms"] for row in run["coalesced_flips"]}
        block_counts = [row["coalesced"] for row in rows["pace"] if row["coalesced"] is not None]
        has_flip_metrics = bool(rows["coalesced_flip"] or (block_counts and not any(block_counts)))
        stats["slow_frames_coalesced"] = len(coalesced_ends) if has_flip_metrics else None
        stats["slow_frames_both"] = len(guest_ends & coalesced_ends) if has_flip_metrics else None
        stats["slow_frames_guest"] = len(guest_ends - coalesced_ends)
        stats["slow_frames_unattributed"] = stats["slow_frames"] - len(guest_ends | coalesced_ends)

    if "frames" in stats and stats["frames"]:
        expected = (battle_seconds or 0) * 30
        if battle_seconds and stats["frames"] < expected * 0.5:
            run["warnings"].append(
                f"ventana corta: {stats['frames']} frames, se esperaban ~{expected}")
        if not counters["replay_done"]:
            run["warnings"].append("no se encontro 'PAD_REPLAY done'")
        if counters["perf_unparsed"]:
            run["warnings"].append(f"{counters['perf_unparsed']} lineas [PERF] sin parsear")
        if counters["fg_history_resets"]:
            run["warnings"].append(
                f"{counters['fg_history_resets']} history_reset con frame gen supuestamente apagado")
        if coverage["perf_blocks_used"] == 0:
            run["warnings"].append("la ventana no contiene bloques [PERF]")

    padrec_path = boot.get("PAD_REPLAY")
    if padrec_path:
        run["padrec"] = padrec_flips_window(padrec_path, battle_seconds or 0)
        if run["padrec"] is None:
            run["warnings"].append(f"no se pudo leer PAD_REPLAY={padrec_path}")
    else:
        run["padrec"] = None
        run["warnings"].append("boot.txt sin PAD_REPLAY")

    cap = boot.get("PS3_FPS_CAP")
    if cap not in (None, "30"):
        run["warnings"].append(f"PS3_FPS_CAP={cap}, se esperaba 30")
    if boot.get("PS3_FSR") not in (None, "off", "0"):
        run["warnings"].append(f"PS3_FSR={boot.get('PS3_FSR')}, se esperaba off")
    if (boot.get("PS3_FRAME_GEN") or "off") != "off":
        run["warnings"].append(f"PS3_FRAME_GEN={boot.get('PS3_FRAME_GEN')}, se esperaba off")
    return run


def _fmt(value, digits=2, suffix=""):
    if value is None:
        return "n/a"
    if isinstance(value, float):
        return f"{value:.{digits}f}{suffix}"
    return f"{value}{suffix}"


def write_summary(runs, out_dir, battle_seconds, guard_seconds):
    out_dir = Path(out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)
    stamp = datetime.datetime.now().strftime("%Y-%m-%d %H:%M:%S")

    lines = ["# Battle 4P bench", ""]
    lines.append(f"Generado: {stamp}  ")
    lines.append(f"Ventana: ultimos {battle_seconds:g} s de frames completos, "
                 f"descartando los ultimos {guard_seconds:g} s (cierre del replay).")
    lines.append("")

    lines.append("## Entorno")
    lines.append("")
    lines.append("| Clave | " + " | ".join(run["name"] for run in runs) + " |")
    lines.append("|---|" + "---|" * len(runs))
    for key in ("PAD_REPLAY", "PAD_CLOCK", "PS3_FPS_CAP", "PS3_FRAME_GEN", "PS3_FSR",
                "PS3_AA", "PS3_INTERNAL", "PS3_OUTPUT", "PS3_TICK_HZ", "PS3_WINDOW_MODE",
                "PS3_SAVEDATA_CHOICE", "PS3_SHADERCACHE", "BAKUGAN_AV_SYNC_DEBUG"):
        values = [run["boot"].get(key, "<unset>") for run in runs]
        lines.append(f"| `{key}` | " + " | ".join(f"`{value}`" for value in values) + " |")
    lines.append("")

    lines.append("## Frame times (ventana)")
    lines.append("")
    header = ["Metrica"] + [run["name"] for run in runs]
    lines.append("| " + " | ".join(header) + " |")
    lines.append("|---|" + "---|" * len(runs))
    rows = [
        ("frames", "frames", 0, ""),
        ("mean", "mean_ms", 2, " ms"),
        ("p50", "p50_ms", 2, " ms"),
        ("p90", "p90_ms", 2, " ms"),
        ("p95", "p95_ms", 2, " ms"),
        ("p99", "p99_ms", 2, " ms"),
        ("max", "max_ms", 2, " ms"),
        ("FPS medios", "mean_fps", 2, ""),
        ("FPS p50", "p50_fps", 2, ""),
        ("FPS p99", "p99_fps", 2, ""),
        ("1% low", "one_percent_low_fps", 2, " fps"),
        ("frames > 50 ms", "slow_frames", 0, ""),
    ]
    for label, key, digits, suffix in rows:
        values = []
        for run in runs:
            stats = run["frame_times"]
            if "frames" not in stats:
                values.append("n/a")
            else:
                value = stats.get(key)
                values.append(_fmt(float(value) if isinstance(value, int) else value,
                                   digits, suffix))
        lines.append(f"| {label} | " + " | ".join(values) + " |")
    lines.append("")

    def breakdown_table(title, keys, note=""):
        wanted = [key for _, key, _ in keys]
        if not any(key in run["breakdown"] for run in runs for key in wanted):
            return
        lines.append(f"### {title}")
        lines.append("")
        if note:
            lines.append(note)
            lines.append("")
        lines.append("| Campo | " + " | ".join(run["name"] for run in runs) + " |")
        lines.append("|---|" + "---|" * len(runs))
        for label, key, digits in keys:
            values = []
            for run in runs:
                entry = run["breakdown"].get(key)
                if isinstance(entry, dict):
                    values.append(f"{_fmt(entry['mean'], digits)} / {_fmt(entry['max'], digits)}")
                elif isinstance(entry, (int, float)):
                    values.append(_fmt(float(entry), digits))
                else:
                    values.append("n/a")
            lines.append(f"| {label} | " + " | ".join(values) + " |")
        lines.append("")

    lines.append("## Desglose de render (ventana)")
    lines.append("")
    lines.append("Cada celda es `media / maximo` por bloque de 20 presentaciones "
                 "(el bloque es la unidad que imprime `[PERF]`).")
    lines.append("")
    breakdown_table("Render", [
        ("fps", "fps", 2),
        ("draws", "draws", 0),
        ("verts (k/frame)", "verts_k", 1),
        ("texturas (s)", "tex_s", 3),
        ("vtx (s)", "vtx_s", 3),
        ("render_frame (s)", "rf_s", 3),
        ("prepass (s)", "pre_s", 3),
        ("prepass srv (s)", "srv_s", 3),
        ("prepass pso (s)", "pso_s", 3),
        ("guest+pres (s)", "guest_s", 3),
        ("VS (s)", "vs_s", 3),
        ("CB (s)", "cb_s", 3),
        ("fence (s)", "fence_s", 3),
        ("vfetch (s)", "vfetch_s", 3),
        ("vertex flush (s)", "flush_s", 3),
    ])

    breakdown_table("Guest (s por 20 presentaciones)", [
        (key, key, 4) for key in GUEST_KEYS + GUEST_OPTIONAL_KEYS
    ])
    lines.append("nv3089_blit forma parte de fifo_other. tex_upload mide las subidas "
                 "en el prepass. spu_wait suma tiempo de espera por hilo y "
                 "spu_wait_main muestra la porcion del PPU principal. Los tiempos de hilos "
                 "distintos pueden solaparse.")
    lines.append("")

    lines.append("## Atribucion de cuadros lentos")
    lines.append("")
    lines.append("Se cruza el QPC de cada cuadro lento con [AVSYNC][FLIP] y phase=guest-spike. "
                 "La traza del guest mide un intervalo superior a 34.5 ms. Si coinciden ambas "
                 "trazas, el cuadro cuenta en coalesced y se indica el solapamiento. "
                 "Las columnas de tiempo estan en ms.")
    lines.append("")
    for run in runs:
        stats = run["frame_times"] or {}
        slow_count = stats.get("slow_frames")
        threshold = stats.get("slow_threshold_ms", 50.0)
        if slow_count is None:
            lines.append(f"- {run['name']} sin intervalos disponibles.")
        elif stats["slow_frames_coalesced"] is None:
            guest = stats["slow_frames_guest"]
            coverage = f" ({100 * guest / slow_count:.1f} %)" if slow_count else ""
            lines.append(f"- {run['name']} tiene {guest} de {slow_count} cuadros "
                         f"> {threshold:g} ms atribuidos al guest{coverage}. Coalescing sin medicion.")
        else:
            lines.append(f"- {run['name']} tiene {slow_count} cuadros > {threshold:g} ms. "
                         f"{stats['slow_frames_coalesced']} con coalesced > 0 "
                         f"({stats['slow_frames_both']} tambien con traza del guest), "
                         f"{stats['slow_frames_guest']} con traza del guest solamente y "
                         f"{stats['slow_frames_unattributed']} sin atribuir.")
    lines.append("")
    if any(run["guest_spikes"] for run in runs):
        lines.append("| Pasada | Flip | QPC fin | Cuadro | Entre flips | PPU | FIFO resto | Texturas | "
                     "Blit | SPU espera | SPU principal | Sleep principal | Bloque FIFO | Palabras |")
        lines.append("|---|" + "---:|" * 13)
        spike_columns = ("qpc_end_ms", "frame_ms", "dt_ms", "ppu_ms", "fifo_other_ms", "tex_ms",
                         "blit_ms", "spu_wait_ms", "spu_main_ms", "sleep_ms")
        for run in runs:
            for spike in run["guest_spikes"]:
                values = " | ".join(_fmt(spike.get(key), 3) for key in spike_columns)
                method = spike.get("fifo_top_method")
                fifo_tags = {0x10000: "lock", 0x10001: "flip", 0x10002: "walker"}
                block = fifo_tags.get(method, f"0x{method:04X}") if method is not None else "n/a"
                words = spike.get("fifo_words", "n/a")
                lines.append(f"| {run['name']} | {spike['flip']} | {values} | {block} | {words} |")
        lines.append("")

    lines.append("## Presentacion (ventana)")
    lines.append("")
    lines.append("`[AVSYNC][PACE]` imprime una linea por segundo; se filtra por su campo `t`.")
    lines.append("")
    lines.append("| Campo | " + " | ".join(run["name"] for run in runs) + " |")
    lines.append("|---|" + "---|" * len(runs))
    for label, key, digits in (
        ("real_fps", "real_fps", 2),
        ("est_pres_fps", "est_pres_fps", 2),
        ("pres_ms por segundo", "pres_ms", 2),
        ("wait_ms por segundo (cap/VSync)", "wait_ms", 2),
        ("mean_ms por segundo", "mean_ms", 2),
        ("max_ms por segundo", "max_ms", 2),
        ("fg_disp (frames generados)", "fg_disp", 0),
        ("deferred (flips diferidos por bloque)", "deferred", 0),
        ("coalesced (flips fusionados por bloque)", "coalesced", 0),
        ("delayed (flips con espera de slot > 16,7 ms por bloque)", "delayed", 0),
    ):
        values = []
        for run in runs:
            entry = run["breakdown"].get("pace", {}).get(key)
            values.append(f"{_fmt(entry['mean'], digits)} / {_fmt(entry['max'], digits)}"
                          if isinstance(entry, dict) else "n/a")
        lines.append(f"| {label} | " + " | ".join(values) + " |")
    lines.append("")

    if any(run["present_waits"] for run in runs):
        lines.append("| Pasada | Esperas | in_flight=0 | in_flight=1 | in_flight=2 | Espera máxima (ms) | Flip ID de la espera máxima |")
        lines.append("|---|---:|---:|---:|---:|---:|---:|")
        for run in runs:
            waits = run["present_waits"]
            longest = max(waits, key=lambda row: row["ms"], default={})
            depths = " | ".join(str(sum(row["in_flight"] == depth for row in waits)) for depth in range(3))
            flip_id = longest.get("flip_id")
            lines.append(f"| {run['name']} | {len(waits)} | {depths} | {_fmt(longest.get('ms'), 3)} | "
                         f"{flip_id if flip_id is not None else 'n/a'} |")
        lines.append("")

    lines.append("## Frame clock (run completo)")
    lines.append("")
    lines.append("`[FRAME]` no lleva marca de tiempo propia, asi que se agrega sobre "
                 "todo el proceso (menus incluidos). Usar solo como contexto.")
    lines.append("")
    lines.append("| Campo | " + " | ".join(run["name"] for run in runs) + " |")
    lines.append("|---|" + "---|" * len(runs))
    for label, key, digits in (
        ("drain (s de 2 s)", "drain_s", 3),
        ("wait kick FIFO (s)", "wait_s", 3),
        ("present (s)", "pres_s", 3),
        ("pump (s)", "pump_s", 3),
        ("due/s", "due", 1),
        ("outer/s", "outer", 1),
    ):
        values = []
        for run in runs:
            entry = run["breakdown"].get("frame", {}).get(key)
            values.append(_fmt(entry["mean"], digits) if isinstance(entry, dict) else "n/a")
        lines.append(f"| {label} | " + " | ".join(values) + " |")
    lines.append("")

    lines.append("## Trafico de vertices e indices (ventana)")
    lines.append("")
    compact_runs = [run for run in runs if run["breakdown"].get("vertex_source") == "compact"]
    legacy_runs = [run for run in runs if run["breakdown"].get("vertex_source") == "legacy"]
    if compact_runs and legacy_runs:
        lines.append("Fuente por pasada: `[PERF vertex] compact_vb/ib bytes/frame` cuando existe; "
                     "si no, respaldo legacy `[PERF] verts` x 256 B (`VP_VERT_STRIDE`).")
    elif compact_runs:
        lines.append("Fuente: `[PERF vertex] compact_vb=... ib=... bytes/frame` "
                     "(ancho de banda real del staging compacto por frame).")
    else:
        lines.append("Fuente legacy: `[PERF] verts` x 256 B (`VP_VERT_STRIDE`); el log no trae "
                     "lineas `[PERF vertex]`.")
    lines.append("")
    lines.append("| Metrica | " + " | ".join(run["name"] for run in runs) + " |")
    lines.append("|---|" + "---|" * len(runs))

    def mean_max_row(label, key, digits=2, scale=1.0):
        values = []
        for run in runs:
            entry = run["breakdown"].get(key)
            if isinstance(entry, dict):
                values.append(f"{_fmt(entry['mean'] * scale, digits)} / "
                              f"{_fmt(entry['max'] * scale, digits)}")
            else:
                values.append("n/a")
        lines.append(f"| {label} | " + " | ".join(values) + " |")

    mean_max_row("verts/frame", "verts_k", 0, 1000.0)
    if compact_runs:
        mean_max_row("compact_vb (MiB/frame)", "compact_vb_mib", 2)
        mean_max_row("ib (MiB/frame)", "ib_mib", 2)
        mean_max_row("compact_vb + ib (MiB/frame)", "vb_ib_mib", 2)
    if legacy_runs:
        mean_max_row("vb legacy verts x 256 B (MiB/frame)", "legacy_vb_mib", 2)
    lines.append("")

    lines.append("## Cache, PSO y VPVB (ventana)")
    lines.append("")
    lines.append("| Metrica | " + " | ".join(run["name"] for run in runs) + " |")
    lines.append("|---|" + "---|" * len(runs))
    for label, extractor, digits, suffix in (
        ("PSO MISS (ventana)", lambda r: _breakdown_sum(r["breakdown"], "pso_miss"), 0, ""),
        ("evictions vcache", lambda r: r["breakdown"].get("vcache", {}).get("evictions"), 0, ""),
        ("lineas [VPVB]", lambda r: r["counters"]["vpvb_lines"], 0, ""),
        ("fallos [VPVB]", lambda r: r["counters"]["vpvb_failures"], 0, ""),
    ):
        values = []
        for run in runs:
            value = extractor(run)
            values.append(_fmt(float(value), digits, suffix) if isinstance(value, (int, float)) else "n/a")
        lines.append(f"| {label} | " + " | ".join(values) + " |")
    lines.append("")

    lines.append("## Diagnostico")
    lines.append("")
    for run in runs:
        status = "OK con avisos" if run["warnings"] else "OK"
        lines.append(f"### {run['name']} - {status}")
        lines.append("")
        counters = run["counters"]
        coverage = run["coverage"]
        loaded = counters["replay_samples_loaded"]
        played = counters["replay_samples_played"]
        window = run.get("window")
        lines.append(f"- muestras de grabacion cargadas: {loaded if loaded is not None else 'n/a'}")
        lines.append(f"- muestras reproducidas: {played if played is not None else 'n/a'}")
        lines.append(f"- `history_reset=1`: {counters['fg_history_resets']}")
        lines.append(f"- frames leidos de frames.bin: {run.get('records_read', 'n/a')}")
        if window:
            lines.append(f"- frames de la ventana: {window['first_frame']}..{window['last_frame']} "
                         f"de {run.get('records_read', '?')}")
        capture = run.get("capture") or {}
        if capture.get("flip"):
            lines.append(f"- captura de verificacion en el flip {capture['flip']}: "
                         f"{capture['excluded_frames']} frames y ~6 bloques [PERF] excluidos")
        lines.append(f"- bloques [PERF] usados: {coverage['perf_blocks_used']}"
                     f" de {coverage['perf_blocks_total']}")
        lines.append(f"- lineas [PACE] usadas: {coverage['pace_lines_used']}"
                     f" de {coverage['pace_lines_total']}")
        lines.append(f"- lotes [FRAME metrics] usados: {coverage['metrics_batches_used']}"
                     f" de {coverage['metrics_batches_total']}")
        padrec = run.get("padrec")
        if padrec:
            lines.append(f"- grabacion: {padrec['samples']} muestras, "
                         f"{padrec['duration_s']:.1f} s, ultimo flip {padrec['last_flip']}")
            if padrec["window_flips"]:
                lines.append(f"- flips de la ventana en la grabacion: "
                             f"{padrec['window_flips'][0]}..{padrec['window_flips'][1]}")
        for warning in run["warnings"]:
            lines.append(f"- AVISO: {warning}")
        lines.append("")

    summary = {
        "generated_at": stamp,
        "battle_seconds": battle_seconds,
        "guard_seconds": guard_seconds,
        "runs": runs,
    }
    (out_dir / "summary.md").write_text("\n".join(lines) + "\n", encoding="utf-8")
    (out_dir / "summary.json").write_text(json.dumps(summary, indent=2), encoding="utf-8")
    return summary


def _breakdown_sum(breakdown, key):
    entry = breakdown.get(key)
    if isinstance(entry, dict):
        return entry.get("sum")
    return None


def _dig(breakdown, key, field, scale=1.0):
    entry = breakdown.get(key)
    if not isinstance(entry, dict):
        return None
    value = entry.get(field)
    return None if value is None else value * scale


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--run", action="append", required=True,
                        help="directorio de una pasada (repetible)")
    parser.add_argument("--battle-seconds", type=float, default=60.0)
    parser.add_argument("--guard-seconds", type=float, default=4.0)
    parser.add_argument("--slow-ms", type=float, default=50.0)
    parser.add_argument("--capture-flip", type=int, default=0,
                        help="flip de la captura de verificacion (0 = sin captura)")
    parser.add_argument("--capture-guard-seconds", type=float, default=1.0,
                        help="segundos alrededor de la captura que no cuentan")
    parser.add_argument("--out", default="")
    args = parser.parse_args(argv)

    runs = [build_run(path, args.battle_seconds, args.guard_seconds, args.slow_ms,
                      capture_flip=args.capture_flip,
                      capture_guard_seconds=args.capture_guard_seconds)
            for path in args.run]
    out_dir = Path(args.out) if args.out else Path(args.run[0]).parent
    write_summary(runs, out_dir, args.battle_seconds, args.guard_seconds)

    failed = False
    for run in runs:
        stats = run["frame_times"]
        if "frames" not in stats:
            failed = True
            print(f"{run['name']}: sin frame times ({stats.get('error')})", file=sys.stderr)
        else:
            print(f"{run['name']}: {stats['frames']} frames, "
                  f"p50 {stats['p50_ms']:.2f} ms, p99 {stats['p99_ms']:.2f} ms, "
                  f"1% low {stats['one_percent_low_fps']:.2f} fps")
    print(f"summary: {out_dir / 'summary.md'}")
    return 2 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
