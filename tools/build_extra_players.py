"""Build extra player resources without modifying the PAL disc."""
import json
import struct
from PIL import Image
from pathlib import Path
from build_extra_selector import build_selector
from extra_player_dynamics import secondary_motion
from extra_player_fit import JEWLS_MOVES, fit_motion, skeleton
import re

from audit_alice_hal_g import DATA, OUT, decode_voice, save_wave
from build_naga_assets import compress_segs, decompress_segs, parse_d00_bin, read_d00_entry

PACK = OUT / "players"
# Greeting end, farewell start, affirmation end, threat start, laugh start.
# Timing follows each dub. Italian MEV000 uses 32 kHz instead of 44.1 kHz.
CUTS = {
    "DUTCH": (.53, 1.23, 20.95, 23.35, 27.95),
    "ENGLISH": (.62, 1.12, 20.85, 23.13, 27.79),
    "FRENCH": (.47, 1.17, 20.65, 23.09, 27.40),
    "GERMAN": (.57, 1.28, 20.68, 23.42, 27.28),
    "ITALIAN": (.47, 1.29, 20.90, 23.13, 27.62),
    "SPANISH": (.54, 1.23, 20.36, 22.90, 27.53),
    "SWEDISH": (None, 1.06, 20.71, 23.26, 27.25),
}
# VCM661 Bakugan, VCM277 praise, VCM16 Hal-G's final question before the reply.
BATTLE_CUTS = {
    "ENGLISH": (.91, 1.58, 1.10, 54.13, 55.55),
    "SPANISH": (.84, 1.38, 1.14, 54.30, 55.60),
    "FRENCH": (1.16, 1.80, .95, 53.85, 55.20),
    "DUTCH": (.43, .96, 1.06, 54.05, 55.67),
    "GERMAN": (.61, 1.13, .85, 53.79, 55.64),
    "ITALIAN": (.91, 1.45, 1.07, 54.15, 55.49),
    "SWEDISH": (.91, 1.41, 1.20, 54.25, 55.86),
}
# End of Alice's apology and Hal-G's taunt in MEV019. The Spanish
# recording of VCM665 skips the apology, so use VCM671 there.
REACTIONS = {
    "ENGLISH": (.83, 71.22, 74.03),
    "SPANISH": (.70, 71.20, 74.05),
    "FRENCH": (.65, 71.18, 74.00),
    "GERMAN": (.70, 71.20, 74.52),
    "ITALIAN": (.78, 71.20, 74.05),
    "DUTCH": (.76, 71.35, 74.00),
    "SWEDISH": (.73, 71.30, 74.13),
}
# End of encouragement, second praise and greeting in each recording.
ALICE_CUTS = {
    "ENGLISH": (.60, .91, 1.55),
    "SPANISH": (1.36, .96, 1.58),
    "FRENCH": (1.63, .90, .62),
    "GERMAN": (1.07, .79, 1.35),
    "ITALIAN": (.80, .85, 1.59),
    "DUTCH": (1.17, 1.00, 1.76),
    "SWEDISH": (1.56, 1.45, .82),
}
LABELS = {278: b"VO_ST_ROB_TUTM_A", 282: b"VO_ST_ROB_TUTM_A",
          406: b"VO_ST_TUTM_056_A", 665: b"VO_ST_SM_080_ALI", 671: b"VO_ST_SM_204_ALI", 16: b"VO_CUT_MEV019", 277: b"VO_ST_ROB_TUTM_A", 661: b"VO_ST_SM_075_ALI",
          1: b"VO_CUT_MEV000", 32: b"VO_ST_GNVO_008_A", 283: b"VO_ST_TUTM_051_A",
          648: b"VO_ST_SM_033_ALI", 653: b"VO_ST_SM_047_ALI"}


