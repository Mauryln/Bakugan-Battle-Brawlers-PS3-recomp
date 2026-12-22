"""Validate the processed female MC hero voice banks offline."""
from __future__ import annotations

import argparse
import hashlib
import json
import math
import wave
from pathlib import Path

import numpy as np

from build_female_mc_voices import (
    LANGUAGES,
    decode_adpcm,
    parse_bank,
    parse_d00_bin,
    read_d00_entry,
)

ROOT = Path(__file__).resolve().parent.parent


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--usrdir", type=Path, default=ROOT / "game/PS3_GAME/USRDIR")
    parser.add_argument("--work", type=Path, default=ROOT / "mods/female-mc/work/voices")
    parser.add_argument("--analysis", type=Path, default=ROOT / "analysis/female_mc/voices")
    args = parser.parse_args()

    manifest = json.loads((args.work / "manifest.json").read_text(encoding="utf-8"))
    if [item["language"] for item in manifest["languages"]] != list(LANGUAGES):
        raise ValueError("Manifest language order mismatch")
    if manifest["total_clips"] != 28:
        raise ValueError("Expected 28 clips")
    ceiling = int(math.floor(32767.0 * 10.0 ** (manifest["parameters"]["ceiling_db"] / 20.0)))
    entries = parse_d00_bin(args.usrdir / "D00.BIN")
    arc = args.usrdir / "D00.ARC"
    by_path = {name: index for index, name, _, _ in entries}
    clip_count = 0
    wav_count = 0
    for language in manifest["languages"]:
        name = language["language"]
        index = by_path[language["path"]]
        if index != language["d00_id"]:
            raise ValueError(f"{name}: D00 index mismatch")
        packed = read_d00_entry(arc, entries, index)
        raw = packed
        original_clips = parse_bank(raw)
        if hashlib.sha256(raw).hexdigest() != language["sha256"]:
            raise ValueError(f"{name}: source bytes changed")
        output_path = args.work / name / "gv_hero.pas"
        output = output_path.read_bytes()
        if len(output) != len(raw):
            raise ValueError(f"{name}: bank size changed")
        if hashlib.sha256(output).hexdigest() != language["output_sha256"]:
            raise ValueError(f"{name}: output hash mismatch")
        protected = bytearray(b"\x01") * len(raw)
        processed = parse_bank(output)
        for original, changed, meta in zip(original_clips, processed, language["clips"]):
            start = original["data_offset"]
            end = start + original["data_bytes"]
            protected[start:end] = b"\x00" * original["data_bytes"]
            payload = changed["payload"]
            if len(payload) != original["data_bytes"]:
                raise ValueError(f"{name}/{original['name']}: payload size changed")
            if bytes(payload[i] for i in range(1, len(payload), 16)) != original["flags"]:
                raise ValueError(f"{name}/{original['name']}: block flags changed")
            before = decode_adpcm(original["payload"])
            after = decode_adpcm(payload)
            if len(before) != len(after) or len(after) != meta["samples"]:
                raise ValueError(f"{name}/{original['name']}: sample count changed")
            if any(after[:28]):
                raise ValueError(f"{name}/{original['name']}: initial silent block changed")
            peak = int(np.max(np.abs(after.astype(np.int32))))
            if peak > ceiling or peak != meta["peak_after"]:
                raise ValueError(f"{name}/{original['name']}: peak violation {peak} > {ceiling}")
            if hashlib.sha256(payload).hexdigest() != meta["output_sha256"]:
                raise ValueError(f"{name}/{original['name']}: payload hash mismatch")
            if hashlib.sha256(original["payload"]).hexdigest() != meta["source_sha256"]:
                raise ValueError(f"{name}/{original['name']}: source payload hash mismatch")
            if payload == original["payload"]:
                raise ValueError(f"{name}/{original['name']}: payload was not transformed")
            stem = f"{name}_{original['name'].removeprefix('VO_BATTLE_').removesuffix('_HERO.vag')}"
            for suffix in ("before", "after"):
                wav_path = args.analysis / f"{stem}_{suffix}.wav"
                with wave.open(str(wav_path), "rb") as audio:
                    if (audio.getnchannels(), audio.getsampwidth(), audio.getframerate()) != (1, 2, original["rate"]):
                        raise ValueError(f"{wav_path.name}: WAV parameters mismatch")
                    if audio.getnframes() != len(before):
                        raise ValueError(f"{wav_path.name}: WAV frame count mismatch")
                    data = np.frombuffer(audio.readframes(audio.getnframes()), dtype="<i2")
                expected = before if suffix == "before" else after
                if not np.array_equal(data, expected):
                    raise ValueError(f"{wav_path.name}: WAV samples mismatch")
                wav_count += 1
            clip_count += 1
        for position, mask in enumerate(protected):
            if mask and output[position] != raw[position]:
                raise ValueError(f"{name}: byte outside ADPCM payload changed at {position:#x}")
    if clip_count != 28 or wav_count != 56:
        raise ValueError("Unexpected clip or WAV count")
    print(f"PASS: {clip_count} hero clips in {len(manifest['languages'])} banks; "
          f"{wav_count} comparison WAVs; ceiling {ceiling}")


if __name__ == "__main__":
    main()
