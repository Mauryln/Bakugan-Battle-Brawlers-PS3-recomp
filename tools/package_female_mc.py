"""Package the Female MC working assets as a Mods-tab / RecompStore mod."""
from __future__ import annotations

import argparse
import hashlib
import json
import shutil
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
ACTORS = ("runo", "julie", "chan_lee", "jewls", "jenny", "alice")
LANGUAGES = ("english", "german", "french", "spanish", "italian", "dutch", "swedish")
VOICE_IDS = {"english": 2131, "german": 2149, "french": 2167, "spanish": 2185,
             "italian": 2203, "dutch": 2221, "swedish": 2239}
VERSION = "1.0"
ID = "female_mc"


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def build(work: Path, profile: str, out: Path) -> dict:
    if out.exists():
        shutil.rmtree(out)
    out.mkdir(parents=True)
    slots_manifest = json.loads((work / profile / "slots/manifest.json").read_text(encoding="utf-8"))
    animations_manifest = json.loads((work / "animations/manifest.json").read_text(encoding="utf-8"))
    voices_manifest = json.loads((work / "voices/manifest.json").read_text(encoding="utf-8"))
    files = {}

    def add(source: Path, relative: str, role: str) -> None:
        target = out / relative
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, target)
        files[relative] = {"path": relative, "role": role, "size": target.stat().st_size,
                           "sha256": sha256(target)}

    profiles_manifests = {
        actor: json.loads((work / actor / "slots/manifest.json").read_text(encoding="utf-8"))
        for actor in ACTORS
    }
    merged_slots = {}
    for asset in range(2577, 2593):
        key = str(asset)
        if key not in profiles_manifests[profile]["entries"]:
            raise ValueError(f"Shared slot {asset} missing from {profile}")
        merged_slots[asset] = (profile, profiles_manifests[profile]["entries"][key]["description"])
    for style, actor in enumerate(ACTORS):
        entries = profiles_manifests[actor]["entries"]
        ids = [2593 + style, 2671 + style, 2764 + style]
        ids += list(range(2599 + 6 * style, 2599 + 6 * style + 6))
        ids += list(range(2635 + 6 * style, 2635 + 6 * style + 6))
        ids += list(range(2677 + 6 * style, 2677 + 6 * style + 6))
        ids += list(range(2713 + 6 * style, 2713 + 6 * style + 6))
        ids += list(range(2770 + 6 * style, 2770 + 6 * style + 6))
        if actor == "runo":
            ids += list(range(2806, 2812))
        elif actor == "julie":
            ids += list(range(2812, 2818))
        for asset in ids:
            key = str(asset)
            if key not in entries:
                raise ValueError(f"{actor} slot {asset} missing for style {style}")
            if asset in merged_slots:
                raise ValueError(f"Duplicate merged slot {asset}")
            merged_slots[asset] = (actor, entries[key]["description"])
    slot_sources = {}
    for asset, (actor, description) in sorted(merged_slots.items()):
        add(work / actor / "slots" / f"{asset}.bin", f"d00/{asset}.bin",
            f"merged slot ({actor}, style {ACTORS.index(actor)}): {description}")
        slot_sources[str(asset)] = actor
    for entry in animations_manifest["animations"]:
        asset = entry["d00_id"]
        add(work / "animations/motion" / f"{asset}.bin", f"d00/{asset}.bin",
            f"animation ({entry['kind']}): {entry['path']}")
    for language in LANGUAGES:
        add(work / "voices" / language / "gv_hero.pas",
            f"voices/{language}/gv_hero.pas", f"hero voice bank ({language})")
    add(work / "voices/manifest.json", "voices/manifest.json", "voice work manifest")
    add(work / "animations/manifest.json", "animations/manifest.json", "animation work manifest")
    for actor in ACTORS:
        actor_manifest = json.loads((work / actor / "slots/manifest.json").read_text(encoding="utf-8"))
        for asset, entry in sorted(actor_manifest["entries"].items(), key=lambda item: int(item[0])):
            add(work / actor / "slots" / f"{asset}.bin", f"profiles/{actor}/slots/{asset}.bin",
                f"{actor} slot candidate: {entry['description']}")
        add(work / actor / "slots/manifest.json", f"profiles/{actor}/slots/manifest.json",
            f"{actor} slot manifest")
        add(work / actor / "colors/manifest.json", f"profiles/{actor}/colors/manifest.json",
            f"{actor} color manifest (palette integrator/alphanumeric order)")

    from build_female_mc_icons import build_icons, decompress_segs

    def load(index):
        return decompress_segs((out / f"d00/{index}.bin").read_bytes())

    icons = work / "icons"
    icons.mkdir(exist_ok=True)
    icon_ids = []
    for index, payload in build_icons(load, ROOT / "game/PS3_GAME/USRDIR"):
        path = icons / f"{index}.bin"
        path.write_bytes(payload)
        add(path, f"d00/{index}.bin", "edit2 clothing thumbnails")
        icon_ids.append(index)
    parameters = voices_manifest["parameters"]
    mod_metadata = {
        "format": 1,
        "id": ID,
        "kind": ID,
        "version": VERSION,
        "name_es": "Protagonista femenina",
        "name_en": "Female Protagonist",
        "desc_es": "Sustituye al protagonista editable por una protagonista femenina "
                   "(Runo como perfil activo) con 24 selectores, color por atributo, "
                   "animaciones ajustadas y voces en los 7 idiomas. No toca partidas ni archivos originales.",
        "desc_en": "Replaces the editable male protagonist with a female protagonist "
                   "(Runo active profile) with all 24 appearance selectors, attribute colors, "
                   "adapted animations and voices in all 7 languages. Saves and original files stay untouched.",
        "region": "BLES00758",
        "min_port_version": "1.5.3",
        "pal_only": True,
        "profile": profile,
        "voice_parameters": parameters,
        "save_layout": {"file": "PLAYER.BIN", "appearance_offset": "0x31BC", "appearance_bytes": 48,
                        "modified": False},
        "removal": "deleting the installed female_mc directory and disabling Mods/FemaleMC is clean",
    }
    (out / "mod.json").write_text(json.dumps(mod_metadata, ensure_ascii=False, indent=2) + "\n",
                                  encoding="utf-8")
    files["mod.json"] = {"path": "mod.json", "role": "mod metadata", "size": (out / "mod.json").stat().st_size,
                         "sha256": sha256(out / "mod.json")}
    readme = (
        "Female Protagonist mod (female_mc) for Bakugan: Battle Brawlers v1.5.3 (PAL BLES00758).\n"
        "Enable it from BakuganLauncher.exe -> Mods -> Female Protagonist -> Enable this mod.\n"
        "The mod only overrides D00 entries in memory and the active voice bank; it never edits\n"
        "D00.ARC, D00.BIN, PLAYER.BIN or the running game files. Disable it to return to the\n"
        "original male protagonist immediately.\n"
    )
    (out / "README.txt").write_text(readme, encoding="utf-8")
    files["README.txt"] = {"path": "README.txt", "role": "readme", "size": (out / "README.txt").stat().st_size,
                           "sha256": sha256(out / "README.txt")}
    manifest = {
        "format": 1,
        "id": ID,
        "kind": ID,
        "version": VERSION,
        "active_profile": profile,
        "replacement_mode": "non-destructive D00 overlay + language voice banks",
        "target_port": "v1.5.3",
        "region": "BLES00758",
        "paths": {
            "d00_overlay": "d00/",
            "voices": "voices/<language>/gv_hero.pas",
            "profiles": "profiles/<actor>/slots/",
        },
        "counts": {
            "active_d00": len([p for p in files if p.startswith("d00/")]),
            "active_slots": len(slot_sources),
            "active_animations": len(animations_manifest["animations"]),
            "voices": len(LANGUAGES),
            "profiles": len(ACTORS),
            "profile_slots": sum(len(profiles_manifests[a]["entries"]) for a in ACTORS),
        },
        "d00_ids": {
            "icons": icon_ids,
            "slots": sorted(int(k) for k in slot_sources),
            "animations": [entry["d00_id"] for entry in animations_manifest["animations"]],
            "voices": VOICE_IDS,
        },
        "slot_sources": slot_sources,
        "voice_parameters": parameters,
        "attribute_colors": {
            "mode": "preserve MC selector order 0..5 and material bindings",
            "selectors": [14, 15, 17, 18],
            "attributes": ["Pyrus", "Aquos", "Ventus", "Subterra", "Haos", "Darkus"],
            "note": "The EBOOT attribute-to-selector assignment acts on the same model 17 slots and "
                    "PMA/PTE bindings; PLAYER.BIN+0x31BC is never rewritten by this mod.",
        },
        "player_bin": {"offset": "0x31BC", "bytes": 48, "modified": False},
        "install": {"target": "<profile>/mods/female_mc", "remove": "delete target directory",
                    "originals_modified": False},
        "files": [files[key] for key in sorted(files)],
    }
    manifest_path = out / "manifest.json"
    manifest_path.write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    checksums = []
    for path in sorted(p for p in out.rglob("*") if p.is_file()):
        checksums.append(f"{sha256(path)}  {path.relative_to(out).as_posix()}")
    (out / "checksums.sha256").write_text("\n".join(checksums) + "\n", encoding="utf-8")
    return manifest


