"""Union the per-session HD dump manifests, summing binds per content hash.

The runtime writes one manifest-<YYYYmmdd-HHMMSS>.tsv per run (a tour spans
several sessions). PNGs are keyed by hash and already unique, so only the
metadata needs merging. Output: diagnostics/hd_dump/manifest-union.tsv.
"""
from __future__ import annotations

import argparse
import csv
from pathlib import Path

COLUMNS = ["hash", "w", "h", "fmt", "mips", "pitch", "binds", "address", "srgb", "png"]


def read_manifest(path: Path) -> list[dict]:
    with path.open("r", encoding="utf-8", errors="replace") as handle:
        rows = list(csv.DictReader(handle, delimiter="\t"))
    return [r for r in rows if r.get("hash")]


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dir", type=Path, default=Path("diagnostics/hd_dump"),
                        help="directory holding manifest-<timestamp>.tsv files")
    parser.add_argument("--out", type=Path, default=Path("diagnostics/hd_dump/manifest-union.tsv"))
    args = parser.parse_args()

    sessions = sorted(args.dir.glob("manifest-*.tsv"))
    sessions = [p for p in sessions
                if p.name != args.out.name and p.name != "manifest-union.tsv"]
    legacy = args.dir / "manifest.tsv"
    if legacy.is_file():
        sessions.insert(0, legacy)
    if not sessions:
        raise SystemExit(f"no manifest-*.tsv in {args.dir}")

    merged: dict[str, dict] = {}
    for path in sessions:
        rows = read_manifest(path)
        for row in rows:
            key = row["hash"].lower()
            binds = int(row["binds"])
            old = merged.get(key)
            if old is None:
                merged[key] = dict(row, hash=key, binds=binds)
            else:
                old["binds"] += binds
                # Keep the metadata of the session that bound it most; binds are
                # the sum, so the score ranking sees the whole tour.
    args.out.parent.mkdir(parents=True, exist_ok=True)
    with args.out.open("w", encoding="utf-8", newline="\n") as handle:
        handle.write("\t".join(COLUMNS) + "\n")
        for row in sorted(merged.values(), key=lambda r: int(r["binds"]) * int(r["w"]) * int(r["h"]),
                          reverse=True):
            handle.write("\t".join(str(row[c]) for c in COLUMNS) + "\n")
    total = sum(int(r["binds"]) for r in merged.values())
    print(f"{len(sessions)} session(s), {len(merged)} unique textures, {total} total binds")
    print(f"wrote {args.out}")


if __name__ == "__main__":
    main()
