"""Package the native launcher themes plugin and update the mods catalog."""
import argparse
import hashlib
import json
from pathlib import Path
import zipfile

ROOT = Path(__file__).resolve().parents[1]
MANIFEST = ROOT / "bakugan-recomp/plugins/themes/mod.json"
CATALOG = ROOT / "tools/mods_catalog.json"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, default=ROOT / "bakugan-recomp/build")
    parser.add_argument("--out", type=Path, default=ROOT / "dist/themes")
    parser.add_argument("--catalog", action="store_true")
    args = parser.parse_args()

    manifest = json.loads(MANIFEST.read_text(encoding="utf8"))
    version = manifest["version"]
    dll = args.build_dir / manifest["dll"]
    if not dll.is_file():
        raise SystemExit(f"Missing {dll}; build BakuganThemes first")
    args.out.mkdir(parents=True, exist_ok=True)
    archive = args.out / f"bakugan-themes-{version}.zip"
    with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as z:
        for name, data in (
            ("themes/mod.json", MANIFEST.read_bytes()),
            (f"themes/{manifest['dll']}", dll.read_bytes()),
        ):
            info = zipfile.ZipInfo(name, date_time=(2026, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = 0o644 << 16
            z.writestr(info, data)
    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    print(archive.name, archive.stat().st_size, digest)

    if args.catalog:
        catalog = json.loads(CATALOG.read_text(encoding="utf8"))
        entry = next((m for m in catalog["mods"] if m.get("id") == "themes"), None)
        if entry is None:
            entry = {"id": "themes"}
            catalog["mods"].append(entry)
        entry.update({
            "kind": "plugin",
            "version": version,
            "tag": f"themes-{version}",
            "url": f"https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/releases/download/themes-{version}/bakugan-themes-{version}.zip",
            "sha256": digest,
            "page": f"https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/releases/tag/themes-{version}",
            "install_dir": "themes",
            "zip_prefix": "themes/",
            "size_mb": max(1, round(archive.stat().st_size / 1048576)),
            "pal_only": False,
            "min_port_version": "1.5.3.2",
            "name_es": "Temas del launcher",
            "name_en": "Launcher themes",
            "desc_es": "Añade temas visuales al launcher. Incluye Tokyo Night y Tokyo Night Storm; se actualiza sin recompilar el launcher.",
            "desc_en": "Adds visual themes to the launcher. Includes Tokyo Night and Tokyo Night Storm; updates without rebuilding the launcher.",
        })
        CATALOG.write_text(json.dumps(catalog, ensure_ascii=False, indent=4) + "\n", encoding="utf8")


if __name__ == "__main__":
    main()
