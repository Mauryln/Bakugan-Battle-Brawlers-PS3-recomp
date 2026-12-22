"""Retone the male protagonist battle voice banks for the female MC mod.

Reads the seven PAL sound/<language>/gv_hero.pas banks from D00, applies a
duration-exact pitch/formant transform and writes native PAR/SNDP banks under
mods/female-mc/work. No source game file is modified.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import math
import struct
import wave
from pathlib import Path

import numpy as np

from build_naga_assets import decompress_segs, parse_d00_bin, read_d00_entry

ROOT = Path(__file__).resolve().parent.parent
LANGUAGES = ("english", "german", "french", "spanish", "italian", "dutch", "swedish")
CLIP_ORDER = (
    "VO_BATTLE_AB_HERO.vag",
    "VO_BATTLE_CB_HERO.vag",
    "VO_BATTLE_FO_HERO.vag",
    "VO_BATTLE_GS_HERO.vag",
)
COEFFS = ((0, 0), (60, 0), (115, -52), (98, -55), (122, -60))


def u32(data: bytes, offset: int) -> int:
    return struct.unpack_from(">I", data, offset)[0]


def parse_bank(raw: bytes) -> list[dict]:
    if raw[:4] != b"PAR\x02" or u32(raw, 4) != 2 or raw[12:16] != b"\x02\x00\x00\x00":
        raise ValueError("Unsupported PAR voice bank header")
    count = u32(raw, 8)
    if count != 4:
        raise ValueError(f"Expected 4 hero clips, got {count}")
    offsets = list(struct.unpack_from(f">{count}I", raw, 16))
    if offsets[0] != 0x100:
        raise ValueError("Expected the PAL hero PAR data offset")
    ends = offsets[1:] + [len(raw)]
    clips = []
    for index, (start, end) in enumerate(zip(offsets, ends)):
        if start % 0x80 or (end - start) % 0x80:
            raise ValueError("Hero PAR entries are not 0x80 aligned")
        name = raw[0x20 + index * 32:0x20 + (index + 1) * 32].split(b"\0", 1)[0].decode("ascii")
        if name != CLIP_ORDER[index]:
            raise ValueError(f"Unexpected clip name {name!r}")
        block = raw[start:end]
        if block[:4] != b"SNDP":
            raise ValueError(f"{name} is not SNDP")
        zero, flags1, flags2, rate, data_bytes, zero2, zero3 = struct.unpack_from(">7I", block, 4)
        if (zero, flags1, flags2, zero2, zero3) != (0, 0x10000, 0x10000, 0, 0):
            raise ValueError(f"Unsupported SNDP header in {name}")
        if rate not in (32000, 44100) or data_bytes % 16 or 48 + data_bytes > len(block):
            raise ValueError(f"Invalid SNDP payload in {name}")
        tail = block[48 + data_bytes:]
        if len(tail) % 16 or any(tail):
            raise ValueError(f"Invalid SNDP padding in {name}")
        snd_name = block[32:48].split(b"\0", 1)[0].decode("ascii")
        if snd_name != name[:16]:
            raise ValueError(f"SNDP clip name mismatch: {snd_name!r}")
        clips.append({
            "name": name, "start": start, "end": end, "rate": rate,
            "data_bytes": data_bytes, "data_offset": start + 48,
            "payload": block[48:48 + data_bytes],
            "flags": bytes(block[48 + i + 1] for i in range(0, data_bytes, 16)),
        })
    return clips


def decode_adpcm(data: bytes) -> np.ndarray:
    if len(data) % 16:
        raise ValueError("ADPCM stream is not 16-byte aligned")
    output = np.empty((len(data) // 16) * 28, dtype=np.int16)
    prev = older = 0
    pos = 0
    for block in range(len(data) // 16):
        offset = block * 16
        predictor, shift = divmod(data[offset], 16)
        if predictor > 4 or shift > 12:
            raise ValueError(f"Invalid ADPCM block header {data[offset]:#x}")
        a, b = COEFFS[predictor]
        for byte in data[offset + 2:offset + 16]:
            for nibble in (byte & 15, byte >> 4):
                value = (((nibble ^ 8) - 8) << 12) >> shift
                value += (prev * a + older * b + 32) >> 6
                older, prev = prev, max(-32768, min(32767, value))
                output[pos] = prev
                pos += 1
    return output


def _ideal_shifts(target: list[int], predictor: int, prev: int, older: int) -> tuple[int, ...]:
    a, b = COEFFS[predictor]
    p0, p1 = prev, older
    residual = 0
    for value in target:
        prediction = (p0 * a + p1 * b + 32) >> 6
        residual = max(residual, abs(value - prediction))
        p1, p0 = p0, value
    if residual <= 1:
        return (0,)
    center = int(round(math.log2(30720.0 / residual)))
    center = max(0, min(12, center))
    return tuple(sorted({max(0, min(12, center + delta)) for delta in (-1, 0, 1)}))


def _quantize_block(target: list[int], predictor: int, shift: int, prev: int, older: int) -> tuple[int, bytes, int, int]:
    a, b = COEFFS[predictor]
    step = 4096 >> shift
    p0, p1 = prev, older
    nibbles = bytearray(14)
    error = 0
    for index, value in enumerate(target):
        prediction = (p0 * a + p1 * b + 32) >> 6
        difference = value - prediction
        code = (difference + (step >> 1)) // step
        code = max(-8, min(7, code))
        best_code = code
        best_decoded = 0
        best_error = 1 << 60
        for candidate in (code - 1, code, code + 1):
            if candidate < -8 or candidate > 7:
                continue
            decoded = ((candidate << 12) >> shift) + prediction
            decoded = max(-32768, min(32767, decoded))
            delta = abs(decoded - value)
            if delta < best_error:
                best_error = delta
                best_code = candidate
                best_decoded = decoded
        error += best_error * best_error
        p1, p0 = p0, best_decoded
        nibble = best_code & 15
        if index % 2 == 0:
            nibbles[index // 2] = nibble
        else:
            nibbles[index // 2] |= nibble << 4
    return error, bytes(nibbles), p0, p1


def encode_adpcm(samples: np.ndarray, flags: bytes) -> bytes:
    if len(samples) % 28 or len(samples) // 28 != len(flags):
        raise ValueError("Sample/flag block mismatch")
    output = bytearray()
    prev = older = 0
    for block in range(len(flags)):
        values = [int(v) for v in samples[block * 28:(block + 1) * 28]]
        if max(abs(v) for v in values) <= 1:
            output.extend((0, flags[block], *([0] * 14)))
            prev = older = 0
            continue
        ranked = []
        for predictor in range(5):
            a, b = COEFFS[predictor]
            p0, p1 = prev, older
            error = 0
            for value in values:
                prediction = (p0 * a + p1 * b + 32) >> 6
                error += (value - prediction) ** 2
                p1, p0 = p0, value
            ranked.append((error, predictor))
        ranked.sort()
        best = None
        for _, predictor in ranked[:2]:
            for shift in _ideal_shifts(values, predictor, prev, older):
                error, nibbles, new_prev, new_older = _quantize_block(values, predictor, shift, prev, older)
                if best is None or error < best[0]:
                    best = (error, (predictor << 4) | shift, nibbles, new_prev, new_older)
        _, header, nibbles, prev, older = best
        output.extend((header, flags[block]))
        output.extend(nibbles)
    return bytes(output)


def resample_ratio(samples: np.ndarray, ratio: float) -> np.ndarray:
    length = len(samples)
    count = max(1, int(round(length / ratio)))
    positions = np.arange(count, dtype=np.float64) * ratio
    first = np.floor(positions).astype(np.int64)
    taps = 8
    offsets = np.arange(-taps + 1, taps + 1)
    indices = first[:, None] + offsets[None, :]
    distance = positions[:, None] - indices
    weights = np.sinc(distance) * np.sinc(distance / taps)
    weights[np.abs(distance) >= taps] = 0.0
    weights /= weights.sum(axis=1, keepdims=True)
    valid = (indices >= 0) & (indices < length)
    values = np.where(valid, samples[np.clip(indices, 0, length - 1)], 0.0)
    return np.sum(values * weights, axis=1)


def wsola_stretch(samples: np.ndarray, output_length: int, rate: int) -> np.ndarray:
    stretch = output_length / len(samples)
    frame = 2 * max(64, int(round(0.016 * rate)))
    hop = frame // 2
    window = 0.5 - 0.5 * np.cos(2 * np.pi * np.arange(frame) / frame)
    search = max(16, int(round(0.008 * rate)))
    padded = np.concatenate([samples, np.zeros(frame + 2 * search + hop)])
    output = np.zeros(output_length + frame)
    norm = np.zeros_like(output)
    previous = 0
    index = 0
    output_pos = 0
    while output_pos < output_length:
        ideal = int(round(output_pos / stretch))
        if index == 0:
            position = 0
        else:
            guide = padded[previous + hop:previous + hop + hop]
            low = max(0, ideal - search)
            high = min(len(padded) - frame, ideal + search)
            if high < low:
                position = max(0, min(len(padded) - frame, ideal))
            else:
                segment = padded[low:high + hop]
                candidates = np.lib.stride_tricks.sliding_window_view(segment, hop)[:high - low + 1]
                dots = candidates @ guide
                energy = np.einsum("ij,ij->i", candidates, candidates)
                correlation = dots / np.sqrt(energy * (guide @ guide) + 1e-12)
                position = low + int(np.argmax(correlation))
        output[output_pos:output_pos + frame] += padded[position:position + frame] * window
        norm[output_pos:output_pos + frame] += window
        previous = position
        index += 1
        output_pos += hop
    result = np.zeros(output_length)
    valid = norm[:output_length] > 1e-9
    result[valid] = output[:output_length][valid] / norm[:output_length][valid]
    return result


def warp_formants(samples: np.ndarray, rate: int, ratio: float) -> np.ndarray:
    if abs(ratio - 1.0) < 1e-6:
        return samples.copy()
    frame = 1024 if rate <= 32000 else 2048
    hop = frame // 4
    window = 0.5 - 0.5 * np.cos(2 * np.pi * np.arange(frame) / frame)
    padding = frame
    padded = np.concatenate([np.zeros(padding), samples, np.zeros(padding + frame)])
    count = 1 + (len(padded) - frame) // hop
    indices = np.arange(frame)[None, :] + hop * np.arange(count)[:, None]
    frames = padded[indices] * window[None, :]
    spectrum = np.fft.rfft(frames, axis=1)
    log_magnitude = np.log(np.maximum(np.abs(spectrum), 1e-12))
    cepstrum = np.fft.irfft(log_magnitude, n=frame, axis=1)
    lifter = np.zeros(frame)
    cutoff = max(8, int(round(rate / 500)))
    lifter[:cutoff + 1] = 1.0
    lifter[frame - cutoff:] = 1.0
    envelope = np.fft.rfft(cepstrum * lifter[None, :], axis=1).real
    bins = np.arange(envelope.shape[1], dtype=np.float64)
    source = bins / ratio
    lower = np.clip(np.floor(source).astype(np.int64), 0, envelope.shape[1] - 1)
    upper = np.clip(lower + 1, 0, envelope.shape[1] - 1)
    fraction = np.clip(source - np.floor(source), 0.0, 1.0)
    warped = envelope[:, lower] * (1.0 - fraction)[None, :] + envelope[:, upper] * fraction[None, :]
    gain = np.exp(np.clip(warped - envelope, -2.5, 2.5))
    spectrum *= gain
    filtered = np.fft.irfft(spectrum, n=frame, axis=1) * window[None, :]
    output = np.zeros(len(padded))
    norm = np.zeros(len(padded))
    for index in range(count):
        start = index * hop
        output[start:start + frame] += filtered[index]
        norm[start:start + frame] += window * window
    valid = norm > 1e-9
    output[valid] /= norm[valid]
    return output[padding:padding + len(samples)]


def normalize_and_limit(samples: np.ndarray, reference: np.ndarray, rate: int, ceiling_db: float) -> np.ndarray:
    result = samples - np.mean(samples)
    original = reference - np.mean(reference)
    output_rms = math.sqrt(float(np.mean(result * result)))
    reference_rms = math.sqrt(float(np.mean(original * original)))
    if output_rms > 1e-9 and reference_rms > 1e-9:
        result *= reference_rms / output_rms
    ceiling = 10.0 ** (ceiling_db / 20.0)
    magnitude = np.abs(result)
    if float(magnitude.max(initial=0.0)) <= ceiling:
        return result
    radius = max(1, int(round(0.002 * rate)))
    required = np.minimum(1.0, ceiling / np.maximum(magnitude, 1e-12))
    padded = np.pad(required, (radius, radius), mode="edge")
    minimum = np.lib.stride_tricks.sliding_window_view(padded, 2 * radius + 1).min(axis=1)
    kernel = np.hanning(2 * radius + 1)
    kernel /= kernel.sum()
    gain = np.convolve(np.pad(minimum, (radius, radius), mode="edge"), kernel, mode="valid")
    return result * np.minimum(gain, 1.0)


def transform_voice(samples: np.ndarray, rate: int, pitch_semitones: float, formant_ratio: float,
                    ceiling_db: float) -> np.ndarray:
    source = samples.astype(np.float64) / 32768.0
    pitch_ratio = 2.0 ** (pitch_semitones / 12.0)
    shifted = resample_ratio(source, pitch_ratio)
    stretched = wsola_stretch(shifted, len(source), rate)
    relative_formant = formant_ratio / pitch_ratio
    if abs(relative_formant - 1.0) >= 1e-6:
        stretched = warp_formants(stretched, rate, relative_formant)
    result = normalize_and_limit(stretched, source, rate, ceiling_db)
    leading = 0
    while leading < len(source) and source[leading] == 0.0:
        leading += 1
    if leading >= 28:
        result[:28] = 0.0
    return result


def save_wave(path: Path, rate: int, samples: np.ndarray) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(path), "wb") as output:
        output.setparams((1, 2, rate, 0, "NONE", ""))
        output.writeframes(samples.astype("<i2").tobytes())


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--usrdir", type=Path, default=ROOT / "game/PS3_GAME/USRDIR")
    parser.add_argument("--out", type=Path, default=ROOT / "mods/female-mc/work/voices")
    parser.add_argument("--analysis", type=Path, default=ROOT / "analysis/female_mc/voices")
    parser.add_argument("--pitch-semitones", type=float, default=4.0)
    parser.add_argument("--formant-ratio", type=float, default=1.15)
    parser.add_argument("--ceiling-db", type=float, default=-1.0)
    args = parser.parse_args()

    entries = parse_d00_bin(args.usrdir / "D00.BIN")
    arc = args.usrdir / "D00.ARC"
    by_path = {name: (index, name) for index, name, _, _ in entries}
    manifest = {
        "format": "PAR v2 / SNDP PS-ADPCM mono",
        "parameters": {
            "pitch_semitones": args.pitch_semitones,
            "pitch_ratio": 2.0 ** (args.pitch_semitones / 12.0),
            "formant_ratio": args.formant_ratio,
            "ceiling_db": args.ceiling_db,
        },
        "languages": [],
        "clips": [],
        "total_clips": 0,
        "total_bytes": 0,
    }
    ceiling = 10.0 ** (args.ceiling_db / 20.0)
    ceiling_int = int(math.floor(32767.0 * ceiling))

    for language in LANGUAGES:
        path = f"sound/{language}/gv_hero.pas"
        if path not in by_path:
            raise ValueError(f"Missing {path} in D00")
        index, _ = by_path[path]
        packed = read_d00_entry(arc, entries, index)
        raw = decompress_segs(packed) if packed.startswith(b"segs") else packed
        clips = parse_bank(raw)
        output = bytearray(raw)
        language_record = {"language": language, "d00_id": index, "path": path, "bytes": len(raw),
                           "sha256": hashlib.sha256(raw).hexdigest(), "clips": []}
        for clip_index, clip in enumerate(clips):
            decoded = decode_adpcm(clip["payload"])
            transformed = transform_voice(decoded, clip["rate"], args.pitch_semitones,
                                          args.formant_ratio, args.ceiling_db)
            target = np.clip(np.rint(transformed * 32768.0), -32767, 32767).astype(np.int16)
            encoded = encode_adpcm(target, clip["flags"])
            roundtrip = decode_adpcm(encoded)
            for _ in range(8):
                peak = int(np.max(np.abs(roundtrip.astype(np.int32))))
                if peak <= ceiling_int:
                    break
                scale = (ceiling_int - 1) / peak * 0.995
                target = np.clip(np.rint(target.astype(np.float64) * scale), -32767, 32767).astype(np.int16)
                encoded = encode_adpcm(target, clip["flags"])
                roundtrip = decode_adpcm(encoded)
            if int(np.max(np.abs(roundtrip.astype(np.int32)))) > ceiling_int:
                raise ValueError(f"Peak ceiling not reached in {clip['name']}")
            if len(encoded) != clip["data_bytes"]:
                raise ValueError("ADPCM byte count changed")
            if bytes(encoded[i] for i in range(1, len(encoded), 16)) != clip["flags"]:
                raise ValueError("ADPCM block flags changed")
            output[clip["data_offset"]:clip["data_offset"] + clip["data_bytes"]] = encoded
            if len(roundtrip) != len(decoded):
                raise ValueError("Decoded sample count changed")
            target_float = target.astype(np.float64)
            error = target_float - roundtrip.astype(np.float64)
            signal_power = float(np.mean(target_float * target_float))
            error_power = float(np.mean(error * error))
            snr = 10.0 * math.log10(signal_power / max(error_power, 1e-12)) if signal_power else 0.0
            clip_record = {
                "name": clip["name"],
                "rate": clip["rate"],
                "samples": len(decoded),
                "blocks": len(clip["flags"]),
                "data_bytes": clip["data_bytes"],
                "duration_s": round(len(decoded) / clip["rate"], 6),
                "peak_before": int(np.max(np.abs(decoded.astype(np.int32)))),
                "peak_after": int(np.max(np.abs(roundtrip.astype(np.int32)))),
                "adpcm_snr_db": round(snr, 2),
                "source_sha256": hashlib.sha256(clip["payload"]).hexdigest(),
                "output_sha256": hashlib.sha256(encoded).hexdigest(),
            }
            language_record["clips"].append(clip_record)
            manifest["clips"].append({"language": language, **clip_record})
            manifest["total_clips"] += 1
            stem = f"{language}_{clip['name'].removeprefix('VO_BATTLE_').removesuffix('_HERO.vag')}"
            save_wave(args.analysis / f"{stem}_before.wav", clip["rate"], decoded)
            save_wave(args.analysis / f"{stem}_after.wav", clip["rate"], roundtrip)
        target_path = args.out / language / "gv_hero.pas"
        target_path.parent.mkdir(parents=True, exist_ok=True)
        target_path.write_bytes(bytes(output))
        language_record["output_sha256"] = hashlib.sha256(output).hexdigest()
        language_record["output_bytes"] = len(output)
        manifest["languages"].append(language_record)
        manifest["total_bytes"] += len(output)
        peak = max(c["peak_after"] for c in language_record["clips"])
        print(f"{language}: {len(raw)} bytes, 4 clips, peak {peak}, sha256 {language_record['output_sha256'][:16]}")

    manifest_path = args.out / "manifest.json"
    manifest_path.parent.mkdir(parents=True, exist_ok=True)
    manifest_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"Wrote {manifest['total_clips']} clips in {len(manifest['languages'])} banks ({manifest['total_bytes']} bytes)")


if __name__ == "__main__":
    main()
