"""Rank a BAKUGAN_DUMP_TEX manifest and write the HD pack whitelist.

The game writes diagnostics/hd_dump/manifest.tsv (see docs/HD_PACK.md). This
script applies the hard filters from the plan -- small tiling detail maps, tiny
textures, non-colour formats -- ranks what is left by bind count x area, and
emits whitelist.tsv for the upscale step. Assets whose 2x result would exceed
MAX_RESULT_SIDE stay in the list at scale 1 (BC7 at native size).

The note column is filled with an audit trail ("auto: ...") because only a
human can name the asset. Replace those notes with what the asset actually is
("Bakugan face", "card art", ...); --check fails while any auto note or empty
note remains.
"""
from __future__ import annotations

import argparse
from dataclasses import dataclass
from pathlib import Path
import sys

MIN_SIDE = 128
MAX_RESULT_SIDE = 2048  # a 2048² BC7 son 4 MB; por encima el asset se queda a 1x
# 8-bit colour classes the dumper writes. The manifest's `fmt` keeps the
# swizzle bit (0xA5 = 0x85 A8R8G8B8 | swizzled), so compare `fmt & 0x9F`.
COLOUR_BASE = {0x82, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x97, 0x9D, 0x9E}
REQUIRED_COLUMNS = ("hash", "w", "h", "fmt", "binds", "address", "png")


def base_fmt(fmt: str) -> int:
    return int(fmt, 16) & 0x9F


@dataclass
class Asset:
    hash: str
    w: int
    h: int
    fmt: str
    binds: int
    address: str
    png: str

    @property
    def score(self) -> int:
        return self.binds * self.w * self.h

    @property
    def scale(self) -> int:
        # 2x only when the result stays within MAX_RESULT_SIDE; bigger assets
        # are still packed, just recompressed at their own size (1x).
        return 2 if max(self.w, self.h) * 2 <= MAX_RESULT_SIDE else 1


def read_manifest(path: Path) -> tuple[list[Asset], int]:
    assets: list[Asset] = []
    malformed = 0
    with path.open("r", encoding="utf-8", errors="replace") as handle:
        header = handle.readline().rstrip("\n").split("\t")
        if not all(column in header for column in REQUIRED_COLUMNS):
            raise SystemExit(
                f"{path}: expected a header with {', '.join(REQUIRED_COLUMNS)}; got {header}")
        index = {name: header.index(name) for name in header}
        for line in handle:
            fields = line.rstrip("\n").split("\t")
            if len(fields) < len(header):
                if line.strip():
                    malformed += 1
                continue
            try:
                assets.append(Asset(
                    hash=fields[index["hash"]].lower(),
                    w=int(fields[index["w"]]),
                    h=int(fields[index["h"]]),
                    fmt=fields[index["fmt"]].lower(),
                    binds=int(fields[index["binds"]]),
                    address=fields[index["address"]].strip().lower(),
                    png=fields[index["png"]].strip(),
                ))
            except (ValueError, IndexError):
                malformed += 1
    return assets, malformed


def rejection(asset: Asset) -> str | None:
    if not asset.png:
        return "no PNG was written"
    if base_fmt(asset.fmt) not in COLOUR_BASE:
        return f"not colour art (fmt {asset.fmt})"
    # WRAP is the sampler default in this title (104 of 111 textures carry it),
    # so only reject the small maps that really do tile: a 512x512 character
    # atlas with WRAP is sampled inside its island and never wraps.
    if asset.address == "repeat" and asset.w * asset.h <= 256 * 256:
        return "small tiling detail map (repeat)"
    if min(asset.w, asset.h) < MIN_SIDE:
        return f"smaller than {MIN_SIDE} on a side"
    if asset.binds <= 0:
        return "never bound in the sampled run"
    return None


def write_whitelist(path: Path, assets: list[Asset]) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", encoding="utf-8", newline="\n") as handle:
        handle.write("hash\tscale\tnote\n")
        for asset in assets:
            handle.write(f"{asset.hash}\t{asset.scale}\tauto: {asset.w}x{asset.h} "
                         f"{asset.fmt} binds={asset.binds} score={asset.score} "
                         f"scale={asset.scale}\n")


def write_excluded(path: Path | None, rows: list[tuple[Asset, str]]) -> None:
    if path is None:
        return
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", encoding="utf-8", newline="\n") as handle:
        handle.write("hash\tw\th\tfmt\tbinds\taddress\treason\n")
        for asset, reason in rows:
            handle.write(f"{asset.hash}\t{asset.w}\t{asset.h}\t{asset.fmt}\t"
                         f"{asset.binds}\t{asset.address}\t{reason}\n")


def check_whitelist(path: Path) -> list[str]:
    problems: list[str] = []
    with path.open("r", encoding="utf-8") as handle:
        header = handle.readline().rstrip("\n").split("\t")
        if header != ["hash", "scale", "note"]:
            problems.append(f"{path}: unexpected header {header}")
        for number, line in enumerate(handle, start=2):
            fields = line.rstrip("\n").split("\t")
            if len(fields) < 3:
                problems.append(f"{path}:{number}: expected hash, scale, note")
                continue
            note = fields[2].strip()
            if not note:
                problems.append(f"{path}:{number}: {fields[0]} has no note")
            elif note.startswith("auto:"):
                problems.append(f"{path}:{number}: {fields[0]} still has an auto note")
    return problems


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--manifest", type=Path,
                        default=Path("diagnostics/hd_dump/manifest.tsv"),
                        help="manifest written by BAKUGAN_DUMP_TEX=1")
    parser.add_argument("--out", type=Path, default=Path("textures/hd/whitelist.tsv"),
                        help="whitelist to write")
    parser.add_argument("--excluded-out", type=Path,
                        default=Path("textures/hd/excluded.tsv"),
                        help="where the discarded assets and their reasons go")
    parser.add_argument("--limit", type=int, default=250,
                        help="how many assets to keep (plan: review 150-250 by hand)")
    parser.add_argument("--check", action="store_true",
                        help="verify an existing whitelist instead of writing one")
    args = parser.parse_args()

    if args.check:
        problems = check_whitelist(args.out)
        if problems:
            print("\n".join(problems))
            return 1
        print(f"PASS: {args.out} has a note on every row")
        return 0

    if not args.manifest.is_file():
        raise SystemExit(f"{args.manifest}: run the game with BAKUGAN_DUMP_TEX=1 first")

    assets, malformed = read_manifest(args.manifest)
    if malformed:
        print(f"warning: skipped {malformed} malformed manifest row(s)")
    if not assets:
        raise SystemExit(f"{args.manifest}: no assets")

    kept: list[Asset] = []
    excluded: list[tuple[Asset, str]] = []
    for asset in assets:
        reason = rejection(asset)
        if reason:
            excluded.append((asset, reason))
        else:
            kept.append(asset)

    kept.sort(key=lambda a: (a.score, a.w * a.h), reverse=True)
    kept = kept[:max(args.limit, 0)]
    write_whitelist(args.out, kept)
    write_excluded(args.excluded_out, excluded)

    print(f"{len(assets)} texture(s) in the dump: {len(kept)} whitelisted, "
          f"{len(excluded)} excluded")
    reasons: dict[str, int] = {}
    for _, reason in excluded:
        key = reason.split(" (")[0]
        reasons[key] = reasons.get(key, 0) + 1
    for reason, count in sorted(reasons.items(), key=lambda item: -item[1]):
        print(f"  excluded {count:4d}  {reason}")
    print(f"wrote {args.out} and {args.excluded_out}")
    print("Next: replace every 'auto:' note with the asset's name, then run --check.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