def make_zip(package: Path, archive: Path, prefix: str) -> str:
    archive.parent.mkdir(parents=True, exist_ok=True)
    temp = archive.with_suffix(".tmp")
    with zipfile.ZipFile(temp, "w", compression=zipfile.ZIP_DEFLATED) as z:
        for path in sorted(p for p in package.rglob("*") if p.is_file()):
            rel = path.relative_to(package).as_posix()
            info = zipfile.ZipInfo(prefix + rel, date_time=(1980, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = 0o644 << 16
            z.writestr(info, path.read_bytes())
    temp.replace(archive)
    digest = sha256(archive)
    archive.with_suffix(".zip.sha256").write_text(f"{digest}  {archive.name}\n", encoding="ascii")
    return digest


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, default=ROOT / "mods/female-mc/work")
    parser.add_argument("--profile", default="runo", choices=ACTORS)
    parser.add_argument("--out", type=Path, default=ROOT / "mods/female-mc/package/female_mc")
    parser.add_argument("--zip", type=Path, default=ROOT / "dist/mods/bakugan-female-mc-1.0.zip")
    parser.add_argument("--stage", type=Path, help="Extract/copy the package to an app bundled_mods/<id> directory")
    parser.add_argument("--payload", type=Path, help="Stage under <payload>/bundled_mods/female_mc")
    args = parser.parse_args()
    manifest = build(args.work, args.profile, args.out)
    digest = make_zip(args.out, args.zip, "female_mc/")
    for stage_root in [p for p in (args.stage, args.payload / "bundled_mods/female_mc" if args.payload else None)
                       if p is not None]:
        if stage_root.exists():
            shutil.rmtree(stage_root)
        shutil.copytree(args.out, stage_root)
        (stage_root / ".mod_version").write_text(f"version={VERSION}\nsha256={digest}\n", encoding="ascii")
        (stage_root / ".installed").write_text(digest, encoding="ascii")
        print(f"Staged {stage_root}")
    print(f"Package: {args.out}")
    print(f"Zip: {args.zip} sha256={digest} size_mb={max(1, round(args.zip.stat().st_size / 1048576))}")
    print(f"Active D00: {manifest['counts']['active_d00']} files; profiles slots: {manifest['counts']['profile_slots']}")


if __name__ == "__main__":
    main()
