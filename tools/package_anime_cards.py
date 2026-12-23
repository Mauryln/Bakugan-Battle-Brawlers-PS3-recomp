"""Package the downloadable Anime Cards mod and update the mods catalog."""
import argparse
import hashlib
import json
from pathlib import Path
import zipfile

ROOT = Path(__file__).resolve().parents[1]
CARDS = ROOT / "bakugan-recomp/assets/launcher/cards"
CATALOG = ROOT / "tools/mods_catalog.json"
VERSION = "1.1"
STYLES = ("anime_cards", "hd_anime_card_back_design")
REQUIRED = (
    "0ef18737970963bd.png",
    "e6e82b363d233698.png",
    "25393db6aded1ec1.png",
    "2bbd13b42d56256f.png",
)


def mod_entry(version):
    return {
        "id": "anime_cards",
        "kind": "anime_cards",
        "version": version,
        "tag": f"anime-cards-{version}",
        "url": f"https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/releases/download/anime-cards-{version}/bakugan-anime-cards-{version}.zip",
        "page": f"https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/releases/tag/anime-cards-{version}",
        "install_dir": "anime_cards",
        "zip_prefix": "anime_cards/",
        "min_port_version": "1.5.3.2",
        "name_es": "Cartas del anime",
        "name_en": "Anime Cards",
        "desc_es": "Elige un diseño y pulsa Guardar o Jugar. Anime y Anime HD incluyen el frente de la carta Gate. Actualizable desde Mods.",
        "desc_en": "Choose a design and press Save or Play. Anime and Anime HD include the Gate Card front. Updatable from Mods.",
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--version", default=VERSION)
    parser.add_argument("--out", type=Path, default=ROOT / "dist/anime_cards")
    parser.add_argument("--catalog", action="store_true")
    args = parser.parse_args()

    files = {}
    for style in STYLES:
        for name in REQUIRED:
            path = CARDS / style / name
            if not path.is_file():
                raise SystemExit(f"Missing {path}; run tools/build_anime_cards.py first")
            files[f"anime_cards/{style}/{name}"] = path
        preview = CARDS / f"{style}.png"
        if not preview.is_file():
            raise SystemExit(f"Missing {preview}; run tools/build_anime_cards.py first")
        files[f"anime_cards/{style}.png"] = preview
    files["anime_cards/mod.json"] = json.dumps(
        {"id": "anime_cards", "version": args.version, "kind": "anime_cards"},
        ensure_ascii=False, indent=4).encode("utf8") + b"\n"

    args.out.mkdir(parents=True, exist_ok=True)
    archive = args.out / f"bakugan-anime-cards-{args.version}.zip"
    with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for name in sorted(files):
            info = zipfile.ZipInfo(name, date_time=(2026, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = 0o644 << 16
            data = files[name]
            z.writestr(info, data.read_bytes() if isinstance(data, Path) else data)
    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    size_mb = max(1, round(archive.stat().st_size / 1048576))
    print(archive)
    print(f"sha256={digest}")
    print(f"size_mb={size_mb}")

    if args.catalog:
        catalog = json.loads(CATALOG.read_text(encoding="utf8"))
        entry = mod_entry(args.version)
        entry["sha256"] = digest
        entry["size_mb"] = size_mb
        for index, mod in enumerate(catalog["mods"]):
            if mod.get("id") == "anime_cards":
                # Keep the canonical key order used by the release catalog.
                order = ["id", "kind", "version", "tag", "url", "sha256", "page",
                         "install_dir", "zip_prefix", "size_mb", "pal_only",
                         "min_port_version", "name_es", "name_en", "desc_es", "desc_en"]
                merged = dict(entry)
                merged.setdefault("pal_only", False)
                merged["sha256"] = digest
                merged["size_mb"] = size_mb
                catalog["mods"][index] = {key: merged[key] for key in order if key in merged}
                break
        else:
            raise SystemExit("anime_cards entry not found in catalog")
        CATALOG.write_text(json.dumps(catalog, ensure_ascii=False, indent=4) + "\n",
                           encoding="utf8")


if __name__ == "__main__":
    main()
