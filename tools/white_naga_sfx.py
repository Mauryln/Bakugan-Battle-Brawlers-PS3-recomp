"""Build synchronized White Naga attack SFX banks (5491.bin g_00dra.pas and 5537.bin gbk_com.pas)
dynamically from the user's local PAL D00.ARC dump (100% data-only, no redistributed game audio).

Attack slot 6 (t = 0.00..4.00s) SFX alignment:
- Roar   (se1301 -> D00[5491][1]): D00[5527][1] SE_CRY_62_1STS_ATK.vag (2.69s, t_trigger ~0.00s),
  with smooth cosine fade-out over the last 0.90s (1.79..2.69s) so it clears before the beam.
- Charge (se1247 -> D00[5537][47]): D00[5511][4] SE_BKG_40_SUIKOMI.vag (1.36s, t_trigger 1.50s),
  0 ms padding -> plays 1.50..2.86s right inside effect00's 1.10..2.95s charge window.
- Beam   (se1242 -> D00[5537][42]): D00[5499][13] SE_BKG_13_BEAM.vag (1.17s, t_trigger 2.50s),
  +450.16 ms PS-ADPCM silence lead-in (709 zero 16-byte blocks) -> onset shifts to 2.95s matching effect01.
"""
from __future__ import annotations

import struct
import wave
from pathlib import Path

import numpy as np

from build_naga_assets import read_d00_entry

SFX_NAMES = {
    5491: "sound/g_00dra.pas",
    5537: "sound/gbk_com.pas",
}

# Exact PS-ADPCM (Sony VAG) predictor coefficients
_F0 = (0.0, 60.0 / 64.0, 115.0 / 64.0, 98.0 / 64.0, 122.0 / 64.0)
_F1 = (0.0, 0.0, -52.0 / 64.0, -55.0 / 64.0, -60.0 / 64.0)

ROAR_TRIGGER_S = 0.00
CHARGE_TRIGGER_S = 1.50
BEAM_TRIGGER_S = 2.50
BEAM_PAD_MS = 450.0  # shifts 2.50s -> 2.95s to match visual effect01 launch
ROAR_FADEOUT_S = 0.50


def parse_par_entries(par: bytes) -> tuple[bytes, list[bytes], list[bytes]]:
    """Parse a PAR\\x02 sound archive into (header_prefix, 32B_names, blobs)."""
    if not par.startswith(b"PAR\x02"):
        raise ValueError("Expected PAR\\x02 sound archive")
    count = struct.unpack_from(">I", par, 8)[0]
    offs = list(struct.unpack_from(f">{count}I", par, 16))
    name_base = (16 + 4 * count + 15) & ~15
    names = [par[name_base + 32 * i : name_base + 32 * (i + 1)] for i in range(count)]
    blobs = [par[offs[i] : (offs[i + 1] if i + 1 < count else len(par))] for i in range(count)]
    return par[:16], names, blobs


def build_par_archive(header16: bytes, names: list[bytes], blobs: list[bytes]) -> bytes:
    """Rebuild a PAR\\x02 sound archive preserving strict 16-byte alignment."""
    count = len(blobs)
    name_base = (16 + 4 * count + 15) & ~15
    header_len = (name_base + 32 * count + 15) & ~15
    # Preserve generous 0x100/0x200 alignment used by native PAS headers
    header_len = (header_len + 0xFF) & ~0xFF
    out = bytearray(header_len)
    out[0:16] = header16
    struct.pack_into(">I", out, 8, count)
    for i, nm in enumerate(names):
        out[name_base + 32 * i : name_base + 32 * (i + 1)] = nm[:32].ljust(32, b"\x00")
    for i, blob in enumerate(blobs):
        while len(out) % 16:
            out.append(0)
        struct.pack_into(">I", out, 16 + 4 * i, len(out))
        out.extend(blob)
    while len(out) % 16:
        out.append(0)
    return bytes(out)


def decode_sndp_vag(blob: bytes) -> tuple[int, np.ndarray]:
    """Decode a Sony VAG SNDP chunk to float64 mono samples."""
    if blob[:4] != b"SNDP":
        raise ValueError("Expected SNDP header")
    sr = struct.unpack_from(">I", blob, 0x10)[0]
    data_sz = struct.unpack_from(">I", blob, 0x14)[0]
    adpcm = blob[0x40 : 0x40 + data_sz]
    s1 = 0.0
    s2 = 0.0
    out = []
    for off in range(0, len(adpcm) - 15, 16):
        ps = adpcm[off]
        flags = adpcm[off + 1]
        if flags == 7:
            break
        shift = ps & 0x0F
        pred = (ps >> 4) & 0x0F
        if pred > 4:
            pred = 0
        f0, f1 = _F0[pred], _F1[pred]
        for b in adpcm[off + 2 : off + 16]:
            for nib in (b & 0x0F, (b >> 4) & 0x0F):
                if nib >= 8:
                    nib -= 16
                s = ((nib << 12) >> shift) + s1 * f0 + s2 * f1
                s2, s1 = s1, s
                out.append(s)
        if flags == 1:
            break
    return sr, np.asarray(out, dtype=np.float64)


