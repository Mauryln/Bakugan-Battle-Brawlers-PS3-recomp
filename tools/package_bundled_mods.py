"""Build the two PAL release assets and optionally stage their offline copies."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import zipfile

ROOT = Path(__file__).resolve().parents[1]
CATALOG = ROOT / "tools/mods_catalog.json"
SOURCES = {
    "white_naga": ROOT / "mods/white-naga",
    "alice_hal_g": ROOT / "analysis/alice_hal_g/players",
    "female_mc": ROOT / "mods/female-mc/package/female_mc",
}


def files_for(name, source):
    if name == "female_mc":
        for path in sorted(p for p in source.rglob("*") if p.is_file()):
            yield path.relative_to(source).as_posix()
        return
    if name == "white_naga":
        yield "ATTRIBUTION.txt"
        yield "manifest.json"
        for index in (*range(811, 817), 3599, 4016):
            yield f"{index}.bin"
        return
    yield "players.json"
    yield "battle_slots.bin"
    for index in range(2321, 2329):
        yield f"selector/{index}.bin"
    hdps = sorted((source / "hd_textures").glob("*.hdp"))
    if not hdps:
        raise SystemExit("no selector .hdp deltas found; run tools/hd_pack_extra_players.py first")
    for hdp_file in hdps:
        yield f"hd_textures/{hdp_file.name}"
    players = json.loads((source / "players.json").read_text(encoding="utf8"))
    for actor, events in (("alice", ("praise", "reaction", "throw", "retry")),
                          ("hal_g", ("challenge", "chuckle", "select", "win"))):
        yield f"selector/{actor}.rgba"
        yield f"selector/{actor}.mesh"
        data = players[actor]
        if len(data["motions"]) != 33 or len(data["voices"]) != 7:
            raise ValueError(actor)
        yield data["menu"]
        for path in [data["bundle"], *data["motions"]]:
            yield path
            if actor == "alice":
                yield "ventus/" + Path(path).name
        if actor == "hal_g":
            for index in data["moani_d00"]:
                yield f"hal_g/{index}.pen"
        for language, voices in data["voices"].items():
            for cue in voices:
                yield f"{actor}/{language}/{cue}.past"
            for event in events:
                yield f"{actor}/{language}/{event}.gv"


def package(out, payload=None):
    out.mkdir(parents=True, exist_ok=True)
    catalog = json.loads(CATALOG.read_text(encoding="utf8"))
    for name, source in SOURCES.items():
        entry = next(m for m in catalog["mods"] if m["id"] == name)
        version = entry["version"]
        archive = out / entry["url"].split("/")[-1]
        prefix = name + "/"
        if entry["zip_prefix"] != prefix or entry["install_dir"] != name:
            raise ValueError(name)
        # package_female_mc.py owns its verified archive with a distinct ZIP layout.
        if not (name == "female_mc" and archive.is_file()):
            with zipfile.ZipFile(archive.with_suffix(".tmp"), "w") as z:
                for rel in sorted(files_for(name, source)):
                    path = source / rel
                    if not path.resolve().is_relative_to(source.resolve()) or not path.stat().st_size:
                        raise ValueError(path)
                    z.writestr(zipfile.ZipInfo(prefix + rel), path.read_bytes(), zipfile.ZIP_DEFLATED)
                if name != "female_mc":
                    z.writestr(zipfile.ZipInfo(prefix + "mod.json"),
                               json.dumps(dict(id=name, version=version, region="BLES00758")))
            archive.with_suffix(".tmp").replace(archive)
        digest = hashlib.sha256(archive.read_bytes()).hexdigest()
        entry["sha256"] = digest
        entry["size_mb"] = max(1, round(archive.stat().st_size / 1048576))
        archive.with_suffix(".zip.sha256").write_text(f"{digest}  {archive.name}\n", encoding="ascii")
        print(archive.name, entry["size_mb"], digest)
        if payload:
            base = payload / "bundled_mods"
            if (base / name).exists():
                shutil.rmtree(base / name)
            with zipfile.ZipFile(archive) as z:
                z.extractall(base)
            (base / name / ".mod_version").write_text(
                f"version={version}\nsha256={digest}\n", encoding="ascii")
    (out / "catalog.json").write_text(json.dumps(catalog, ensure_ascii=False, indent=4) + "\n",
                                      encoding="utf8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, default=ROOT / "dist/mods")
    parser.add_argument("--payload", type=Path)
    args = parser.parse_args()
    package(args.out, args.payload)
