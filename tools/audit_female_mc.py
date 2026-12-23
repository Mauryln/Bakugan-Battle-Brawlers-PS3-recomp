"""Read-only inventory of the editable protagonist and candidate female rigs."""

import argparse
import hashlib
import json
import math
import struct
from pathlib import Path

from build_naga_assets import decompress_segs, parse_d00_bin, read_d00_entry
from white_naga_codec import pmd_sections


def u32(data, offset):
    return struct.unpack_from(">I", data, offset)[0]


def read_va(elf, address, size):
    if elf[:6] != b"\x7fELF\x02\x02":
        raise ValueError("Expected a big-endian ELF64")
    phoff = struct.unpack_from(">Q", elf, 32)[0]
    stride, count = struct.unpack_from(">HH", elf, 54)
    for index in range(count):
        kind, _, offset, va, _, length = struct.unpack_from(
            ">IIQQQQ", elf, phoff + index * stride
        )
        if kind == 1 and va <= address and address + size <= va + length:
            start = offset + address - va
            return elf[start:start + size]
    raise ValueError(f"VA {address:#x} outside file-backed PT_LOAD")


def resources(raw):
    if raw.startswith((b"PAR\x02", b"PMT\x01", b"PEN\x01")):
        return [(0, raw)]
    words = u32(raw, 0)
    if words % 2 or 4 + words * 4 > len(raw):
        raise ValueError("Invalid resource slot table")
    result = []
    for slot in range(words // 2):
        offset, length = struct.unpack_from(">II", raw, 4 + slot * 8)
        if offset + length > len(raw):
            raise ValueError("Resource outside package")
        if length:
            result.append((offset, raw[offset:offset + length]))
    return result


def rig(pmd):
    if pmd[:4] != b"PMD\x01" or pmd[16:20] != b"PTR\x01":
        raise ValueError("Expected PMD/PTR")
    count = u32(pmd, 32)
    if not 1 <= count <= 256 or 48 + count * 8 > len(pmd):
        raise ValueError(f"Invalid PTR node count {count}")
    nodes = []
    for index in range(count):
        offset = 48 + count * 8 + u32(pmd, 48 + index * 4)
        if offset + 100 > len(pmd):
            raise ValueError("PTR node outside PMD")
        name = pmd[offset + 12:offset + 44].split(b"\0", 1)[0].decode("ascii")
        parent = struct.unpack_from(">i", pmd, offset + 44)[0]
        if not -1 <= parent < count:
            raise ValueError(f"Invalid parent {parent} for {name}")
        nodes.append({
            "index": index, "name": name, "parent": parent,
            "translation": struct.unpack_from(">3f", pmd, offset + 60),
            "rotation": struct.unpack_from(">3f", pmd, offset + 76),
            "scale": struct.unpack_from(">3f", pmd, offset + 88),
        })
    return nodes


def texture_descriptors(par):
    textures = []
    for index in range(u32(par, 8)):
        offset = u32(par, 16 + index * 4)
        pixels, length = struct.unpack_from(">II", par, offset + 0x10)
        if offset + pixels + length > len(par):
            raise ValueError("Texture pixels outside PAR")
        width, height = struct.unpack_from(">HH", par, offset + 0x20)
        textures.append({
            "index": index, "format": f"0x{par[offset + 0x18]:02x}",
            "width": width, "height": height, "bytes": length,
            "pixel_sha256": hashlib.sha256(par[offset + pixels:offset + pixels + length]).hexdigest(),
        })
    return textures


def pmd_inventory(pmd):
    def name(record, offset):
        return record[offset:offset + 32].split(b"\0", 1)[0].decode("ascii", errors="replace")

    sections = []
    for offset, magic, records, _ in pmd_sections(pmd):
        detail = {"offset": offset, "magic": magic.hex(), "records": len(records)}
        if magic == b"PMA\x01":
            detail["materials"] = [name(record, 12) for record in records]
        elif magic == b"PTE\x01":
            detail["texture_bindings"] = [{"name": name(record, 12), "binding": name(record, 44)}
                                          for record in records]
        sections.append(detail)
    return sections


def comparison(reference, donor):
    def by_name(nodes):
        return {node["name"]: node for node in nodes if node["name"].startswith("Bip01")}

    expected, actual = by_name(reference), by_name(donor)
    common = sorted(expected.keys() & actual.keys())

    def parent_name(nodes, index):
        return nodes[index]["name"] if index >= 0 else None

    return {
        "mc_bip01": len(expected), "donor_bip01": len(actual), "common": len(common),
        "same_index": sum(expected[n]["index"] == actual[n]["index"] for n in common),
        "same_parent_name": sum(parent_name(reference, expected[n]["parent"]) ==
                                parent_name(donor, actual[n]["parent"]) for n in common),
        "same_translation": sum(math.dist(expected[n]["translation"], actual[n]["translation"]) < 1e-4
                                for n in common),
        "missing_bip01": sorted(expected.keys() - actual.keys()),
        "extra_bip01": sorted(actual.keys() - expected.keys()),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--usrdir", type=Path, default=Path("game/PS3_GAME/USRDIR"))
    parser.add_argument("--region", choices=("PAL", "NTSC-U"), default="PAL")
    parser.add_argument("--out", type=Path, default=Path("analysis/female_mc/phase1.json"))
    parser.add_argument("--save", action="append", type=Path, default=[],
                        help="Read appearance choices from a local PLAYER.BIN copy")
    args = parser.parse_args()
    elf = (args.usrdir / "EBOOT.elf").read_bytes()
    bin_path = args.usrdir / "D00.BIN"
    arc_path = args.usrdir / "D00.ARC"
    entries = parse_d00_bin(bin_path)
    delta = 0x70 if args.region == "NTSC-U" else 0
    table = 0x5FE5E0 - delta
    ids = struct.unpack(">24i", read_va(elf, table, 24 * 4))
    counts = list(read_va(elf, 0x5FE668 - delta, 24))
    if (any(asset_id < -1 or asset_id >= len(entries) for asset_id in ids)
            or ids[0] < 0 or entries[ids[0]][1] != "player/edit/base.bin"
            or any(not entries[asset_id][1].startswith("player/edit/")
                   for asset_id in ids if asset_id >= 0)
            or not all(counts)):
        raise ValueError("MC resource table does not match this archive")
    result = {
        "region": args.region, "elf_sha256": hashlib.sha256(elf).hexdigest(),
        "bin_sha256": hashlib.sha256(bin_path.read_bytes()).hexdigest(),
        "archive_entries": len(entries), "archive_size": arc_path.stat().st_size,
        "slot_table_va": hex(table), "slot_counts_va": hex(0x5FE668 - delta),
        "slots": [{"slot": i, "base_id": asset_id, "count": counts[i],
                   "path": entries[asset_id][1] if asset_id >= 0 else None}
                  for i, asset_id in enumerate(ids)],
        "pieces": [], "donor_pieces": [], "rig_comparison": [],
        "mc_resources": [], "save_samples": [],
    }
    donors = {"01_Runo", "04_Julie", "05_Alice", "10_Chan_Lee", "15_Jewls", "16_Jenny"}
    reference = None
    donor_rigs = []
    for index, name, offset, size in entries:
        is_piece = name.startswith("player/edit/")
        is_donor = name.startswith("player/") and name.split("/")[-1].removesuffix("_2.bin") in donors
        if not (is_piece or is_donor):
            if ("20_edit" in name.lower() or "gv_hero.pas" in name or name.startswith("spani/edit")
                    or name.startswith("spani/story_make/") or name.startswith("spani/my_room/")
                    or name.startswith("shaders/") or name.startswith("model/shader_")
                    or (name.startswith("talk_script/") and "hero" in name.lower())):
                record = {"id": index, "path": name, "offset": offset, "size": size}
                if "20_edit" in name.lower():
                    raw = decompress_segs(read_d00_entry(arc_path, entries, index))
                    record.update(unpacked_size=len(raw), pmt_markers=raw.count(b"PMT\x01"),
                                  pen_markers=raw.count(b"PEN\x01"))
                result["mc_resources"].append(record)
            continue
        packed = read_d00_entry(arc_path, entries, index)
        raw = decompress_segs(packed)
        record = {"id": index, "path": name, "offset": offset, "size": size,
                  "compression": "segs" if packed.startswith(b"segs") else "none",
                  "unpacked_size": len(raw), "sha256": hashlib.sha256(raw).hexdigest(),
                  "resources": []}
        sections = resources(raw)
        for section_index, (resource_offset, resource) in enumerate(sections):
            section = {"offset": resource_offset, "size": len(resource), "magic": resource[:4].hex()}
            if resource.startswith(b"PMD\x01"):
                nodes = rig(resource)
                section["nodes"] = nodes
                section["pmd_sections"] = pmd_inventory(resource)
                if section_index == 0:
                    if name == "player/edit/base.bin":
                        reference = nodes
                    elif is_donor:
                        donor_rigs.append((index, name, nodes))
            elif resource.startswith(b"PAR\x02"):
                section["textures"] = texture_descriptors(resource)
            record["resources"].append(section)
        if is_piece:
            result["pieces"].append(record)
        elif is_donor:
            result["donor_pieces"].append(record)
    if reference is None:
        raise ValueError("Missing MC skeleton")
    for index, name, nodes in donor_rigs:
        result["rig_comparison"].append({"id": index, "path": name, "nodes": nodes,
                                         **comparison(reference, nodes)})
    for path in args.save:
        data = path.read_bytes()
        if len(data) != 0x3670 or not data.startswith(b"BKN\0"):
            raise ValueError(f"Unexpected PLAYER.BIN layout: {path}")
        choices = struct.unpack_from(">24h", data, 0x31BC)
        result["save_samples"].append({
            "path": str(path), "choices": choices,
            "outside_table_counts": [i for i, value in enumerate(choices)
                                     if not 0 <= value < counts[i]],
        })
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(f"{len(result['pieces'])} MC pieces, {len(result['rig_comparison'])} donor rigs; {args.out}")


if __name__ == "__main__":
    main()
