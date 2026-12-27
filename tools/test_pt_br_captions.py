"""Offline checks for the PT-BR scene-caption builder and binary tables."""

from __future__ import annotations

import importlib.util
import json
import math
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILDER = ROOT / "tools" / "build_pt_br_pack.py"


def load_builder():
    spec = importlib.util.spec_from_file_location("pt_br_builder", BUILDER)
    module = importlib.util.module_from_spec(spec)
    assert spec.loader is not None
    spec.loader.exec_module(module)
    return module



def test_voices(builder) -> None:
    data = {
        "entries": {
            "hash-a": {
                "tag": "VO_TEST_SELECT_A",
                "duration_s": 1.2,
                "status": "revisada",
                "ptbr": "Teste!",
                "cues": [{"start": 0.0, "end": 1.2, "text": "Teste!"}],
                "aliases": ["VCM0001.PAST"],
            },
            "hash-b": {
                "tag": "VO_TEST_NATIVE",
                "duration_s": 0.5,
                "status": "texto_nativo_correspondente",
                "ptbr": "Nativo",
                "cues": [{"start": 0.0, "end": 0.5, "text": "Nativo"}],
                "aliases": ["vcm0002.past"],
            },
            "hash-c": {
                "tag": "VO_TEST_EMPTY",
                "duration_s": 0.3,
                "status": "sem_fala_reconhecida",
                "ptbr": None,
                "cues": [],
                "aliases": ["vcm0003.past"],
            },
        },
        "policy": {
            "hash-a": {"context": "selection", "entrance_context": "intro",
                       "speaker": "Billy", "ui_only": False, "hide_with_dialogue": True,
                       "placement": "normal"},
            "hash-b": {"context": "battle", "entrance_context": "battle",
                       "speaker": "", "ui_only": True, "hide_with_dialogue": True,
                       "placement": "normal"},
            "hash-c": {"context": "battle", "entrance_context": "battle",
                       "speaker": "", "ui_only": False, "hide_with_dialogue": True,
                       "placement": "normal"},
        },
    }
    blob, stats = builder.build_voices_blob(data)
    assert stats == {"entries": 2, "cues": 2, "aliases": 2, "bytes": len(blob)}
    parsed = builder.parse_voices_blob(blob)
    assert len(parsed["entries"]) == 2
    strings = parsed["strings"]
    def text(off, length):
        return strings[off:off + length].decode("utf-8")
    flags = [record[9] for record in parsed["entries"]]
    assert any((f & 1) == 0 and (f & (1 << 9)) == 0 for f in flags)
    assert any((f & 1) != 0 and (f & (1 << 9)) != 0 for f in flags)
    aliases = [text(*parsed["aliases"][j]) for record in parsed["entries"]
               for j in range(record[6], record[6] + record[7])]
    assert sorted(aliases) == ["vcm0001.past", "vcm0002.past"]
    bad = dict(data)
    bad["entries"] = {"hash-a": dict(data["entries"]["hash-a"],
                                     cues=[{"start": 1.0, "end": 0.5, "text": "x"}])}
    try:
        builder.build_voices_blob(bad)
    except ValueError:
        pass
    else:
        raise AssertionError("invalid voice cue accepted")

    source = ROOT / "360-data" / "pt-br" / "Bakugan_PTBR_RC2_Dev"
    if (source / "data" / "falas_ptbr.json").is_file():
        real = builder.parse_voices(source)
        real_blob, real_stats = builder.build_voices_blob(real)
        assert real_stats["entries"] == 803
        assert real_stats["cues"] == 908
        assert real_stats["aliases"] == 808
        real_parsed = builder.parse_voices_blob(real_blob)
        assert len(real_parsed["entries"]) == 803
        rs = real_parsed["strings"]
        found = set()
        for record in real_parsed["entries"]:
            tag = rs[record[0]:record[0] + record[1]].decode("utf-8")
            if tag in ("VO_ST_PM_031_BIL", "VO_ST_PM_042_KOM"):
                found.add(tag)
                assert (record[9] & 1) == 0 and (record[9] & (1 << 9)) == 0
                assert ((record[9] >> 2) & 3) == 2
        assert found == {"VO_ST_PM_031_BIL", "VO_ST_PM_042_KOM"}

