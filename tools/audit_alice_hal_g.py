"""Audit local BLES00758 player assets and Spanish voice candidates offline."""
import array
import csv
from pathlib import Path
import re
import struct
import wave

from build_naga_assets import parse_d00_bin, read_d00_entry, decompress_segs

ROOT = Path(__file__).resolve().parents[1]
DATA = ROOT / "game/PS3_GAME/USRDIR"
OUT = ROOT / "analysis/alice_hal_g"
CLIPS = {
    "VCM0032": [("alice_reaccion", 0, 0.516)],
    "VCM0283": [("alice_reintento", 0, 1.126)],
    "VCM0648": [("alice_entrada", 0, 0.44)],
    "VCM0653": [("alice_salida", 1.23, 2.223)],
    "VCM0001": [("hal_g_confirmacion", 19.40, 20.36),
                ("hal_g_entrada", 22.90, 27.35),
                ("hal_g_victoria", 27.53, 29.63)],
    "VCM0016": [("hal_g_aprobacion_candidato", 59.88, 61.14)],
}


def save_wave(name, rate, samples):
    with wave.open(str(OUT / (name + ".wav")), "wb") as audio:
        audio.setparams((1, 2, rate, 0, "NONE", ""))
        audio.writeframes(samples.tobytes())


def decode_voice(data):
    # Only the mono SNDP variant used by the selected Spanish dialogue.
    rate, length = struct.unpack_from(">II", data, 16)
    if (data[:16] != bytes.fromhex("534e4450 00000000 00010000 00010000")
            or length % 16 or length + 48 != len(data)):
        raise ValueError("Unsupported SNDP header")
    samples = array.array("h")
    prev = older = 0
    for offset in range(48, 48 + length, 16):
        predictor, shift = divmod(data[offset], 16)
        a, b = ((0, 0), (60, 0), (115, -52), (98, -55), (122, -60))[predictor]
        for byte in data[offset + 2:offset + 16]:
            for nibble in (byte & 15, byte >> 4):
                value = (((nibble ^ 8) - 8) << 12) >> shift
                value += (prev * a + older * b + 32) >> 6
                older, prev = prev, max(-32768, min(32767, value))
                samples.append(prev)
    return rate, samples


def main():
    OUT.mkdir(exist_ok=True, parents=True)
    entries = parse_d00_bin(DATA / "D00.BIN")
    if len(entries) != 5557 or entries[961][1] != "player/05_Alice_2.bin":
        raise ValueError("Expected BLES00758 D00")

    def raw(index):
        data = read_d00_entry(DATA / "D00.ARC", entries, index)
        return decompress_segs(data) if data.startswith(b"segs") else data

    def names(index):
        return set(re.findall(rb"(Bip01\w*)\x00", raw(index)))

    scripts = {Path(p).stem[4:].upper() for _, p, *_ in entries
               if p.startswith("talk_script/cmd_") and "alice" in p.lower()}
    for target, donor, prefix in [(961, 950, "16"), (956, 929, "09")]:
        motions = [i for i, p, *_ in entries if p.startswith("player/motion/" + prefix)]
        used = names(donor).intersection(set().union(*(names(i) for i in motions)))
        shared = used & names(target)
        print(entries[target][1], len(motions), len(shared), "/", len(used))
        print("Missing", sorted(x.decode() for x in used - shared))
    with (OUT / "voces.csv").open("w", newline="", encoding="utf8") as stream:
        writer = csv.writer(stream)
        writer.writerow(["archivo", "etiqueta", "guion_o_escena", "segundos", "pico"])
        for path in sorted((DATA / "SOUND/SPANISH").glob("*.PAST")):
            with path.open("rb") as src:
                label = src.read(64)[32:48].rstrip(b"\0").decode("ascii")
            matches = sorted(s for s in scripts if ("VO_" + s)[:16] == label)
            if label in ("VO_CUT_MEV000", "VO_CUT_MEV019", "VO_CUT_MEV025"):
                matches = [label[7:]]
            if not matches:
                continue
            rate, pcm = decode_voice(path.read_bytes())
            peak = max(map(abs, pcm))
            writer.writerow([path.name, label, "|".join(matches), round(len(pcm)/rate, 3), peak])
            if peak:
                save_wave(path.stem, rate, pcm)
                for name, start, end in CLIPS.get(path.stem, []):
                    clip = pcm[round(start * rate):round(end * rate)]
                    # Short fades avoid clicks where speech crosses a cut.
                    fade = min(rate // 200, len(clip) // 2)
                    for i in range(fade):
                        clip[i] = round(clip[i] * i / fade)
                        clip[-1-i] = round(clip[-1-i] * i / fade)
                    save_wave(name, rate, clip)


if __name__ == "__main__":
    main()
