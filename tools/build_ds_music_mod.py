#!/usr/bin/env python3
"""Build a non-destructive Nintendo DS soundtrack mod (mods/ds_music/*.PAST)
from the user's own Bakugan: Battle Brawlers NDS ROM.

Decodes CRI ADX v4 tracks from NitroFS (cridata/bgm0000.adx .. bgm0260.adx)
matching the decompiled CRI decoder in tylzars/bakubrawlers (cri_adx_hdrparse.c,
cri_adx_dec.c), resamples cleanly from 24546 Hz to 44100 Hz, preserves exact
sample loop points (with a short seamless loop crossfade), optionally matches
integrated loudness against the user's PS3 .PAST files, and writes valid PS3
SNDP (.PAST) files.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import math
import pathlib
import struct
import sys
from dataclasses import dataclass
from typing import Dict, Iterable, List, Optional, Tuple

import numpy as np

PS3_SAMPLE_RATE = 44100
SNDP_HEADER_SIZE = 0x30

# Verified 1:1 DS -> PS3 BGM/jingle mapping (cross-checked against tylzars/bakubrawlers
# scene callers and temporal envelope correlation at +0.00..+0.03s lag against PS3 .PAST).
# Each entry maps a DS NitroFS ADX filename to one or more PS3 USRDIR/SOUND/*.PAST filenames.
# Note: bgm0160.adx maps to BOTH B_MENU.PAST and B_MENU_I.PAST so the full DS menu loop
# plays across all menus (Issue #12).
DS_TO_PS3_MAP: Dict[str, Tuple[str, ...]] = {
    "bgm0000.adx": ("B_BN_FI.PAST",),       # Pyrus arena
    "bgm0010.adx": ("B_BN_ST.PAST",),       # Standard arena
    "bgm0020.adx": ("B_BN_HI.PAST",),       # Haos arena
    "bgm0030.adx": ("B_BN_LA.PAST",),       # Final battle (Naga / Last)
    "bgm0040.adx": ("B_BN_EA.PAST",),       # Subterra arena
    "bgm0050.adx": ("B_BN_TO.PAST",),       # Tournament battle
    "bgm0060.adx": ("B_BN_TOY.PAST",),      # Toybox / Field 0 arena
    "bgm0070.adx": ("B_BN_UT.PAST",),       # Ultimate / Marduk battle
    "bgm0080.adx": ("B_BN_WA.PAST",),       # Aquos arena
    "bgm0090.adx": ("B_BN_WI.PAST",),       # Ventus arena
    "bgm0100.adx": ("B_BN_YA.PAST",),       # Darkus arena
    "bgm0150.adx": ("B_S_END.PAST",),       # Credits / Ending
    "bgm0160.adx": ("B_MENU.PAST", "B_MENU_I.PAST"),  # Menu (full loop on all menus)
    "bgm0170.adx": ("B_RESULT.PAST",),      # Battle result
    "bgm0180.adx": ("B_S_MAP.PAST",),       # Town map
    "bgm0190.adx": ("B_MYROOM.PAST",),      # My Room
    "bgm0200.adx": ("B_S_PARK.PAST",),      # Park
    "bgm0210.adx": ("B_HIKAE.PAST", "B_TUTO.PAST"),   # Tournament lobby / Tutorial (identical on PS3)
    "bgm0220.adx": ("B_S_SHOP.PAST",),      # Store
    "bgm0230.adx": ("B_TITLE.PAST",),       # Title screen
    "bgm0250.adx": ("J_LOSE.PAST",),        # Defeat jingle
    "bgm0260.adx": ("J_WIN.PAST",),         # Victory jingle
}

# Signed 4-bit nibble lookup matching data_0209e2e4 in cri_adx_dec.c
_NIBBLE_LUT = np.array(
    [0, 1, 2, 3, 4, 5, 6, 7, -8, -7, -6, -5, -4, -3, -2, -1], dtype=np.int32
)


@dataclass(frozen=True)
class AdxHeader:
    copyright_offset: int
    encoding_type: int
    block_size: int
    sample_bitdepth: int
    channels: int
    sample_rate: int
    total_samples: int
    highpass_cutoff: int
    version: int
    flags: int
    loop_enabled: bool
    loop_start_sample: int
    loop_end_sample: int

    @property
    def data_offset(self) -> int:
        return self.copyright_offset + 4


def parse_adx_header(blob: bytes) -> AdxHeader:
    """Parse CRI ADX v3/v4 header matching CriHdrParse in cri_adx_hdrparse.c."""
    if len(blob) < 0x14:
        raise ValueError("ADX buffer too small")
    sig, c_off, enc, bsz, bps, ch, rate, total_samples, hp, ver, flg = struct.unpack_from(
        ">HHBBBBIIHBB", blob, 0
    )
    if sig != 0x8000:
        raise ValueError(f"Invalid ADX signature: {sig:#06x}")
    if enc != 3 or bsz != 18 or bps != 4:
        raise ValueError(
            f"Unsupported ADX format: enc={enc} block_size={bsz} bitdepth={bps}"
        )
    if ch not in (1, 2):
        raise ValueError(f"Unsupported ADX channel count: {ch}")
    if rate == 0:
        raise ValueError("ADX sample rate is zero")
    if c_off + 4 > len(blob):
        raise ValueError("ADX copyright offset exceeds buffer size")

    pos = 0x14 + (0x0C if ver == 4 else 0)
    loop_enabled = False
    loop_start = 0
    loop_end = 0
    if c_off + 4 >= pos + 4 + 0x14:
        _pad, loop_count = struct.unpack_from(">HH", blob, pos)
        if loop_count > 0:
            _lidx, _ltype, ss, _sb, es, _eb = struct.unpack_from(">HHIIII", blob, pos + 4)
            if 0 <= ss < es <= total_samples:
                loop_enabled = True
                loop_start = ss
                loop_end = es

    return AdxHeader(
        copyright_offset=c_off,
        encoding_type=enc,
        block_size=bsz,
        sample_bitdepth=bps,
        channels=ch,
        sample_rate=rate,
        total_samples=total_samples,
        highpass_cutoff=hp,
        version=ver,
        flags=flg,
        loop_enabled=loop_enabled,
        loop_start_sample=loop_start,
        loop_end_sample=loop_end,
    )


def adx_filter_coefs(highpass_cutoff: int, sample_rate: int) -> Tuple[int, int]:
    """Compute fixed-point Q12 2nd-order IIR coefficients for CRI ADX."""
    z = math.cos(2.0 * math.pi * highpass_cutoff / sample_rate)
    a = math.sqrt(2.0) - z
    b = math.sqrt(2.0) - 1.0
    c = (a - math.sqrt((a + b) * (a - b))) / b
    coef1 = int(math.floor(c * 2.0 * 4096.0 + 0.5))
    coef2 = int(math.floor(-(c * c) * 4096.0 + 0.5))
    return coef1, coef2


def decode_adx(blob: bytes) -> Tuple[np.ndarray, AdxHeader]:
    """Decode CRI ADX into float32 array of shape (samples, channels) in [-1, 1]."""
    hdr = parse_adx_header(blob)
    c1, c2 = adx_filter_coefs(hdr.highpass_cutoff, hdr.sample_rate)

    frame_bytes = hdr.block_size * hdr.channels
    avail_blocks = max(0, (len(blob) - hdr.data_offset) // frame_bytes)
    needed_blocks = (hdr.total_samples + 31) // 32
    n_blocks = min(avail_blocks, needed_blocks)

    raw = np.frombuffer(
        blob, dtype=np.uint8, count=n_blocks * frame_bytes, offset=hdr.data_offset
    ).reshape(n_blocks, hdr.channels, hdr.block_size)

    # Extract big-endian 13-bit scales and signed 4-bit nibbles in vectorized NumPy
    hi_scale = raw[:, :, 0].astype(np.int32)
    lo_scale = raw[:, :, 1].astype(np.int32)
    raw_scale = (hi_scale << 8) | lo_scale
    # End marker has bit 15 set (0x8001)
    end_mask = (raw_scale & 0x8000) != 0
    if np.any(end_mask):
        first_end = int(np.argmax(np.any(end_mask, axis=1)))
        raw = raw[:first_end]
        raw_scale = raw_scale[:first_end]
        n_blocks = first_end

    scales = (raw_scale & 0x1FFF) + 1  # shape (n_blocks, ch)
    payload = raw[:, :, 2:]            # shape (n_blocks, ch, 16)
    hi_nib = _NIBBLE_LUT[(payload >> 4) & 0xF]
    lo_nib = _NIBBLE_LUT[payload & 0xF]

    # Interleave hi/lo nibbles into (n_blocks, ch, 32) and multiply by scale
    deltas = np.empty((n_blocks, hdr.channels, 32), dtype=np.int32)
    deltas[:, :, 0::2] = hi_nib
    deltas[:, :, 1::2] = lo_nib
    deltas *= scales[:, :, None]

    # Sequential IIR recurrence per channel (exact int16 saturation as in cri_adx_dec.c)
    total_decoded = n_blocks * 32
    pcm = np.empty((total_decoded, hdr.channels), dtype=np.int16)
    for ch in range(hdr.channels):
        d_flat = deltas[:, ch, :].reshape(-1).tolist()
        out_ch = [0] * total_decoded
        y1 = 0
        y2 = 0
        for i, d in enumerate(d_flat):
            v = d + ((c1 * y1 + c2 * y2) >> 12)
            if v > 32767:
                v = 32767
            elif v < -32768:
                v = -32768
            y2 = y1
            y1 = v
            out_ch[i] = v
        pcm[:, ch] = np.asarray(out_ch, dtype=np.int16)

    pcm = pcm[: hdr.total_samples]
    return pcm.astype(np.float32) / 32768.0, hdr


def resample_audio(
    audio: np.ndarray, src_rate: int, dst_rate: int, taps: int = 16
) -> np.ndarray:
    """Fast windowed-sinc resampler (precomputed 1024-phase Kaiser LUT) for 2D (N, ch) float32."""
    if src_rate == dst_rate or len(audio) == 0:
        return audio.copy()

    n_in, ch = audio.shape
    n_out = max(1, int(round(n_in * dst_rate / src_rate)))
    ratio = src_rate / float(dst_rate)

    # Precompute a 1024-phase windowed-sinc table (1024 x taps) once per call:
    # avoids evaluating Bessel i0() per output sample while preserving full Kaiser-sinc quality.
    n_phases = 1024
    half = taps // 2
    offsets = np.arange(-half + 1, half + 1, dtype=np.float64)
    fracs = np.arange(n_phases, dtype=np.float64) / float(n_phases)
    x = offsets[None, :] - fracs[:, None]
    u = x / float(half)
    beta = 6.0
    i0_beta = float(np.i0(beta))
    inside = np.abs(u) < 1.0
    w = np.zeros_like(x)
    w[inside] = np.i0(beta * np.sqrt(1.0 - u[inside] ** 2)) / i0_beta
    lut = np.sinc(x) * w
    lut /= np.sum(lut, axis=1, keepdims=True)
    lut = lut.astype(np.float32)

    # Pad input once so we can index directly without per-chunk np.clip
    padded = np.pad(audio, ((half - 1, half + 1), (0, 0)), mode="edge")
    out = np.empty((n_out, ch), dtype=np.float32)
    off_i = np.arange(taps, dtype=np.int64)
    chunk = 65536
    for start in range(0, n_out, chunk):
        end = min(n_out, start + chunk)
        pos = np.arange(start, end, dtype=np.float64) * ratio
        base = np.floor(pos).astype(np.int64)
        phase = np.minimum((pos - base) * n_phases, n_phases - 1).astype(np.int64)
        k = lut[phase]  # (M, taps)
        idx = base[:, None] + off_i[None, :]
        for c in range(ch):
            out[start:end, c] = np.einsum("ij,ij->i", padded[idx, c], k)

    return out


def apply_loop_crossfade(
    audio: np.ndarray, loop_start: int, loop_end: int, fade_samples: int = 32
) -> np.ndarray:
    """Apply a tiny equal-power crossfade right before loop_end so looping never clicks."""
    if fade_samples <= 0 or loop_start < fade_samples or loop_end <= loop_start + fade_samples:
        return audio
    out = audio.copy()
    t = np.linspace(0.0, 1.0, fade_samples, dtype=np.float32)[:, None]
    fade_out = np.cos(0.5 * math.pi * t)
    fade_in = np.sin(0.5 * math.pi * t)
    tail = out[loop_end - fade_samples : loop_end]
    pre_loop = out[loop_start - fade_samples : loop_start]
    out[loop_end - fade_samples : loop_end] = tail * fade_out + pre_loop * fade_in
    return out


def measure_rms(audio: np.ndarray) -> float:
    if audio.size == 0:
        return 0.0
    return float(np.sqrt(np.mean(np.square(audio, dtype=np.float64))))


def read_ps3_past_rms(past_path: pathlib.Path) -> Optional[float]:
    if not past_path.is_file():
        return None
    raw = past_path.read_bytes()
    if len(raw) < SNDP_HEADER_SIZE + 4 or raw[:4] != b"SNDP":
        return None
    _magic, _u4, codec, ch, bits, _rate, dsz, _ls, _ll = struct.unpack_from(
        ">4sIIHHIIII", raw, 0
    )
    if codec != 1 or bits != 16 or ch not in (1, 2):
        return None
    count = min(dsz // 2, (len(raw) - SNDP_HEADER_SIZE) // 2)
    pcm = np.frombuffer(raw, dtype="<i2", count=count, offset=SNDP_HEADER_SIZE)
    return float(np.sqrt(np.mean((pcm.astype(np.float64) / 32768.0) ** 2)))


def match_loudness_clean(
    audio: np.ndarray, target_rms: Optional[float], max_peak: float = 0.89125
) -> np.ndarray:
    """Match RMS to PS3 reference track (clamped gain) with soft peak protection (-1 dBFS)."""
    cur_rms = measure_rms(audio)
    if cur_rms < 1e-6:
        return audio
    desired_rms = target_rms if (target_rms and target_rms > 1e-4) else 0.18
    # Clamp gain to [0.5x, 2.2x] so quiet/ambient tracks are never over-boosted.
    gain = max(0.5, min(2.2, desired_rms / cur_rms))
    scaled = audio * np.float32(gain)
    peak = float(np.max(np.abs(scaled)))
    if peak > max_peak:
        scaled = scaled * np.float32(max_peak / peak)
    return scaled


def encode_sndp_past(
    audio: np.ndarray,
    sample_rate: int = PS3_SAMPLE_RATE,
    loop_enabled: bool = False,
    loop_start_sample: int = 0,
) -> bytes:
    """Encode float32 (N, ch) audio into a PS3 SNDP (.PAST) binary."""
    if audio.ndim != 2 or audio.shape[1] not in (1, 2):
        raise ValueError("Audio must have shape (samples, 1|2)")
    n_samples, ch = audio.shape
    frame_bytes = ch * 2
    clipped = np.clip(np.rint(audio * 32767.0), -32768, 32767).astype("<i2")
    pcm_bytes = clipped.tobytes()
    data_bytes = len(pcm_bytes)

    if loop_enabled and 0 <= loop_start_sample < n_samples:
        loop_start_bytes = loop_start_sample * frame_bytes
        loop_length_bytes = data_bytes - loop_start_bytes
    else:
        loop_start_bytes = 0
        loop_length_bytes = 0

    header = struct.pack(
        ">4sIIHHIIII16s",
        b"SNDP",
        0,
        1,
        ch,
        16,
        sample_rate,
        data_bytes,
        loop_start_bytes,
        loop_length_bytes,
        b"\x00" * 16,
    )
    assert len(header) == SNDP_HEADER_SIZE
    return header + pcm_bytes


def extract_nds_bgm_files(rom_bytes: bytes) -> Tuple[str, Dict[str, bytes]]:
    """Extract cridata/bgm*.adx from an NDS ROM via NitroFS FNT/FAT."""
    if len(rom_bytes) < 0x200:
        raise ValueError("NDS ROM file is too small")
    game_code = rom_bytes[12:16].decode("ascii", "replace")
    fnt_off, fnt_sz, fat_off, fat_sz = struct.unpack_from("<IIII", rom_bytes, 0x40)
    if fnt_off == 0 or fat_off == 0 or fnt_off + fnt_sz > len(rom_bytes) or fat_off + fat_sz > len(rom_bytes):
        raise ValueError("Invalid NitroFS FNT/FAT header in NDS ROM")

    found: Dict[str, bytes] = {}

    def walk(dir_id: int, prefix: str = "") -> None:
        idx = dir_id & 0xFFF
        sub_off, first_id, _ = struct.unpack_from("<IHH", rom_bytes, fnt_off + idx * 8)
        p = fnt_off + sub_off
        fid = first_id
        while p < fnt_off + fnt_sz:
            b = rom_bytes[p]
            p += 1
            if b == 0:
                break
            is_dir = (b & 0x80) != 0
            nlen = b & 0x7F
            name = rom_bytes[p : p + nlen].decode("ascii", "replace")
            p += nlen
            if is_dir:
                sub_id = struct.unpack_from("<H", rom_bytes, p)[0]
                p += 2
                walk(sub_id, f"{prefix}{name}/")
            else:
                start, end = struct.unpack_from("<II", rom_bytes, fat_off + fid * 8)
                if prefix.lower() == "cridata/" and name.lower().startswith("bgm") and name.lower().endswith(".adx"):
                    found[name.lower()] = rom_bytes[start:end]
                fid += 1

    walk(0xF000)
    return game_code, found


def verify_past_file(path: pathlib.Path) -> Tuple[bool, str]:
    """Validate SNDP invariants on a generated .PAST file."""
    raw = path.read_bytes()
    if len(raw) < SNDP_HEADER_SIZE + 4:
        return False, "file too small"
    magic, u4, codec, ch, bits, rate, dsz, ls, ll = struct.unpack_from(">4sIIHHIIII", raw, 0)
    if magic != b"SNDP":
        return False, f"bad magic {magic!r}"
    if u4 != 0 or codec != 1 or bits != 16 or ch not in (1, 2) or rate != PS3_SAMPLE_RATE:
        return False, f"unexpected header ({codec}, {ch}ch, {bits}bit, {rate}Hz)"
    if len(raw) - SNDP_HEADER_SIZE != dsz:
        return False, f"size mismatch: file-48={len(raw)-SNDP_HEADER_SIZE}, data_bytes={dsz}"
    frame = ch * 2
    if dsz % frame != 0 or ls % frame != 0 or ll % frame != 0:
        return False, "unaligned byte count"
    if (ls != 0 or ll != 0) and (ls + ll != dsz):
        return False, f"loop invariant broken: {ls} + {ll} != {dsz}"
    pcm = np.frombuffer(raw, dtype="<i2", offset=SNDP_HEADER_SIZE)
    if pcm.size == 0 or int(np.max(np.abs(pcm))) == 0:
        return False, "silent audio"
    return True, "ok"


def find_default_rom(repo_root: pathlib.Path) -> Optional[pathlib.Path]:
    ds_mod = repo_root / "Ds-Mod"
    if ds_mod.is_dir():
        for p in sorted(ds_mod.glob("*.nds")):
            return p
    return None


def build_mod(
    rom_path: pathlib.Path,
    out_dir: pathlib.Path,
    profile: str = "clean",
    ps3_sound_dir: Optional[pathlib.Path] = None,
    verify: bool = True,
) -> Dict[str, object]:
    rom_bytes = rom_path.read_bytes()
    rom_sha256 = hashlib.sha256(rom_bytes).hexdigest()
    game_code, bgm_blobs = extract_nds_bgm_files(rom_bytes)
    if not bgm_blobs:
        raise RuntimeError(f"No cridata/bgm*.adx tracks found in {rom_path}")

    out_dir.mkdir(parents=True, exist_ok=True)
    manifest_tracks: List[Dict[str, object]] = []

    for adx_name, ps3_targets in DS_TO_PS3_MAP.items():
        if adx_name not in bgm_blobs:
            print(f"[warn] missing {adx_name} in ROM, skipping", file=sys.stderr)
            continue

        audio_ds, hdr = decode_adx(bgm_blobs[adx_name])
        audio_44 = resample_audio(audio_ds, hdr.sample_rate, PS3_SAMPLE_RATE)

        loop_enabled = hdr.loop_enabled
        loop_start_44 = 0
        if loop_enabled:
            scale = PS3_SAMPLE_RATE / float(hdr.sample_rate)
            loop_start_44 = int(round(hdr.loop_start_sample * scale))
            loop_end_44 = min(len(audio_44), int(round(hdr.loop_end_sample * scale)))
            if loop_end_44 > loop_start_44 + 64:
                audio_44 = audio_44[:loop_end_44]
                if profile == "clean":
                    audio_44 = apply_loop_crossfade(audio_44, loop_start_44, loop_end_44, 32)
            else:
                loop_enabled = False

        if profile == "clean":
            ref_rms = None
            if ps3_sound_dir is not None:
                ref_rms = read_ps3_past_rms(ps3_sound_dir / ps3_targets[0])
            audio_44 = match_loudness_clean(audio_44, ref_rms)

        past_bytes = encode_sndp_past(
            audio_44,
            sample_rate=PS3_SAMPLE_RATE,
            loop_enabled=loop_enabled,
            loop_start_sample=loop_start_44,
        )

        for target_name in ps3_targets:
            target_path = out_dir / target_name
            target_path.write_bytes(past_bytes)
            if verify:
                ok, reason = verify_past_file(target_path)
                if not ok:
                    raise RuntimeError(f"Verification failed for {target_path}: {reason}")
            manifest_tracks.append(
                {
                    "ps3_file": target_name,
                    "ds_source": f"cridata/{adx_name}",
                    "duration_sec": round(len(audio_44) / float(PS3_SAMPLE_RATE), 3),
                    "loop": loop_enabled,
                    "loop_start_sec": round(loop_start_44 / float(PS3_SAMPLE_RATE), 3) if loop_enabled else 0.0,
                    "size_bytes": len(past_bytes),
                }
            )
            print(
                f"  {adx_name:12s} -> {target_name:14s} "
                f"({len(audio_44)/PS3_SAMPLE_RATE:6.2f}s, loop={'yes' if loop_enabled else 'no '}, "
                f"{len(past_bytes)/1048576.0:5.2f} MiB)"
            )

    manifest = {
        "format": 1,
        "mod": "ds_music",
        "profile": profile,
        "rom_game_code": game_code,
        "rom_sha256": rom_sha256,
        "track_count": len(manifest_tracks),
        "tracks": manifest_tracks,
    }
    (out_dir / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    return manifest


def main(argv: Optional[Iterable[str]] = None) -> int:
    repo_root = pathlib.Path(__file__).resolve().parent.parent
    parser = argparse.ArgumentParser(description="Build mods/ds_music/*.PAST from a Bakugan NDS ROM.")
    parser.add_argument("--rom", type=pathlib.Path, default=None, help="Path to Bakugan Battle Brawlers .nds ROM")
    parser.add_argument(
        "--out",
        type=pathlib.Path,
        default=repo_root / "mods" / "ds_music",
        help="Output directory (default: mods/ds_music)",
    )
    parser.add_argument(
        "--ps3-sound-dir",
        type=pathlib.Path,
        default=repo_root / "game" / "PS3_GAME" / "USRDIR" / "SOUND",
        help="Optional PS3 USRDIR/SOUND directory for loudness matching",
    )
    parser.add_argument(
        "--profile",
        choices=("clean", "raw"),
        default="clean",
        help="clean (default): sinc resample + loudness match + loop crossfade; raw: retro DS direct",
    )
    parser.add_argument("--no-verify", action="store_true", help="Skip post-write SNDP verification")
    args = parser.parse_args(list(argv) if argv is not None else None)

    rom_path = args.rom or find_default_rom(repo_root)
    if rom_path is None or not rom_path.is_file():
        print("ERROR: NDS ROM not found. Pass --rom <path-to-bakugan.nds>", file=sys.stderr)
        return 1

    ps3_dir = args.ps3_sound_dir if (args.ps3_sound_dir and args.ps3_sound_dir.is_dir()) else None
    print(f"[ds_music] ROM: {rom_path}")
    print(f"[ds_music] Out: {args.out} (profile={args.profile})")
    manifest = build_mod(
        rom_path=rom_path,
        out_dir=args.out,
        profile=args.profile,
        ps3_sound_dir=ps3_dir,
        verify=not args.no_verify,
    )
    print(f"[ds_music] Done: {manifest['track_count']} .PAST files written to {args.out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