def main() -> int:
    builder = load_builder()
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        fixture = {
            "format_version": 1,
            "scenes": {
                "1": [{"id": 0, "start": 0.5, "end": 2.0, "text": "Ação"}],
                "2": [],
                "3": [
                    {"id": 18, "start": 1.0, "end": 2.0, "text": "Sem problema!"},
                    {"id": 18, "start": 2.0, "end": 4.0, "text": "Com sorte!", "part": 2},
                ],
            },
        }
        (root / "legendas.json").write_text(
            json.dumps(fixture, ensure_ascii=False), encoding="utf-8")
        scenes = builder.parse_legendas(root / "legendas.json")
        assert sorted(scenes) == [1, 2, 3]
        assert scenes[2] == []
        assert scenes[3][1]["id"] == 18 and scenes[3][1]["start"] == 2.0

        glyphs = {32: (bytes(1024), 8), 63: (bytes(1024), 9)}
        for code in {ord(ch) for ch in "AçãoSem problema!Com sorte!"}:
            glyphs[code] = (bytes([1]) * 1024, 12)
        entries = [
            builder.PaaEntry(10, "story/cutscene/script_mev_000.bin", 1000, 100),
            builder.PaaEntry(11, "story/cutscene/script_mev_001.bin", 2000, 100),
            builder.PaaEntry(12, "story/cutscene/script_mev_002.bin", 3000, 100),
        ]
        scripts = builder.map_scripts_to_scenes(entries, sorted(scenes))
        assert scripts[1].arc_off == 1000 and scripts[3].arc_off == 3000
        blob, stats = builder.build_scenes_blob(scenes, scripts, glyphs)
        parsed = builder.parse_scenes_blob(blob)
        assert stats["scenes"] == 3 and stats["cues"] == 3
        assert [row[0] for row in parsed["scenes"]] == [1, 2, 3]
        strings = parsed["strings"]
        cue = parsed["cues"][2]
        assert strings[cue["text_off"]:cue["text_off"] + cue["text_len"]].decode() == "Com sorte!"
        assert builder.parse_font_blob(
            builder.build_font_blob(glyphs)) == glyphs

        bad = {1: [{"id": 1, "start": 0.0, "end": 1.0, "text": "漢"}]}
        try:
            builder.build_scenes_blob(bad, {}, glyphs)
        except ValueError:
            pass
        else:
            raise AssertionError("unsupported glyph was accepted")

        try:
            builder.parse_legendas(root / "legendas.json")
            (root / "bad.json").write_text(json.dumps({
                "format_version": 1,
                "scenes": {"1": [{"id": 1, "start": 2.0, "end": 1.0, "text": "x"}]},
            }), encoding="utf-8")
            builder.parse_legendas(root / "bad.json")
        except ValueError:
            pass
        else:
            raise AssertionError("invalid cue interval was accepted")

    source = ROOT / "360-data" / "pt-br" / "Bakugan_PTBR_RC2_Dev"
    legendas = source / "data" / "legendas.json"
    if legendas.is_file():
        scenes = builder.parse_legendas(legendas)
        assert len(scenes) == 26
        assert sum(len(cues) for cues in scenes.values()) == 355
        assert scenes[2] == []
        split = [cue for cue in scenes[3] if cue["id"] == 18]
        assert len(split) == 2 and math.isclose(split[1]["start"], 60.2)
        game_dir = ROOT / "game" / "PS3_GAME" / "USRDIR"
        if (game_dir / "D00.BIN").is_file() and (game_dir / "D00.ARC").is_file():
            entries = builder.read_paa(game_dir / "D00.BIN")
            glyphs = builder.extract_font_b(game_dir, entries)
            required = "ãõçáéíóúâêôÃÕÇÁÉÍÓÚÂÊÔ"
            missing = [ch for ch in required if ord(ch) not in glyphs]
            assert not missing, missing
            scripts = builder.map_scripts_to_scenes(entries, sorted(scenes))
            assert len(scripts) == 26
            for scene_id, cues in scenes.items():
                for cue in cues:
                    assert builder.caption_supported(glyphs, cue["text"]), (scene_id, cue["text"])
            blob, stats = builder.build_scenes_blob(scenes, scripts, glyphs)
            parsed = builder.parse_scenes_blob(blob)
            assert stats["cues"] == 355 and len(parsed["scenes"]) == 26
            font_blob = builder.build_font_blob(glyphs)
            parsed_glyphs = builder.parse_font_blob(font_blob)
            required_codes = [ord(ch) for ch in required]
            assert all(code in parsed_glyphs for code in required_codes)
            for code in required_codes + [ord("A"), ord("a"), ord("o"), ord("?")]:
                alpha, advance = parsed_glyphs[code]
                assert advance > 0 and any(alpha), code
            assert parsed_glyphs[ord("ã")][0] != parsed_glyphs[ord("a")][0]
            assert parsed_glyphs[ord("ç")][0] != parsed_glyphs[ord("?")][0]
            strings = parsed["strings"]
            cue_texts = [
                strings[cue["text_off"]:cue["text_off"] + cue["text_len"]].decode("utf-8")
                for cue in parsed["cues"]
            ]
            accented = [text for text in cue_texts
                        if "ã" in text and ("ç" in text or "é" in text or "ó" in text)]
            assert any("Núcleo do Silêncio" in text for text in cue_texts), accented[:3]
            assert "Não!" in " ".join(cue_texts)
            print("real legendas/font OK:", len(glyphs), "glyphs,", stats["cues"], "cues")
        else:
            print("real dump ausente; omitiendo comprobación de la fuente B")
    else:
        print("RC2 ausente; usando solo fixtures sintéticos")
    test_voices(builder)
    print("PASS: PT-BR scene parser, binary tables, cue split, voice table and font glyph checks")
    return 0


if __name__ == "__main__":
    sys.exit(main())
