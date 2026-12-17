#!/usr/bin/env python3
"""Unit tests for tools/build_ds_music_mod.py (synthetic ADX v4, SNDP .PAST, and mapping)."""

from __future__ import annotations

import pathlib
import struct
import tempfile
import unittest

import numpy as np

from build_ds_music_mod import (
    DS_TO_PS3_MAP,
    PS3_SAMPLE_RATE,
    SNDP_HEADER_SIZE,
    apply_loop_crossfade,
    decode_adx,
    encode_sndp_past,
    parse_adx_header,
    resample_audio,
    verify_past_file,
)


def make_synthetic_adx_v4(
    sample_rate: int = 24546,
    n_blocks: int = 8,
    channels: int = 2,
    loop_start: int = 32,
    loop_end: int = 256,
) -> bytes:
    total_samples = n_blocks * 32
    # v4 header: 0x14 base + 0x0C v4 pad + 0x04 loop count + 0x14 loop entry + 6 "(c)CRI"
    c_off = 0x3C
    hdr = bytearray(c_off + 4)
    struct.pack_into(
        ">HHBBBBIIHBB",
        hdr,
        0,
        0x8000,
        c_off,
        3,
        18,
        4,
        channels,
        sample_rate,
        total_samples,
        500,
        4,
        0,
    )
    struct.pack_into(">HH", hdr, 0x20, 0, 1)  # 1 loop entry
    struct.pack_into(">HHIIII", hdr, 0x24, 0, 1, loop_start, c_off + 4, loop_end, c_off + 4 + n_blocks * 18 * channels)
    hdr[c_off - 2 : c_off + 4] = b"(c)CRI"

    body = bytearray()
    for b in range(n_blocks):
        for ch in range(channels):
            # scale = 256 (stored as 255), alternating +3/-3 nibbles for non-zero waveform
            body.extend(struct.pack(">H", 255))
            pattern = 0x3D if ((b + ch) % 2 == 0) else 0xD3
            body.extend(bytes([pattern] * 16))
    return bytes(hdr) + bytes(body)


class DsMusicModTests(unittest.TestCase):
    def test_adx_v4_header_and_decode(self) -> None:
        blob = make_synthetic_adx_v4(n_blocks=6, channels=2, loop_start=32, loop_end=192)
        hdr = parse_adx_header(blob)
        self.assertEqual(hdr.sample_rate, 24546)
        self.assertEqual(hdr.channels, 2)
        self.assertEqual(hdr.total_samples, 192)
        self.assertTrue(hdr.loop_enabled)
        self.assertEqual(hdr.loop_start_sample, 32)
        self.assertEqual(hdr.loop_end_sample, 192)

        audio, _ = decode_adx(blob)
        self.assertEqual(audio.shape, (192, 2))
        self.assertGreater(float(np.max(np.abs(audio))), 0.01)

    def test_resample_and_sndp_invariants(self) -> None:
        t = np.linspace(0.0, 0.25, int(24546 * 0.25), endpoint=False, dtype=np.float32)
        tone = np.stack([np.sin(2.0 * np.pi * 440.0 * t), np.cos(2.0 * np.pi * 440.0 * t)], axis=1) * 0.5
        up = resample_audio(tone, 24546, PS3_SAMPLE_RATE)
        self.assertAlmostEqual(len(up), int(round(len(tone) * PS3_SAMPLE_RATE / 24546)), delta=1)

        up = apply_loop_crossfade(up, 512, len(up), fade_samples=32)
        past = encode_sndp_past(up, PS3_SAMPLE_RATE, loop_enabled=True, loop_start_sample=512)
        self.assertEqual(past[:4], b"SNDP")
        self.assertEqual(len(past), SNDP_HEADER_SIZE + len(up) * 4)

        with tempfile.TemporaryDirectory() as td:
            p = pathlib.Path(td) / "B_MENU.PAST"
            p.write_bytes(past)
            ok, reason = verify_past_file(p)
            self.assertTrue(ok, reason)

    def test_issue12_menu_unification_present(self) -> None:
        self.assertIn("B_MENU.PAST", DS_TO_PS3_MAP["bgm0160.adx"])
        self.assertIn("B_MENU_I.PAST", DS_TO_PS3_MAP["bgm0160.adx"])


if __name__ == "__main__":
    unittest.main()
