"""Retone the male protagonist battle voice banks for the female MC mod.

Reads the seven PAL sound/<language>/gv_hero.pas banks from D00, applies a
duration-exact pitch/formant transform and writes native PAR/SNDP banks under
mods/female-mc/work. No source game file is modified.

For external conversion, supply 7 x 4 files as english_AB.wav, spanish_CB.wav,
etc. or english/VO_BATTLE_AB_HERO.wav under --input-wav-dir. Use the exported
*_before.wav files as conversion sources, preserving the original timing.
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


def pitch_median(samples, rate):
    import parselmouth as pm

    sound = pm.Sound(samples.astype(float), rate)
    hz = sound.to_pitch(pitch_floor=85, pitch_ceiling=550).selected_array["frequency"]
    if not np.any(hz > 0):
        raise ValueError("No voiced frames detected")
    return float(np.median(hz[hz > 0]))


def pitch_adjustment(hz, semitones, fixed=False):
    if fixed:
        return semitones
    # Battle cries already have a high fundamental. Taper the amount, not the
    # voiced/unvoiced mix, to avoid pushing those cries up another major third.
    return semitones * float(np.interp(hz, [225, 300, 350], [1., .71, .48]))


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
                    ceiling_db: float, fixed=False) -> np.ndarray:
    source = samples.astype(np.float64) / 32768.0
    import parselmouth as pm
    from parselmouth.praat import call

    median = pitch_median(source, rate)
    target = median * 2**(pitch_adjustment(median, pitch_semitones, fixed)/12)
    # Praat PSOLA uses separate controls for formant scale, median F0,
    # pitch range and duration. Leave the last two at unity.
    sound = call(pm.Sound(source, rate), "Change gender", 85, 550,
                 formant_ratio, target, 1., 1.)
    stretched = sound.values[0]
    if sound.sampling_frequency != rate or abs(len(stretched)-len(source)) > 1:
        raise ValueError("PSOLA altered the sample clock")
    stretched = np.pad(stretched[:len(source)], (0, max(0, len(source)-len(stretched))))
    if not np.isfinite(stretched).all():
        raise ValueError("Invalid PSOLA output")
    result = normalize_and_limit(stretched, source, rate, ceiling_db)
    leading = 0
    while leading < len(source) and source[leading] == 0.0:
        leading += 1
    if leading >= 28:
        result[:28] = 0.0
    return result


def external_sources(directory: Path) -> dict:
    """Check the entire input set before writing any banks."""
    import parselmouth as pm

    sources = {}
    for language in LANGUAGES:
        for name in CLIP_ORDER:
            code = name.split("_")[2]
            paths = (directory / f"{language}_{code}.wav",
                     directory / language / Path(name).with_suffix(".wav"))
            matches = [path for path in paths if path.is_file()]
            if len(matches) != 1:
                raise ValueError(f"Expected exactly one of {paths[0]} or {paths[1]}")
            path = matches[0]
            sound = pm.Sound(str(path))
            mono = sound.values.mean(axis=0)
            if not mono.size or not np.isfinite(mono).all() or np.ptp(mono) < 1e-7:
                raise ValueError(f"Empty, silent or invalid audio: {path}")
            sources[language, name] = (pm.Sound(mono, sound.sampling_frequency), {
                "input_wav": path.relative_to(directory).as_posix(),
                "input_sha256": hashlib.sha256(path.read_bytes()).hexdigest(),
                "input_rate": sound.sampling_frequency,
                "input_samples": len(mono),
                "input_channels": sound.n_channels,
            })
    return sources


def fit_external(sound, reference, rate, ceiling_db):
    import parselmouth as pm

    if sound.sampling_frequency != rate:
        sound = sound.resample(rate, 50)
    values = sound.values[0]
    count = len(reference)
    # Keep the original timing of short conversions. For longer takes remove
    # trailing silence first, then compress time without raising the pitch.
    if len(values) > count:
        active = np.flatnonzero(np.abs(values) > np.max(np.abs(values)) * 1e-4)
        if not len(active):
            raise ValueError("Silent after resampling")
        values = values[:max(count, int(active[-1]) + 1)]
        if len(values) > count:
            values = pm.Sound(values, rate).lengthen(85, 550, count / len(values)).values[0]
    fitted = np.pad(values[:count], (0, max(0, count - len(values))))
    result = normalize_and_limit(fitted, reference.astype(float) / 32768., rate, ceiling_db)
    result[:28] = 0  # native silent PS-ADPCM block
    if not np.isfinite(result).all() or np.ptp(result[28:]) < 1e-7:
        raise ValueError("Invalid or silent fitted WAV")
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
    parser.add_argument("--input-wav-dir", type=Path,
                        help="Import 28 converted WAVs, bypassing pitch and formant processing")
    parser.add_argument("--pitch-semitones", type=float, default=2.8)
    parser.add_argument("--fixed-pitch-shift", action="store_true",
                        help="Apply the full semitone shift even to high battle cries")
    parser.add_argument("--formant-ratio", type=float, default=1.06)
    parser.add_argument("--ceiling-db", type=float, default=-1.0)
    args = parser.parse_args()

    try:
        import parselmouth as pm
    except ImportError:
        parser.error("Use Python 3.12 with numpy and praat-parselmouth==0.4.7")
    try:
        sources = external_sources(args.input_wav_dir) if args.input_wav_dir else {}
    except (ValueError, pm.PraatError) as exc:
        parser.error(str(exc))
    entries = parse_d00_bin(args.usrdir / "D00.BIN")
    arc = args.usrdir / "D00.ARC"
    by_path = {name: (index, name) for index, name, _, _ in entries}
    manifest = {
        "format": "PAR v2 / SNDP PS-ADPCM mono",
        "parameters": {
            "algorithm": "Praat PSOLA / fixed shift" if args.fixed_pitch_shift else "Praat PSOLA / adaptive median F0",
            "parselmouth": pm.__version__,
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
    if sources:
        manifest["parameters"] = {"algorithm": "External WAV / mono resample and duration fit",
                                  "parselmouth": pm.__version__, "ceiling_db": args.ceiling_db}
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
        comparison = []
        for clip in clips:
            decoded = decode_adpcm(clip["payload"])
            if sources:
                sound, metadata = sources[language, clip["name"]]
                transformed = fit_external(sound, decoded, clip["rate"], args.ceiling_db)
            else:
                transformed = transform_voice(decoded, clip["rate"], args.pitch_semitones,
                                              args.formant_ratio, args.ceiling_db, args.fixed_pitch_shift)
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
            if not sources:
                f0 = pitch_median(decoded, clip["rate"])
                metadata = {
                    "f0_before_hz": round(f0, 2),
                    "f0_after_hz": round(pitch_median(roundtrip, clip["rate"]), 2),
                    "target_semitones": round(pitch_adjustment(f0, args.pitch_semitones, args.fixed_pitch_shift), 3),
                }
            clip_record = {
                **metadata,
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
            if language in ("english", "spanish"):
                rate = clip["rate"]
                comparison.extend((decoded, np.zeros(rate // 3, np.int16), roundtrip, np.zeros(rate, np.int16)))
        if comparison:
            save_wave(args.analysis / f"{language}_comparison.wav", rate, np.concatenate(comparison))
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