def encode_vag_adpcm(samples: np.ndarray) -> bytes:
    """Encode mono float64 samples (-32768..32767) to Sony VAG 4-bit PS-ADPCM blocks."""
    pcm = np.clip(np.round(samples), -32768, 32767).astype(np.float64)
    pad = (-len(pcm)) % 28
    if pad:
        pcm = np.concatenate([pcm, np.zeros(pad, dtype=np.float64)])
    n_blocks = len(pcm) // 28
    out = bytearray(16 * (n_blocks + 2))
    # Initial silent lead-in block (standard VAG convention)
    s1 = 0.0
    s2 = 0.0
    for bi in range(n_blocks):
        blk = pcm[bi * 28 : (bi + 1) * 28]
        best_err = float("inf")
        best_pred = 0
        best_shift = 0
        best_nibs = None
        best_s1 = s1
        best_s2 = s2
        for pred in range(5):
            f0, f1 = _F0[pred], _F1[pred]
            # Estimate residual range using unquantized open-loop prediction
            ts1, ts2 = s1, s2
            max_abs = 0.0
            for x in blk:
                res = x - (ts1 * f0 + ts2 * f1)
                if abs(res) > max_abs:
                    max_abs = abs(res)
                ts2, ts1 = ts1, x
            # Pick shift so max_abs fits in [-8, 7] * (4096 >> shift)
            shift = 12
            while shift > 0 and max_abs > 7.5 * (4096 >> shift):
                shift -= 1
            scale = float(4096 >> shift)
            ts1, ts2 = s1, s2
            err = 0.0
            nibs = []
            for x in blk:
                pred_v = ts1 * f0 + ts2 * f1
                q = int(round((x - pred_v) / scale))
                if q > 7:
                    q = 7
                elif q < -8:
                    q = -8
                recon = ((q << 12) >> shift) + pred_v
                d = x - recon
                err += d * d
                ts2, ts1 = ts1, recon
                nibs.append(q & 0x0F)
            if err < best_err:
                best_err = err
                best_pred = pred
                best_shift = shift
                best_nibs = nibs
                best_s1, best_s2 = ts1, ts2
        s1, s2 = best_s1, best_s2
        off = 16 * (bi + 1)
        out[off] = (best_pred << 4) | best_shift
        out[off + 1] = 0x00
        for j in range(14):
            out[off + 2 + j] = best_nibs[2 * j] | (best_nibs[2 * j + 1] << 4)
    # Terminal end-of-stream VAG block (flags = 0x07)
    end_off = 16 * (n_blocks + 1)
    out[end_off + 1] = 0x07
    return bytes(out)


def prepend_adpcm_silence(blob: bytes, pad_ms: float) -> tuple[bytes, float]:
    """Prepend exact 16-byte PS-ADPCM zero blocks to an SNDP blob without re-encoding."""
    if blob[:4] != b"SNDP":
        raise ValueError("Expected SNDP header")
    sr = struct.unpack_from(">I", blob, 0x10)[0]
    data_sz = struct.unpack_from(">I", blob, 0x14)[0]
    n_blocks = round((pad_ms / 1000.0) * sr / 28.0)
    actual_ms = (n_blocks * 28.0 / sr) * 1000.0
    silence = b"\x00" * (n_blocks * 16)
    new_adpcm = silence + blob[0x40 : 0x40 + data_sz]
    hdr = bytearray(blob[:0x40])
    struct.pack_into(">I", hdr, 0x14, len(new_adpcm))
    struct.pack_into(">II", hdr, 0x18, 0, 0)  # loop_start=0, loop_end=0
    res = bytes(hdr) + new_adpcm
    if len(res) % 16:
        res += b"\x00" * (16 - (len(res) % 16))
    return res, actual_ms


