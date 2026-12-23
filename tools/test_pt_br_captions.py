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
    print("PASS: PT-BR scene parser, binary tables, cue split and font glyph checks")
    return 0


if __name__ == "__main__":
    sys.exit(main())
