"""Check player.ini through the real runner before loading any game data."""
import os
from pathlib import Path
import subprocess
import tempfile


def check_shadercache_seed(exe, work):
    standalone = work / "BakuganRecomp/shadercache"
    standalone.mkdir()
    binaries = {
        "fp_v4_local.cache": b"fragment",
        "vs_v1_local.cache": b"vertex",
        "pso_v1_local.bin": b"pipeline",
    }
    for name, blob in {**binaries, "player.ini": b"ignored", "fp_v3_obsolete.cache": b"ignored"}.items():
        (standalone / name).write_bytes(blob)

    report_path = work / "cache-boot.txt"
    env = {k: v for k, v in os.environ.items()
           if not k.startswith(("PS3_", "BAKUGAN_", "PAD_", "RECOMPLAUNCHER_", "RL_SESSION"))}
    env.update(LOCALAPPDATA=str(work), PS3_VERBOSE="0", BAKUGAN_BOOT_REPORT=str(report_path))

    def boot(profile, expected_cache):
        report_path.unlink(missing_ok=True)
        result = subprocess.run([str(exe), "--game", str(work / "missing.elf"), "--data", str(profile)],
                                env=env, cwd=work, capture_output=True, timeout=20)
        assert result.returncode != 0, "The fixture must reject the missing ELF"
        report = dict(line.split("=", 1) for line in report_path.read_text().splitlines() if "=" in line)
        assert Path(report["PS3_SHADERCACHE"]) == expected_cache

    profile = work / "new launcher profile"
    cache = profile / "cache/shadercache"
    boot(profile, cache)
    assert {p.name: p.read_bytes() for p in cache.iterdir()} == binaries
    assert (cache.parent / ".standalone-shadercache-imported").is_file()

    for p in cache.iterdir():
        p.unlink()
    cache.rmdir()
    boot(profile, cache)
    assert not any(cache.iterdir()), "Clearing the profile cache must not reimport standalone files"

    existing = work / "existing launcher profile"
    cache = existing / "cache/shadercache"
    cache.mkdir(parents=True)
    (cache / "pso_v1_local.bin").write_bytes(b"newer profile pipeline")
    boot(existing, cache)
    assert {p.name: p.read_bytes() for p in cache.iterdir()} == {
        **binaries, "pso_v1_local.bin": b"newer profile pipeline"}

    diagnostic = work / "diagnostic cache"
    env["PS3_SHADERCACHE"] = str(diagnostic)
    profile = work / "diagnostic launcher profile"
    boot(profile, diagnostic)
    assert not profile.exists() and not diagnostic.exists(), "An explicit override opts out of seeding"
    assert {name: (standalone / name).read_bytes() for name in binaries} == binaries


