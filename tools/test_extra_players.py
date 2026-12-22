"""Check the locally generated PAL player pack. No game boot required."""
import array
import json
import re
import struct

from build_extra_selector import ANIM, split, word
from pathlib import Path
import wave

from build_extra_players import (CUTS, PACK, DATA, decompress_segs, decode_voice,
                                 parse_d00_bin, read_d00_entry)
from extra_player_fit import curves, heights, pose_at, skeleton, decode, u32


def check_poses(entry, files):
    model = read_d00_entry(DATA / "D00.ARC", files, entry["model_d00"])
    paths = skeleton(decompress_segs(model) if model.startswith(b"segs") else model)
    frames = 0
    for name in [entry["bundle"], *entry["motions"]]:
        data = (PACK / name).read_bytes()
        if data.startswith(b"segs"):
            data = decompress_segs(data)
        offsets = [m.start() for m in re.finditer(b"PMT\x01", data)]
        assert offsets
        for start, end in zip(offsets, offsets[1:] + [len(data)]):
            clip = data[start:end]

            def channel(key):
                a = clip.index(key + b"\0") - 12
                return decode(clip, clip[a:a+96+u32(clip, a+84)])

            scales = [channel(b"base_scale" + axis).values for axis in (b"X", b"Y", b"Z")]
            assert scales[0] == scales[1] == scales[2]
            scale = scales[0][0]
            if entry["name"] == "Alice":
                assert 1.04 < scale < 1.07
                wind = (PACK / "ventus" / Path(name).name).read_bytes()
                if wind.startswith(b"segs"):
                    wind = decompress_segs(wind)
                assert len(wind) == len(data) and wind != data
                for chain in (b"Ponytail_1", b"Ponytail_2", b"SideHair_L", b"SideHair_R"):
                    key = b"Bip01_" + chain + b"_rotateY"
                    if key in clip:
                        a = clip.index(key + b"\0") - 12
                        curve = decode(clip, wind[start+a:start+a+96+u32(clip, a+84)])
                        if len(curve.values) > 10:
                            assert max(curve.values) - min(curve.values) > .04
            elif int(Path(name).stem) in (928, 3045, 3048, 3049, 3050, 3051, 3052, 3053):
                assert .71 < scale < .74
            else:
                assert .79 < scale < .82
            z = channel(b"Bip01_translateZ")
            tracks = curves(clip, paths)
            for t, value in zip(z.times, z.values):
                toe, head = heights(paths, pose_at(tracks, t, paths))
                assert (toe + value)*scale >= -.01, (name, t, toe + value)
                frames += 1
    print(entry["name"], frames, "root samples with toes above floor")


def test_selector():
    for index in range(2321, 2329):
        data = decompress_segs((PACK / "selector" / f"{index}.bin").read_bytes())
        assert word(data, 4) == ANIM
        animation = data[ANIM:]
        groups = split(animation[20:])
        assert len(groups) == 89
        grid = split(groups[54], 4)
        assert len(grid) == 21
        assert all(word(layer, 8) == 0x0300003A for layer in grid[1:19])
        uv = word(animation, 12)
        assert word(animation, uv) == 113
        for n, point in enumerate(((1067, 439), (1055, 520))):
            layer = grid[19+n]
            assert struct.unpack_from(">hh", layer, 20) == point
            assert word(layer, 8) == 0x03000057 + n
            sprite = split(groups[87+n], 4)[1]
            assert word(sprite, 8) == 0x0400006B + n
        for group, tex in ((24, 109), (40, 111)):
            timeline = split(groups[group], 4)[1]
            assert word(timeline, 0) == (20 << 16) + 72
            assert struct.unpack_from(">HI", timeline, 6) == (19, 0x04000000 + tex + 1)
            assert struct.unpack_from(">HI", timeline, 78) == (18, 0x04000000 + tex)
            assert word(timeline, 148) == 0x01110011
    print("8 PAL selectors OK, 20 grid slots, 20 portrait frames")


def main():
    test_selector()
    entries = json.loads((PACK / "players.json").read_text(encoding="utf8"))
    assert set(entries) == {"alice", "hal_g"}
    voices = set()
    files = parse_d00_bin(DATA / "D00.BIN")
    for actor, entry in entries.items():
        alice = actor == "alice"
        check_poses(entry, files)
        root = b"_05_Alice_root" if alice else b"_18_Hal_G_root"
        donor = b"_16_Jenny_root" if alice else b"_09_Klaus_root"
        assert entry["model_d00"] == (962 if alice else 956)
        assert set(entry["voices"]) == set(CUTS) and len(CUTS) == 7
        assert len(entry["motions"]) == 33
        assert len(entry["moani_d00"]) == 22
        if not alice:
            for index in entry["moani_d00"]:
                original = read_d00_entry(DATA / "D00.ARC", files, index)
                shot = (PACK / "hal_g" / f"{index}.pen").read_bytes()
                p = original.index(b"Camera0Shape1_focalLength\0")
                count = u32(original, p+64)
                assert shot[:p+84] == original[:p+84]
                assert shot[p+84+4*count:] == original[p+84+4*count:]
                for key in range(p+84, p+84+4*count, 4):
                    assert 0 < struct.unpack_from(">f", shot, key)[0] < struct.unpack_from(">f", original, key)[0]
        assert entry["motion_sources"] == [
            (3241 if m == 2 or 9 <= m <= 21 or m in (23, 24) or m >= 28 else 3274) + m if alice else 3045 + m
            for m in range(33)]
        assert root in decompress_segs((PACK / entry["bundle"]).read_bytes())
        for name in entry["motions"]:
            data = (PACK / name).read_bytes()
            assert donor not in data, name
            assert root in data, name
        assert (PACK / "selector" / f"{actor}.rgba").stat().st_size == 90000
        assert [int(Path(path).stem) for path in entry["motions"]] == list(
            range(3274, 3307) if alice else range(3045, 3078))
        if alice:
            assert entry["bundle"] == "alice/949.bin"
            assert all(name not in (PACK / path).read_bytes() for path in entry["motions"]
                       for name in (b"Jenny", b"Jewls"))
        for language, clips in entry["voices"].items():
            assert set(clips) == ({"select", "encourage", "intro", "great", "sorry", "reaction", "retry", "exit", "praise", "throw"} if alice
                                  else {"select", "taunt", "intro", "win", "challenge", "chuckle"})
            for event, name in clips.items():
                assert name == f"{actor}/{language}/{event}.wav"
                with wave.open(str(PACK / name)) as audio:
                    assert audio.getnchannels() == 1 and audio.getsampwidth() == 2
                    assert audio.getframerate() in (32000, 44100)
                    samples = array.array("h", audio.readframes(audio.getnframes()))
                    assert samples[0] == samples[-1] == 0 and max(map(abs, samples)) > 500
                rate, decoded = decode_voice((PACK / name).with_suffix(".past").read_bytes())
                assert len(samples) <= len(decoded) < len(samples)+28 and max(map(abs, decoded)) > 400
                bank = (PACK / name).with_suffix(".gv")
                if event in ({"praise", "reaction", "throw", "retry"} if alice else
                             {"challenge", "chuckle", "select", "win"}):
                    freq, fitted = decode_voice(bank.read_bytes())
                    assert abs(len(fitted) / freq - len(samples) / rate) <= 28 / freq
                    assert max(map(abs, fitted)) > 400
                voices.add(name)
    assert len(voices) == 112
    print("PAL pack OK, 66 motions, 2 bundles, 112 localized voice clips")


if __name__ == "__main__":
    main()
