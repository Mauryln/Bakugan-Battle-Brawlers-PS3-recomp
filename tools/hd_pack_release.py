"""Package the HD texture pack as a downloadable optional component.

The pack is generated from the user's own dump and is never part of the port's
source tree. This tool turns a locally baked pack into:

  dist/bakugan-hd-textures-<version>.zip
    hd_textures/manifest.json   (hashes, sizes, version, game ids)
    hd_textures/*.dds
    readme.txt

and prints the `prepare.options` fragment for recomplauncher.json (URL and
SHA-256 of the zip). Upload the zip to a release asset, then paste the fragment.

Usage:
  python tools/hd_pack_release.py --version 1.0
  python tools/hd_pack_release.py --source bakugan-recomp/assets/hd_textures \
      --out dist --version 1.0 --port-min 1.5.1.1
"""
from __future__ import annotations

import argparse
import csv
import hashlib
import json
from datetime import datetime, timezone
from pathlib import Path
import sys
import zipfile

DEFAULT_LIST = Path("tools/hd_pack_final.tsv")
DEFAULT_SOURCE = Path("bakugan-recomp/assets/hd_textures")
DEFAULT_REPO = "Mauryln/Bakugan-Battle-Brawlers-PS3-Mods"
GAME_IDS = ["BLES00758", "BLUS30356"]

README_TEMPLATE = """Bakugan: Battle Brawlers - HD texture pack {version} (optional)

4K upscaled 2D UI, bitmap fonts, character portraits, menus, and 2D backgrounds
({dds_count} BC7 DDS textures, {hdp_count} localized HDP deltas), generated from
your own copy of the game.
This pack does not contain game code and is not required to play.

Install it from RecompLauncher (Easy Setup tick), BakuganLauncher.exe, or
extract this zip into %LOCALAPPDATA%\\BakuganRecomp\\mods\\hd_textures.
Turn it off in Settings, or remove hd_textures/ to restore the original textures.

The pack is derivative artwork. Keep it for personal use with a copy of the
game you own; do not sell it or bundle it with a game image.
"""


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            digest.update(chunk)
    return digest.hexdigest()


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--source", type=Path, default=DEFAULT_SOURCE)
    ap.add_argument("--list", type=Path, default=DEFAULT_LIST)
    ap.add_argument("--out", type=Path, default=Path("dist"))
    ap.add_argument("--version", default="1.0")
    ap.add_argument("--port-min", default="", help="minimum port version that reads this pack")
    ap.add_argument("--repo", default=DEFAULT_REPO)
    ap.add_argument("--tag", default="", help="release tag (default hd-textures-<version>)")
    ap.add_argument("--allow-no-hdp", action="store_true",
                    help="allow packaging a pack with 0 localized *.hdp delta files")
    args = ap.parse_args()

    if not args.source.is_dir():
        raise SystemExit(f"{args.source} not found; bake the pack first (tools/hd_pack_bake.py)")
    if not args.list.is_file():
        raise SystemExit(f"{args.list} not found")

    wanted = [r["hash"] for r in csv.DictReader(args.list.open(encoding="utf-8"), delimiter="\t")]
    files = []
    dds_count = 0
    hdp_count = 0
    missing = 0
    for h in wanted:
        hits = list(args.source.glob(h + "*.dds"))
        if not hits:
            missing += 1
            continue
        p = hits[0]
        files.append({"name": p.name, "size": p.stat().st_size, "sha256": sha256(p)})
        dds_count += 1
    for p in sorted(args.source.glob("*.hdp")):
        files.append({"name": p.name, "size": p.stat().st_size, "sha256": sha256(p)})
        hdp_count += 1
    if not files:
        raise SystemExit("no DDS matched the list; did you bake with tools/hd_pack_bake.py?")
    if hdp_count == 0 and not args.allow_no_hdp:
        raise SystemExit("no localized *.hdp deltas found in source; pass --allow-no-hdp to override")
    if missing:
        print(f"warning: {missing} selected asset(s) have no DDS and are left out")

    version = args.version
    tag = args.tag or f"hd-textures-{version}"
    args.out.mkdir(parents=True, exist_ok=True)
    zip_path = args.out / f"bakugan-hd-textures-{version}.zip"

    manifest = {
        "format": 1,
        "pack": "bakugan-hd-textures",
        "version": version,
        "port_min": args.port_min,
        "game_ids": GAME_IDS,
        "generated": datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "files": files,
        "total_bytes": sum(f["size"] for f in files),
    }

    readme = README_TEMPLATE.format(version=version, dds_count=dds_count, hdp_count=hdp_count)
    with zipfile.ZipFile(zip_path, "w", zipfile.ZIP_DEFLATED, compresslevel=6) as z:
        z.writestr("readme.txt", readme)
        z.writestr("hd_textures/manifest.json", json.dumps(manifest, indent=1) + "\n")
        for f in files:
            z.write(args.source / f["name"], "hd_textures/" + f["name"])

    zip_sha = sha256(zip_path)
    url = f"https://github.com/{args.repo}/releases/download/{tag}/{zip_path.name}"
    total_mb = zip_path.stat().st_size / 1048576

    print(f"{zip_path} ({total_mb:.1f} MB, {len(files)} textures)")
    print(f"sha256 {zip_sha}")
    print()
    print('"options": [')
    print("  {")
    print('    "id": "hd_textures",')
    print('    "label": "HD texture pack (~%d MB, optional)",' % round(total_mb))
    print('    "note": "Upscaled scenery, HUD and effects. Downloaded once; can be turned off later.",')
    print('    "default": false,')
    print('    "args": ["--hd-textures=%s", "--hd-textures-sha256=%s"]' % (url, zip_sha))
    print("  }")
    print("]")
    return 0


if __name__ == "__main__":
    sys.exit(main())
