"""Check player.ini through the real runner before loading any game data."""
import configparser
import os
from pathlib import Path
import subprocess
import tempfile


def main():
    root = Path(__file__).resolve().parent.parent
    build = root / "bakugan-recomp/build"
    exe = build / "BakuganRecomp.exe"
    with tempfile.TemporaryDirectory(prefix="bakugan-player-boot-") as directory:
        work = Path(directory)
        config = work / "BakuganRecomp/player.ini"
        config.parent.mkdir()
        contents = (
            "[Player]\nVersion=1\nLanguage=es\n{player_cfg}[Graphics]\n"
            "RenderResolution=720p\nOutput=2160p\nFSR=fsr1\nAAMode=smaa\nAnisotropy=8\n"
            "Window=windowed\n{graphics}[Input]\n{input_cfg}[Keyboard]\nkeymap_version=3\n14=key:66\n")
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
            ("", "display_mode=fullscreen\n", "", {"PS3_RENDER_SCALE": "3"}, "off", "auto"),
            ("", "frame_gen=fsr3\n", "", {"PS3_RENDER_SCALE": "2"}, "fsr3", "auto"),
            ("", "frame_gen=fsr3\n", "", {"PS3_RENDER_SCALE": "1"}, "fsr3", "auto"),
            ("", "frame_gen=fsr3\n", "", {"PS3_FRAME_GEN": "off", "PS3_RENDER_RESOLUTION": "1080p",
                                          "PS3_AA": "off", "PS3_ANISO": "4",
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
            expected = dict(PS3_RENDER_RESOLUTION="720p", PS3_AA="smaa", PS3_LANG="es",
                            PS3_ANISO="8", PS3_WINDOW_MODE="windowed", PS3_FPS_CAP="30")
            if "display_mode=fullscreen" in graphics:
                expected["PS3_WINDOW_MODE"] = "fullscreen"
            expected.update(overrides)
            if "PS3_RENDER_SCALE" in overrides:
                expected["PS3_RENDER_RESOLUTION"] = f"{720 * int(overrides['PS3_RENDER_SCALE'])}p"
            expected["PS3_FRAME_GEN"] = expected_frame_gen
            expected["PS3_BUTTON_PROMPTS"] = expected_prompts
            expected["PS3_UNLOCK_HIDDEN_BAKUGAN"] = "on"
            for key, value in expected.items():
                assert report[key] == value, f"{key}: expected {value}, got {report[key]}"
            assert report["PS3_PLAYER_CONFIG"] == str(config), "Custom keys in Auto mode must be applied"
            for effect in ("fsr3", "opticalflow", "frameinterpolation"):
                assert int(report[f"ffx_{effect}_version"]) > 0
            assert int(report["ffx_dx12_scratch_bytes"]) > 0

        def boot(program, args):
            report_path.unlink(missing_ok=True)
            env.pop("PS3_BUTTON_PROMPTS", None)
            result = subprocess.run([str(program), *map(str, args)],
                                    env=env, cwd=work, capture_output=True, timeout=20)
            assert result.returncode == 1, (result.args, result.stdout, result.stderr)
            return dict(line.split("=", 1) for line in report_path.read_text().splitlines() if "=" in line)

        # A native GLB package without legacy manifest.json/PMDs must activate mode 6.
        female = config.parent / "mods/female_mc"
        (female / "mod.json").parent.mkdir(parents=True, exist_ok=True)
        (female / "mod.json").write_text(
            '{"id":"female_mc","region":"BLES00758","kind":"data",'
            '"min_port_version":"1.5.3.3","version":"1.1"}\n',
            encoding="utf-8",
        )
        for name in ("character.json", "body/base.glb", "textures/eye_00.png",
                     "voices/english/gv_hero.pas", "voices/spanish/gv_hero.pas"):
            path = female / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(b"{}")
        env.pop("NATIVE_CHAR_MANIFEST", None)
        for enabled, forced, expected_mode in ((1, None, "6"), (1, "0", "0"), (0, "6", "0")):
            config.write_text(contents.format(player_cfg="", graphics="", input_cfg="") +
                              f"[Mods]\nFemaleMC={enabled}\n", encoding="ascii")
            if forced is None:
                env.pop("NATIVE_CHAR", None)
            else:
                env["NATIVE_CHAR"] = forced
            report = boot(exe, [work / "missing.elf"])
            assert report["PS3_MOD_FEMALE_MC"] == str(enabled)
            assert report["NATIVE_CHAR"] == expected_mode
            if expected_mode == "6":
                manifest = Path(report["NATIVE_CHAR_MANIFEST"])
                assert manifest == female / "character.json"
                assert (manifest.parent / "body/base.glb").is_file()
        env.pop("NATIVE_CHAR", None)

        legacy = contents.format(player_cfg="", graphics="display_mode=fullscreen\n",
                                 input_cfg="button_prompts=nintendo\nPcControls=1\n")
        legacy += "[Gamepad]\n14=button:2\n[Gamepad.Nintendo]\n14=button:3\n[User]\nExtra=old\n"
        store_dir = work / "store profile"
        store_dir.mkdir()
        for incoming, program, args, old_marker, encoding in (
            (config, exe, [work / "missing.elf"], "", "utf-16"),
            (config, exe, [work / "missing.elf"], "keymap_version=2\n", "utf-16"),
            (store_dir / "player.ini", build / "BakuganLauncher.exe",
             ["--play", "--game", work / "missing.elf", "--data", store_dir], "keymap_version=2\n", "utf-8"),
        ):
            incoming.write_text(legacy.replace("keymap_version=3\n", old_marker), encoding="ascii")
            data_root = incoming.parent
            sentinels = {
                data_root / "dev_hdd0/home/00000001/savedata/test-save": b"savedata",
                data_root / "trophies/NPWR00874.json": b'{"existing_progress":true}',
            }
            for path, data in sentinels.items():
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(data)
            report = boot(program, args)
            assert report["PS3_WINDOW_MODE"] == "borderless"
            assert report["PS3_RENDER_RESOLUTION"] == "1080p"
            assert report["PS3_BUTTON_PROMPTS"] == "auto"
            if program == exe:
                assert report["PS3_PLAYER_CONFIG"] == "<unset>"
            migrated = configparser.ConfigParser()
            migrated.read_string(incoming.read_text(encoding=encoding))
            assert migrated["Keyboard"]["keymap_version"] == "3"
            assert migrated["Keyboard"]["14"] == "key:88"
            assert migrated["Keyboard"]["10"] == "key:49" and migrated["Keyboard"]["11"] == "key:50"
            assert migrated["Player"]["Language"] == "auto"
            assert migrated["Graphics"]["display_mode"] == "borderless"
            assert "User" not in migrated and "Gamepad" not in migrated
            for profile in ("PlayStation", "Xbox", "Nintendo", "Generic"):
                bindings = migrated[f"Gamepad.{profile}"]
                assert len(bindings) == 25 and bindings["14"] == "button:0"

            migrated["Graphics"]["display_mode"] = "fullscreen"
            migrated["Graphics"]["RenderResolution"] = "2160p"
            migrated["Keyboard"]["14"] = "key:66"
            migrated["Gamepad.Nintendo"]["14"] = "button:2"
            migrated["User"] = {"Extra": "keep"}
            with incoming.open("w", encoding=encoding) as file:
                migrated.write(file)
            customized = incoming.read_bytes()
            report = boot(program, args)
            assert report["PS3_WINDOW_MODE"] == "fullscreen"
            assert report["PS3_RENDER_RESOLUTION"] == "2160p"
            assert report["PS3_PLAYER_CONFIG"] == str(incoming)
            assert incoming.read_bytes() == customized
            for path, data in sentinels.items():
                assert path.read_bytes() == data
    print("PASS: player.ini reset once, v3 overrides, saves and trophies, launcher --data, and FidelityFX linkage")


if __name__ == "__main__":
    main()