def fade_out_sndp(blob: bytes, fade_s: float) -> bytes:
    """Apply a smooth cosine fade-out to the tail of an SNDP VAG and re-encode cleanly."""
    sr, samples = decode_sndp_vag(blob)
    fade_n = min(len(samples), round(fade_s * sr))
    if fade_n > 0:
        t = np.linspace(0.0, np.pi, fade_n, dtype=np.float64)
        env = 0.5 * (1.0 + np.cos(t))
        samples = samples.copy()
        samples[-fade_n:] *= env
    adpcm = encode_vag_adpcm(samples)
    hdr = bytearray(blob[:0x40])
    struct.pack_into(">I", hdr, 0x14, len(adpcm))
    struct.pack_into(">II", hdr, 0x18, 0, 0)
    res = bytes(hdr) + adpcm
    if len(res) % 16:
        res += b"\x00" * (16 - (len(res) % 16))
    return res


def _presence_boost(samples: np.ndarray, sr: int, cutoff_hz: float = 1800.0, amount: float = 0.45) -> np.ndarray:
    """Gentle 1-pole high-shelf presence lift so energy charge cuts cleanly through battle BGM."""
    alpha = 1.0 - np.exp(-2.0 * np.pi * cutoff_hz / float(sr))
    lp = np.empty_like(samples)
    y = 0.0
    for i, x in enumerate(samples):
        y += alpha * (x - y)
        lp[i] = y
    return samples + amount * (samples - lp)


def _master_sndp(
    blob: bytes,
    drive: float,
    ceiling_dbfs: float,
    fade_s: float = 0.0,
    presence: bool = False,
    pad_ms: float = 0.0,
) -> tuple[bytes, float, dict]:
    """Decode SNDP VAG, apply optional presence EQ + smooth tanh soft-clipping to raise RMS
    without hard clipping, re-encode to PS-ADPCM, and optionally prepend bit-exact silence blocks."""
    sr, samples = decode_sndp_vag(blob)

    def _rms_peak(arr: np.ndarray) -> tuple[float, float]:
        nz = arr[np.abs(arr) > 10.0]
        if len(nz) == 0:
            nz = arr
        pk = float(np.max(np.abs(arr))) if len(arr) else 0.0
        rm = float(np.sqrt(np.mean(nz * nz))) if len(nz) else 0.0
        pk_db = 20.0 * np.log10(pk / 32768.0) if pk > 0 else -120.0
        rm_db = 20.0 * np.log10(rm / 32768.0) if rm > 0 else -120.0
        return round(float(rm_db), 2), round(float(pk_db), 2)

    rms_before, peak_before = _rms_peak(samples)
    work = samples.astype(np.float64, copy=True)
    if presence:
        work = _presence_boost(work, sr, cutoff_hz=1800.0, amount=0.45)

    # Normalize peak to full scale first, then apply smooth tanh saturation to lift RMS cleanly.
    peak = float(np.max(np.abs(work))) if len(work) else 0.0
    ceil_lin = (10.0 ** (ceiling_dbfs / 20.0)) * 32767.0
    if peak > 0.0:
        norm = work / peak
        sat = np.tanh(norm * drive) / np.tanh(drive)
        work = sat * ceil_lin

    if fade_s > 0.0:
        fade_n = min(len(work), round(fade_s * sr))
        if fade_n > 0:
            t = np.linspace(0.0, np.pi, fade_n, dtype=np.float64)
            work[-fade_n:] *= 0.5 * (1.0 + np.cos(t))

    adpcm = encode_vag_adpcm(work)
    hdr = bytearray(blob[:0x40])
    struct.pack_into(">I", hdr, 0x14, len(adpcm))
    struct.pack_into(">II", hdr, 0x18, 0, 0)
    res = bytes(hdr) + adpcm
    if len(res) % 16:
        res += b"\x00" * (16 - (len(res) % 16))

    actual_ms = 0.0
    if pad_ms > 0.0:
        res, actual_ms = prepend_adpcm_silence(res, pad_ms)

    # Measure final decoded round-trip RMS/peak
    _, recon = decode_sndp_vag(res)
    rms_after, peak_after = _rms_peak(recon)
    stats = {
        "rms_before": rms_before,
        "peak_before": peak_before,
        "rms_after": rms_after,
        "peak_after": peak_after,
    }
    return res, actual_ms, stats


