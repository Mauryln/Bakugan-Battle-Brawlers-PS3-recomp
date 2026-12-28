"""Package the Arena Continua game plugin and update the mods catalog."""
import argparse
import hashlib
import json
from pathlib import Path
import zipfile

ROOT = Path(__file__).resolve().parents[1]
MANIFEST = ROOT / "bakugan-recomp/plugins/arena_continua/mod.json"
CATALOG = ROOT / "tools/mods_catalog.json"
MOD_ID = "arena_continua"
MODS_REPO = "Mauryln/Bakugan-Battle-Brawlers-PS3-Mods"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, default=ROOT / "bakugan-recomp/build")
    parser.add_argument("--out", type=Path, default=ROOT / "dist/arena_continua")
    parser.add_argument("--catalog", action="store_true")
    args = parser.parse_args()

    manifest_bytes = MANIFEST.read_bytes()
    manifest = json.loads(manifest_bytes.decode("utf-8"))
    if manifest.get("id") != MOD_ID or manifest.get("kind") != "plugin":
        raise SystemExit("Unexpected Arena Continua manifest")
    version = manifest["version"]
    dll = args.build_dir / manifest["dll"]
    if not dll.is_file():
        raise SystemExit(f"Missing {dll}; build BakuganArena first")

    args.out.mkdir(parents=True, exist_ok=True)
    archive = args.out / f"bakugan-arena-continua-{version}.zip"
    prefix = f"{MOD_ID}/"
    with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as z:
        for name, data in (
            (f"{prefix}mod.json", manifest_bytes),
            (f"{prefix}{manifest['dll']}", dll.read_bytes()),
        ):
            info = zipfile.ZipInfo(name, date_time=(2026, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = 0o644 << 16
            z.writestr(info, data)
    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    print(archive.name, archive.stat().st_size, digest)

    if args.catalog:
        catalog = json.loads(CATALOG.read_text(encoding="utf-8"))
        entry = next((m for m in catalog["mods"] if m.get("id") == MOD_ID), None)
        if entry is None:
            entry = {"id": MOD_ID}
            catalog["mods"].append(entry)
        entry.pop("b2_url", None)
        tag = f"arena-enhancement-{version}"
        entry.update({
            "kind": "plugin",
            "version": version,
            "tag": tag,
            "url": f"https://github.com/{MODS_REPO}/releases/download/{tag}/{archive.name}",
            "page": f"https://github.com/{MODS_REPO}/releases/tag/{tag}",
            "sha256": digest,
            "install_dir": MOD_ID,
            "zip_prefix": prefix,
            "size_mb": max(1, round(archive.stat().st_size / 1048576)),
            "pal_only": False,
            "min_port_version": "1.5.3.3",
            "filename": archive.name,
            "name_es": "Arena Enhancement",
            "name_en": "Arena Enhancement",
            "desc_es": (
                "Mantiene visibles a los combatientes y quita el desenfoque de la arena; "
                "anima los lanzamientos con bancos privados generados desde tu propio D00. "
                "Activalo desde Mods y reinicia el launcher. Creado por Placionda (https://www.youtube.com/@placionda)."
            ),
            "desc_en": (
                "Keeps combatants visible and removes arena depth of field; animates throws "
                "with private banks generated from your own D00. Enable it from Mods and "
                "restart the launcher. Created by Placionda (https://www.youtube.com/@placionda)."
            ),
        })
        CATALOG.write_text(json.dumps(catalog, ensure_ascii=False, indent=4) + "\n",
                           encoding="utf-8")


if __name__ == "__main__":
    main()