def main():
    root = Path(__file__).resolve().parent.parent
    exe = root / "bakugan-recomp/build/BakuganRecomp.exe"
    with tempfile.TemporaryDirectory(prefix="bakugan-player-boot-") as directory:
        work = Path(directory)
        config = work / "BakuganRecomp/player.ini"
        config.parent.mkdir()
        contents = (
            "[Player]\nVersion=1\nLanguage=es\n{player_cfg}[Graphics]\n"
            "Output=1080p\nFSR=fsr1\nAAMode=smaa\nSharpness=0.8\nAnisotropy=8\n"
            "Window=windowed\n{graphics}[Input]\n{input_cfg}[Keyboard]\nkeymap_version=2\n14=key:66\n")
        for player_cfg, graphics, input_cfg, overrides, expected_frame_gen, expected_prompts in (
            ("", "", "", {}, "off", "auto"),
            ("unlock_hidden_bakugan=off\n", "", "", {}, "off", "auto"),
            ("unlock_hidden_bakugan=off\n", "", "", {"PS3_UNLOCK_HIDDEN_BAKUGAN": "on"}, "off", "auto"),
            ("unlock_hidden_bakugan=on\n", "", "", {"PS3_UNLOCK_HIDDEN_BAKUGAN": "0"}, "off", "auto"),
            ("unlock_hidden_bakugan=invalid\n", "", "", {}, "off", "auto"),
            ("", "FPS=60\n", "", {}, "off", "auto"),
            ("", "FPS=120\nframe_gen=fsr3\n", "", {}, "fsr3", "auto"),
            ("", "FPS=60\n", "", {"PS3_FPS_CAP": "90"}, "off", "auto"),
            ("", "FPS=invalid\n", "", {}, "off", "auto"),
            ("", "frame_gen=fsr3\ndisplay_mode=fullscreen\n", "", {}, "fsr3", "auto"),
            ("", "display_mode=borderless\n", "", {"PS3_WINDOW_MODE": "windowed"}, "off", "auto"),
            ("", "frame_gen=fsr3\n", "", {"PS3_FRAME_GEN": "off", "PS3_OUTPUT": "720p", "PS3_FSR": "0",
                                          "PS3_AA": "off", "PS3_FSR_SHARPNESS": "0.25", "PS3_ANISO": "4",
                                          "PS3_LANG": "de"}, "off", "auto"),
            ("", "frame_gen=off\n", "", {"PS3_FRAME_GEN": "fsr3"}, "fsr3", "auto"),
            ("", "frame_gen=fsr3\n", "", {"PS3_FRAME_GEN": "invalid"}, "fsr3", "auto"),
            ("", "frame_gen=invalid\n", "", {"PS3_FRAME_GEN": "invalid"}, "off", "auto"),
            ("", "", "button_prompts=auto\n", {}, "off", "auto"),
            ("", "", "button_prompts=playstation\n", {}, "off", "playstation"),
            ("", "", "button_prompts=xbox\n", {}, "off", "xbox"),
            ("", "", "button_prompts=nintendo\n", {}, "off", "nintendo"),
            ("", "", "button_prompts=keyboard_mouse\n", {}, "off", "keyboard_mouse"),
            ("", "", "button_prompts=invalid\n", {}, "off", "auto"),
            ("", "", "button_prompts=xbox\n", {"PS3_BUTTON_PROMPTS": "Nintendo"}, "off", "nintendo"),
            ("", "", "button_prompts=xbox\n", {"PS3_BUTTON_PROMPTS": "playstation"}, "off", "playstation"),
            ("", "", "button_prompts=xbox\n", {"PS3_BUTTON_PROMPTS": "invalid"}, "off", "xbox"),
        ):
            config.write_text(contents.format(player_cfg=player_cfg, graphics=graphics, input_cfg=input_cfg), encoding="ascii")
            report_path = work / "boot.txt"
            report_path.unlink(missing_ok=True)
            env = {k: v for k, v in os.environ.items()
                   if not k.startswith(("PS3_", "BAKUGAN_", "PAD_", "RECOMPLAUNCHER_", "RL_SESSION"))}
            env.update(LOCALAPPDATA=str(work), PS3_GAMEDATA_ROOT=str(work / "gamedata"),
                       PS3_VERBOSE="0", BAKUGAN_BOOT_REPORT=str(report_path))
            env.update(overrides)
            result = subprocess.run([str(exe), str(work / "missing.elf")],
                                    env=env, cwd=work, capture_output=True, timeout=20)
            assert result.returncode != 0, "The fixture must reject the missing ELF"
            report = dict(line.split("=", 1) for line in
                          report_path.read_text().splitlines() if "=" in line)
            expected = dict(PS3_OUTPUT="1080p", PS3_FSR="fsr1", PS3_AA="smaa", PS3_LANG="es",
                            PS3_ANISO="8", PS3_WINDOW_MODE="windowed", PS3_FPS_CAP="30")
            if "display_mode=fullscreen" in graphics:
                expected["PS3_WINDOW_MODE"] = "fullscreen"
            expected.update(overrides)
            expected["PS3_FRAME_GEN"] = expected_frame_gen
            expected["PS3_BUTTON_PROMPTS"] = expected_prompts
            expected["PS3_UNLOCK_HIDDEN_BAKUGAN"] = "on"
            for key, value in expected.items():
                assert report[key] == value, f"{key}: expected {value}, got {report[key]}"
            expected_sharp = float(overrides.get("PS3_FSR_SHARPNESS", "0.8"))
            assert abs(float(report["PS3_FSR_SHARPNESS"]) - expected_sharp) < 0.001
            assert report["PS3_PLAYER_CONFIG"] == str(config), "Custom keys in Auto mode must be applied"
            for effect in ("fsr3", "opticalflow", "frameinterpolation"):
                assert int(report[f"ffx_{effect}_version"]) > 0
            assert int(report["ffx_dx12_scratch_bytes"]) > 0

        config.write_text(contents.format(player_cfg="", graphics="", input_cfg="")
                          .replace("keymap_version=2\n", ""), encoding="ascii")
        report_path.unlink()
        env.pop("PS3_BUTTON_PROMPTS", None)
        result = subprocess.run([str(exe), str(work / "missing.elf")],
                                env=env, cwd=work, capture_output=True, timeout=20)
        assert result.returncode != 0
        migrated = config.read_text(encoding="ascii")
        assert "keymap_version=2\n" in migrated and "14=key:88\n" in migrated
        assert "10=key:49\n" in migrated and "11=key:50\n" in migrated
        assert "PS3_PLAYER_CONFIG=<unset>" in report_path.read_text()
        check_shadercache_seed(exe, work)
    print("PASS: player.ini graphics, keyboard migration, environment precedence, FidelityFX, and shader-cache seeding")


if __name__ == "__main__":
    main()