def build_naga_attack_sfx(
    vfs_root: Path,
    entries: list[tuple[int, str, int, int]],
    preview_wav: Path | None = None,
) -> tuple[dict[int, bytes], dict]:
    """Build synchronized & presence-mastered 5491.bin (g_00dra.pas) and 5537.bin (gbk_com.pas)."""
    arc = vfs_root / "PS3_GAME" / "USRDIR" / "D00.ARC"
    for idx, expected in SFX_NAMES.items():
        if idx >= len(entries) or entries[idx][1] != expected:
            raise ValueError(f"Unexpected D00 SFX entry {idx}: expected {expected}")

    h5491, n5491, b5491 = parse_par_entries(read_d00_entry(arc, entries, 5491))
    h5537, n5537, b5537 = parse_par_entries(read_d00_entry(arc, entries, 5537))

    _, _, b5527 = parse_par_entries(read_d00_entry(arc, entries, 5527))
    _, _, b5511 = parse_par_entries(read_d00_entry(arc, entries, 5511))
    _, _, b5499 = parse_par_entries(read_d00_entry(arc, entries, 5499))

    def _stamp_name(new_blob: bytes, orig_slot: bytes) -> bytes:
        hdr = bytearray(new_blob[:0x40])
        hdr[0x20:0x40] = orig_slot[0x20:0x40]
        return bytes(hdr) + new_blob[0x40:]

    # 1. Roar (se1301 -> 5491[1]): +4..+5 dB RMS, -0.5 dBFS ceiling, 500 ms tail fade-out
    roar_blob, _, roar_stats = _master_sndp(
        b5527[1], drive=2.6, ceiling_dbfs=-0.5, fade_s=ROAR_FADEOUT_S, presence=False, pad_ms=0.0
    )
    b5491[1] = _stamp_name(roar_blob, b5491[1])

    # 2. Charge (se1247 -> 5537[47] AND se1207 -> 5537[7]): +6..+8 dB RMS, presence lift, -0.3 dBFS ceiling
    charge_blob, charge_pad_ms, charge_stats = _master_sndp(
        b5511[4], drive=3.6, ceiling_dbfs=-0.3, fade_s=0.0, presence=True, pad_ms=0.0
    )
    b5537[47] = _stamp_name(charge_blob, b5537[47])
    b5537[7] = _stamp_name(charge_blob, b5537[7])

    # 3. Beam (se1242 -> 5537[42] AND se1208 -> 5537[8]): +6..+8 dB RMS, -0.3 dBFS ceiling, +450 ms pad
    beam_blob, beam_pad_ms, beam_stats = _master_sndp(
        b5499[13], drive=3.4, ceiling_dbfs=-0.3, fade_s=0.0, presence=False, pad_ms=BEAM_PAD_MS
    )
    b5537[42] = _stamp_name(beam_blob, b5537[42])
    b5537[8] = _stamp_name(beam_blob, b5537[8])

    out_5491 = build_par_archive(h5491, n5491, b5491)
    out_5537 = build_par_archive(h5537, n5537, b5537)

    if preview_wav is not None:
        sr = 44100
        mix = np.zeros(int(4.20 * sr), dtype=np.float64)
        for t_trig, blob in (
            (ROAR_TRIGGER_S, b5491[1]),
            (CHARGE_TRIGGER_S, b5537[47]),
            (BEAM_TRIGGER_S, b5537[42]),
        ):
            _, arr = decode_sndp_vag(blob)
            start = round(t_trig * sr)
            end = min(len(mix), start + len(arr))
            if end > start:
                mix[start:end] += arr[: end - start]
        mix = mix[: int(4.00 * sr)]
        peak = float(np.max(np.abs(mix))) if len(mix) else 0.0
        if peak > 0.0:
            mix = mix * ((10.0 ** (-1.0 / 20.0)) * 32767.0 / peak)
        pcm = np.clip(np.round(mix), -32768, 32767).astype("<i2")
        preview_wav.parent.mkdir(parents=True, exist_ok=True)
        with wave.open(str(preview_wav), "wb") as wf:
            wf.setnchannels(1)
            wf.setsampwidth(2)
            wf.setframerate(sr)
            wf.writeframes(pcm.tobytes())

    meta = {
        "roar": {"se": "se1301", "dst": ["5491[1]"], "src": "5527[1]", "t_trigger_s": ROAR_TRIGGER_S, "pad_ms": 0.0, "fadeout_s": ROAR_FADEOUT_S, **roar_stats},
        "charge": {"se": "se1247/se1207", "dst": ["5537[47]", "5537[7]"], "src": "5511[4]", "t_trigger_s": CHARGE_TRIGGER_S, "pad_ms": round(charge_pad_ms, 2), **charge_stats},
        "beam": {"se": "se1242/se1208", "dst": ["5537[42]", "5537[8]"], "src": "5499[13]", "t_trigger_s": BEAM_TRIGGER_S, "pad_ms": round(beam_pad_ms, 2), **beam_stats},
    }
    return {5491: out_5491, 5537: out_5537}, meta