def encode_sndp(samples, rate):
    # Mono PS3 ADPCM, 28 samples per block. Independent blocks let short
    # cutscene extracts start cleanly without inheriting predictor state.
    out = bytearray()
    for start in range(0, len(samples), 28):
        block = list(samples[start:start+28])
        block.extend([0] * (28 - len(block)))
        exponent = min(12, max(0, (max(map(abs, block)) // 7).bit_length()))
        out.extend((12-exponent, 0))
        codes = [max(-8, min(7, round(x / (1 << exponent)))) & 15 for x in block]
        out.extend(a | (b << 4) for a, b in zip(codes[::2], codes[1::2]))
    out[-15] = 1
    return struct.pack(">4s5I24x", b"SNDP", 0, 65536, 65536, rate, len(out)) + out


def bank_clip(samples, rate, capacity):
    # A shared bank cannot grow. Preserve duration by reducing the sample
    # rate only in the bank copy. Streamed VCM clips keep the source rate.
    limit = (capacity // 16) * 28
    if len(samples) > limit:
        target = rate * limit // len(samples)
        count = len(samples) * target // rate
        signal = Image.new("F", (len(samples), 1))
        signal.putdata(list(samples))
        signal = signal.resize((count, 1), Image.Resampling.LANCZOS)
        samples = [round(signal.getpixel((i, 0))) for i in range(count)]
        rate = target
    return encode_sndp(samples, rate)


def battle_audio(raw, entries):
    # GV banks are shared by four fighters, with four events per fighter.
    # Save only the slot locations. The runtime patches the active deck.
    capacities = {}
    with (PACK / "battle_slots.bin").open("wb") as slots:
        for language in range(7):
            for group in range(4):
                first = 2115 + language*18 + group*4
                bank = raw(first)
                for j in range(16):
                    pos = struct.unpack_from(">I", bank, 16 + j*4)[0]
                    length = struct.unpack_from(">I", bank, pos+20)[0]
                    if bank[pos:pos+4] != b"SNDP" or pos+48+length > len(bank):
                        raise ValueError(entries[first])
                    capacities[entries[first][1].split("/")[1].upper(), 4*group+j//4, j%4] = length
                    for copy in range(first, first+4):
                        slots.write(struct.pack(">IIBBB", entries[copy][2]+pos, 48+length,
                                                language, 4*group+j//4, j%4))
    return capacities


def build_voices(language, times, capacities):
    encourage, great, intro = ALICE_CUTS[language]
    hello, bye, yes, threat, laugh = times
    call, stop, praise, question, end_question = BATTLE_CUTS[language]
    sorry, taunt, end_taunt = REACTIONS[language]
    sources = {}
    for number, label in LABELS.items():
        data = (DATA / "SOUND" / language / f"VCM{number:04}.PAST").read_bytes()
        if data[32:48].rstrip(b"\0") != label:
            raise ValueError((language, number, data[32:48]))
        if number == 16:
            # MEV019 lasts 98s. Decode only the blocks around the line,
            # including a predictor warm-up before the audible cut.
            rate = struct.unpack_from(">I", data, 16)[0]
            first = int((question-0.3)*rate/28)
            last = int(end_taunt*rate/28)+2
            data = (data[:20] + struct.pack(">I", (last-first)*16) + data[24:48]
                    + data[48+first*16:48+last*16])
            taunt -= first*28/rate
            end_taunt -= first*28/rate
            question -= first*28/rate
            end_question -= first*28/rate
        sources[number] = decode_voice(data)

    def clip(actor, event, number, start=0, end=None):
        rate, pcm = sources[number]
        last = len(pcm) if end is None else round(rate * end)
        samples = pcm[round(rate * start):last]
        if last > len(pcm) or not samples or max(map(abs, samples)) < 500:
            raise ValueError((language, actor, event))
        fade = rate // 200
        for i in range(fade):
            samples[i] = round(samples[i] * i / fade)
            samples[-1-i] = round(samples[-1-i] * i / fade)
        name = f"{actor}/{language}/{event}"
        (PACK / name).parent.mkdir(parents=True, exist_ok=True)
        save_wave("players/" + name, rate, samples)
        (PACK / (name + ".past")).write_bytes(encode_sndp(samples, rate))
        team, events = ((5, ("praise", "reaction", "throw", "retry")) if actor == "alice"
                        else (15, ("challenge", "chuckle", "select", "win")))
        if event in events:
            size = capacities[language, team, events.index(event)]
            (PACK / (name + ".gv")).write_bytes(bank_clip(samples, rate, size))
        return name + ".wav"

    return {
        "alice": {"select": clip("alice", "select", 648, end=hello),
                  "encourage": clip("alice", "encourage", 282, end=encourage),
                  "great": clip("alice", "great", 278, end=great),
                  "intro": clip("alice", "intro", 406, end=intro),
                  "reaction": clip("alice", "reaction", 32),
                  "throw": clip("alice", "throw", 661, call, stop),
                  "praise": clip("alice", "praise", 277, end=praise),
                  "sorry": clip("alice", "sorry", 671 if language == "SPANISH" else 665, end=sorry),
                  "retry": clip("alice", "retry", 283),
                  "exit": clip("alice", "exit", 653, bye)},
        "hal_g": {"select": clip("hal_g", "select", 1, 19.35, yes),
                  "intro": clip("hal_g", "intro", 1, threat, laugh),
                  "challenge": clip("hal_g", "challenge", 16, question, end_question),
                  "taunt": clip("hal_g", "taunt", 16, taunt, end_taunt),
                  "chuckle": clip("hal_g", "chuckle", 1, laugh, laugh+.67),
                  "win": clip("hal_g", "win", 1, laugh)},
    }


def adapt_motion(data, actor):
    if actor == "alice":
        # The two PAL donors use equal-width node prefixes.
        data = data.replace(b"_15_Jewls", b"_05_Alice")
        data = data.replace(b"Jewls", b"Jenny").replace(b"jewls", b"jenny")
        # Jenny has two mesh naming variants. Leave unmatched hair and
        # skirt chains unbound so Alice retains her own rest transforms.
        nodes = {"_16_Jenny_root": "_05_Alice_root", "jenny": "alice", "jenny_": "alice"}
        for suffix in ("", "1"):
            for src, dst in (("body", "Alice_Mesh"), ("arm", "Alice_arm"),
                             ("body_line", "Alice_Mesh_line"), ("arm_line", "Alice_arm_Line")):
                nodes["_Jenny_" + src + suffix] = dst
        for part in ("eye", "face_R", "face_L", "mouth", "mayu_R", "mayu_L"):
            nodes["jenny_" + part] = "alice_" + part
        for side in "LR":
            nodes[f"Bip01_{side}_UpperArm_Twist"] = f"Bip01_{side}UpArmTwist"
            nodes[f"Bip01_{side}_ForeArm_Twist"] = f"Bip01_{side}_ForeTwist"
    else:
        nodes = {"_09_Klaus_root": "_18_Hal_G_root", "klaus": "hal_g",
                 "Bip01_L_UpArmTwist": "Bip01_LUpArmTwist",
                 "Bip01_R_UpArmTwist01": "Bip01_RUpArmTwist",
                 "Bip01_R_ForeTwist01": "Bip01_R_ForeTwist"}
        for suffix in ("body", "body_line", "arm", "arm_line"):
            nodes["_Klaus_" + suffix] = "_Hal_G_" + suffix
    lookup = {k.lower().encode(): v.encode() for k, v in nodes.items()}

    def rename(match):
        node, channel = match.groups()
        target = lookup.get(node.lower())
        if not target:
            return match[0]
        # Keep all offsets intact, including nested PMT records.
        return (target + (channel or b"")).ljust(len(match[0]), b"\0")

    return re.sub(rb"(\w{4,}?)(_(?:translate[XYZ]|rotate[XYZ]|scale[XYZ]|visibility))?(?=\x00)",
                  rename, data)


def hal_g_camera(data):
    # Keep the authored path and target. Ease the zoom on tighter shots
    # to leave space for the higher hairline and wider coat.
    result = bytearray(data)
    pos = data.index(b"Camera0Shape1_focalLength\0")
    count, _, size, encoding = struct.unpack_from(">4I", data, pos + 64)
    if data[:4] != b"PEN\x01" or encoding != 3 or size != 4*count:
        raise ValueError("Unexpected PAL camera curve")
    for key in range(pos + 84, pos + 84 + size, 4):
        focal = struct.unpack_from(">f", data, key)[0]
        if not 0 < focal < 1000:
            raise ValueError("Unexpected camera focal length")
        factor = .92 - .08 * min(1., max(0., (focal-20.) / 60.))
        struct.pack_into(">f", result, key, focal * factor)
    return result


def main():
    entries = parse_d00_bin(DATA / "D00.BIN")
    if len(entries) != 5557:
        raise ValueError("Expected PAL BLES00758")

    def raw(i):
        data = read_d00_entry(DATA / "D00.ARC", entries, i)
        return decompress_segs(data) if data.startswith(b"segs") else data

    rigs = {i: skeleton(raw(i)) for i in (929, 947, 950, 956, 962)}
    (PACK / "ventus").mkdir(parents=True, exist_ok=True)
    roster = {}
    for actor, title, model, menu, donor, count in [
            ("alice", "Alice", 962, 3376, "16_Jenny", 33),
            ("hal_g", "Hal-G", 956, 3379, "09_Klaus", 33)]:
        root = b"_05_Alice_root" if actor == "alice" else b"_18_Hal_G_root"
        if root not in raw(model):
            raise ValueError(entries[model])
        (PACK / actor).mkdir(parents=True, exist_ok=True)
        portraits = Path(__file__).resolve().parents[1] / "360-data/Mods"
        source = portraits / ("alice.webp" if actor == "alice" else "hal-g.png")
        with Image.open(source) as image:
            image.save(PACK / actor / "portrait.png")
        # The battle loader expects a nested animation bundle before the PMD.
        base_id, stub = (949, 960) if actor == "alice" else (928, 955)
        donor_rig = rigs[950 if actor == "alice" else 929]
        # The ball case uses the fixed stage camera with the idle bundle.
        # Leave additional headroom for Hal-G's head and collar in that shot.
        framing = .90 if actor == "hal_g" else 1.
        base = adapt_motion(fit_motion(raw(base_id), donor_rig, rigs[model], framing), actor)
        bundle = secondary_motion(base, actor, idle=True)
        if actor == "alice":
            wind = secondary_motion(base, actor, wind=True, idle=True)
            (PACK / "ventus/949.bin").write_bytes(compress_segs(wind))
        if root not in bundle or len(raw(stub)) > 288:
            raise ValueError(entries[stub])
        (PACK / actor / f"{base_id}.bin").write_bytes(compress_segs(bundle))
        motions = []
        sources = []
        cameras = []
        for i, path, *_ in entries:
            if path.startswith("MoAni/player/" + donor + "/"):
                cameras.append(i)
            if i != menu and not path.startswith("player/motion/" + donor + "/"):
                continue
            jewls = actor == "alice" and i - 3274 in JEWLS_MOVES
            source_id = i - 33 if jewls else i
            source = raw(source_id)
            if i != menu:
                sources.append(source_id)
                idle = i in (3045, 3048, 3049, 3050, 3051, 3052, 3053,
                             3274, 3277, 3278, 3279, 3280, 3281, 3282)
                source = fit_motion(source, rigs[947] if jewls else donor_rig, rigs[model],
                                    framing if idle else 1.)
            result = source if i == 3376 else adapt_motion(source, actor)
            if len(source) != len(result) or (b"_root\0" in source and root not in result):
                raise ValueError(entries[i])
            # Several moves share filenames but have distinct D00 indices.
            name = f"{actor}/{i}.bin"
            if i != menu:
                if actor == "alice":
                    (PACK / "ventus" / f"{i}.bin").write_bytes(
                        secondary_motion(result, actor, wind=True, idle=idle))
                result = secondary_motion(result, actor, idle=idle)
            (PACK / name).write_bytes(result)
            if i != menu:
                motions.append(name)
        if len(motions) != count or len(cameras) != 22:
            raise ValueError(donor)
        if actor == "alice":
            cameras = [1834, *range(1821, 1834), *range(1949, 1954), 1988, 2005, 2022]
        else:
            for camera in cameras:
                (PACK / actor / f"{camera}.pen").write_bytes(hal_g_camera(raw(camera)))
        roster[actor] = dict(name=title, model_d00=model, bundle=f"{actor}/{base_id}.bin",
                             menu=f"{actor}/{menu}.bin",
                             motions=motions, motion_sources=sources, moani_d00=cameras, voices={})
    build_selector(PACK, raw)
    capacities = battle_audio(raw, entries)
    for language, times in CUTS.items():
        for actor, events in build_voices(language, times, capacities).items():
            roster[actor]["voices"][language] = events
    (PACK / "players.json").write_text(json.dumps(roster, indent=4) + "\n", encoding="utf8")
    print(PACK)


if __name__ == "__main__":
    main()
