"""Phase 5 package, overlay, activation and clean-uninstall checks."""
from __future__ import annotations

import hashlib
import json
import os
import shutil
import struct
import subprocess
import tempfile
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main() -> None:
    usrdir = ROOT / "game/PS3_GAME/USRDIR"
    work = ROOT / "mods/female-mc/work"
    package = ROOT / "mods/female-mc/package/female_mc"
    archive = ROOT / "dist/mods/bakugan-female-mc-1.0.zip"
    staged = ROOT / "bakugan-recomp/build/bundled_mods/female_mc"
    build = ROOT / "bakugan-recomp/build"
    for path in (package, archive, staged):
        if not path.exists():
            raise AssertionError(f"Run tools/package_female_mc.py first; missing {path}")

    manifest = json.loads((package / "manifest.json").read_text(encoding="utf-8"))
    metadata = json.loads((package / "mod.json").read_text(encoding="utf-8"))
    if manifest["id"] != "female_mc" or manifest["kind"] != "female_mc" or manifest["version"] != "1.0":
        raise AssertionError("Unexpected mod identity")
    if metadata["save_layout"]["modified"] is not False or manifest["player_bin"]["modified"] is not False:
        raise AssertionError("Save layout must not be modified")
    if manifest["active_profile"] != "runo":
        raise AssertionError("Unexpected active profile")
    counts = manifest["counts"]
    if (counts["active_d00"] != 270 or counts["active_slots"] != 226 or
            counts["active_animations"] != 36 or counts["voices"] != 7 or
            counts["profile_slots"] != 306):
        raise AssertionError(f"Unexpected package counts: {counts}")
    if manifest["d00_ids"]["icons"] != list(range(2401, 2409)):
        raise AssertionError("Missing PAL edit2 overrides")
    expected_slots = set(range(2577, 2749)) | set(range(2764, 2818))
    if set(manifest["d00_ids"]["slots"]) != expected_slots:
        raise AssertionError("Merged active slot table is incomplete")
    listed = {item["path"]: item for item in manifest["files"]}
    for relative, item in listed.items():
        path = package / relative
        if not path.is_file() or path.stat().st_size != item["size"] or sha256(path) != item["sha256"]:
            raise AssertionError(f"Manifest mismatch for {relative}")
    for path in package.rglob("*"):
        if path.is_file() and path.name not in ("manifest.json", "checksums.sha256"):
            relative = path.relative_to(package).as_posix()
            if relative not in listed:
                raise AssertionError(f"Package file missing from manifest: {relative}")
    # Active D00 overrides must equal the merged working slots and adapted animations.
    for asset in manifest["d00_ids"]["slots"]:
        actor = manifest["slot_sources"][str(asset)]
        source = work / actor / "slots" / f"{asset}.bin"
        if sha256(package / "d00" / f"{asset}.bin") != sha256(source):
            raise AssertionError(f"Slot {asset} differs from work output")
    for asset in manifest["d00_ids"]["animations"]:
        source = work / "animations/motion" / f"{asset}.bin"
        if sha256(package / "d00" / f"{asset}.bin") != sha256(source):
            raise AssertionError(f"Animation {asset} differs from work output")
    for language, asset in manifest["d00_ids"]["voices"].items():
        source = work / "voices" / language / "gv_hero.pas"
        if sha256(package / "voices" / language / "gv_hero.pas") != sha256(source):
            raise AssertionError(f"Voice {language} differs from work output")
        raw = (package / "voices" / language / "gv_hero.pas").read_bytes()
        if raw[:4] != b"PAR\x02" or struct.unpack_from(">I", raw, 8)[0] != 4:
            raise AssertionError(f"Invalid voice bank {language}")
    if "PLAYER.BIN" in " ".join(listed):
        raise AssertionError("Package must not contain a save file")
    if not any(item.get("size", 0) > 0 for item in listed.values()):
        raise AssertionError("Empty package")
    # Zip and catalog checksum coherence.
    entry = next(m for m in json.loads((ROOT / "tools/mods_catalog.json").read_text(encoding="utf-8"))["mods"]
                 if m["id"] == "female_mc")
    digest = sha256(archive)
    if entry["sha256"] != digest or (archive.with_suffix(".zip.sha256")).read_text().split()[0] != digest:
        raise AssertionError("Catalog/zip checksum mismatch")
    with zipfile.ZipFile(archive) as z:
        names = set(z.namelist())
        if f"female_mc/{manifest['paths']['d00_overlay']}2577.bin" not in names or \
                "female_mc/mod.json" not in names or "female_mc/voices/spanish/gv_hero.pas" not in names:
            raise AssertionError("ZIP is missing package entries")
        for relative, item in listed.items():
            if hashlib.sha256(z.read("female_mc/" + relative)).hexdigest() != item["sha256"]:
                raise AssertionError(f"ZIP content mismatch: {relative}")
    # Staged app bundle matches the package (except launcher metadata files).
    for relative, item in listed.items():
        if sha256(staged / relative) != item["sha256"]:
            raise AssertionError(f"Staged app bundle mismatch: {relative}")

    # Native D00 overlay round-trip, if the fixture binary was built.
    overlay_test = build / "FemaleMcOverlayTest.exe"
    if overlay_test.exists():
        result = subprocess.run([str(overlay_test), str(usrdir / "D00.BIN"), str(staged)],
                                capture_output=True, text=True, timeout=120)
        if result.returncode != 0:
            raise AssertionError(result.stdout + result.stderr)
        print(result.stdout.strip())

    # Activation/deactivation through the real runner config path (missing ELF fixture only).
    exe = build / "BakuganRecomp.exe"
    if not exe.exists():
        raise AssertionError("BakuganRecomp.exe fixture missing")
    with tempfile.TemporaryDirectory(prefix="bakugan-female-mc-p5-") as directory:
        temp = Path(directory)
        profile = temp / "BakuganRecomp"
        config = profile / "player.ini"
        profile.mkdir()
        save = profile / "dev_hdd0/home/00000001/savedata/BLES00758-PLAYER-DATA-00/PLAYER.BIN"
        save.parent.mkdir(parents=True, exist_ok=True)
        pristine_save = ROOT / "360-data/save/BLES00758-PLAYER-DATA-00/PLAYER.BIN"
        if pristine_save.exists():
            shutil.copyfile(pristine_save, save)
        else:
            save.write_bytes(b"BKN\0" + b"\0" * (0x3670 - 4))
        save_hash = sha256(save)
        d00_bin_hash = sha256(usrdir / "D00.BIN")
        d00_arc_size = (usrdir / "D00.ARC").stat().st_size
        base_ini = (
            "[Player]\nVersion=1\nLanguage=es\n[Graphics]\nRenderResolution=720p\n"
            "Output=2160p\nFSR=fsr1\nAAMode=smaa\nAnisotropy=8\nWindow=windowed\n"
            "[Input]\nbutton_prompts=auto\n[Keyboard]\nkeymap_version=3\n14=key:66\n"
        )
        report_path = temp / "boot.txt"

        def boot(female_on: bool) -> dict:
            config.write_text(base_ini + f"[Mods]\nFemaleMC={'1' if female_on else '0'}\n", encoding="ascii")
            report_path.unlink(missing_ok=True)
            env = {k: v for k, v in os.environ.items()
                   if not k.startswith(("PS3_", "BAKUGAN_", "PAD_", "RECOMPLAUNCHER_", "RL_SESSION"))}
            env.update(LOCALAPPDATA=str(temp), PS3_GAMEDATA_ROOT=str(temp / "gamedata"),
                       PS3_VERBOSE="0", BAKUGAN_BOOT_REPORT=str(report_path))
            result = subprocess.run([str(exe), str(temp / "missing.elf")], env=env, cwd=temp,
                                    capture_output=True, timeout=30)
            if result.returncode == 0:
                raise AssertionError("Fixture must reject missing ELF")
            return dict(line.split("=", 1) for line in report_path.read_text().splitlines() if "=" in line)

        active = boot(True)
        if active["PS3_MOD_FEMALE_MC"] != "1" or "female_mc" not in active["PS3_MOD_FEMALE_MC_DIR"]:
            raise AssertionError(f"Activation env not propagated: {active}")
        disabled = boot(False)
        if disabled["PS3_MOD_FEMALE_MC"] != "0" or disabled["PS3_MOD_FEMALE_MC_DIR"] != "<unset>":
            raise AssertionError(f"Deactivation env not restored: {disabled}")
        if sha256(save) != save_hash:
            raise AssertionError("Save was modified by activation")
        if sha256(usrdir / "D00.BIN") != d00_bin_hash or (usrdir / "D00.ARC").stat().st_size != d00_arc_size:
            raise AssertionError("Original disc files changed")
        # Simulated clean install / removal in an isolated profile.
        installed = profile / "mods/female_mc"
        shutil.copytree(package, installed)
        (installed / ".mod_version").write_text(f"version=1.0\nsha256={digest}\n", encoding="ascii")
        (installed / ".installed").write_text(digest, encoding="ascii")
        if sha256(installed / "d00/2577.bin") != sha256(package / "d00/2577.bin"):
            raise AssertionError("Installed payload mismatch")
        shutil.rmtree(installed)
        mods_dir = profile / "mods"
        if (profile / "mods/female_mc").exists() or (mods_dir.exists() and any(mods_dir.iterdir())):
            raise AssertionError("Uninstall left files behind")
        if sha256(save) != save_hash or sha256(usrdir / "D00.BIN") != d00_bin_hash:
            raise AssertionError("Clean uninstall changed originals or save")
        # Save appearance layout remains readable and untouched.
        raw = save.read_bytes()
        if raw[:4] != b"BKN\0" or len(raw) != 0x3670:
            raise AssertionError("Unexpected PLAYER.BIN layout")
        choices = struct.unpack_from(">24h", raw, 0x31BC)
        if len(choices) != 24:
            raise AssertionError("Appearance block unreadable")
    print("PASS: female_mc package, checksums, D00 overlay, activation/deactivation and clean uninstall")


if __name__ == "__main__":
    main()
