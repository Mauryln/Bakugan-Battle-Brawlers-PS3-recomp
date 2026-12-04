"""Generate the RecompLauncher catalog list locally from a BLES00758/BLUS30356 trophy pack."""

import argparse
import json
from pathlib import Path
import struct
import xml.etree.ElementTree as ET


def build_list(pack):
    with pack.open("rb") as stream:
        magic, _version, size, entries, entry_size = struct.unpack(">IIQII", stream.read(24))
        if (magic != 0xDCA24D00 or entry_size != 64 or size != pack.stat().st_size
                or entries > (size - 64) // entry_size):
            raise ValueError("Invalid TRP header")
        stream.seek(64)
        for _ in range(entries):
            name, offset, length = struct.unpack(">32sQQ16x", stream.read(entry_size))
            if name.rstrip(b"\0") != b"TROP.SFM":
                continue
            if offset < 64 + entries * entry_size or length > min(size - offset, 1024 * 1024):
                raise ValueError("Invalid TROP.SFM range")
            stream.seek(offset)
            trophy_set = ET.fromstring(stream.read(length))
            break
        else:
            raise ValueError("TROP.SFM is missing")
    if trophy_set.findtext("npcommid") != "NPWR00874_00":
        raise ValueError("Expected the NPWR00874 trophy set (BLES00758 or BLUS30356)")

    points = {"B": 5, "S": 10, "G": 25}
    trophies = sorted(trophy_set.findall("trophy"), key=lambda trophy: int(trophy.attrib["id"]))
    if [int(t.attrib["id"]) for t in trophies] != list(range(57)) or trophies[0].attrib["ttype"] != "P":
        raise ValueError("Unexpected trophy IDs or missing platinum")
    return {
        "format": 1,
        "game": "bakugan-battle-brawlers-ps3-recomp",
        "source": "native",
        "console": "ps3",
        "copies": ["BLES00758", "BLUS30356"],
        "achievements": [
            {
                "id": int(trophy.attrib["id"]),
                "title": trophy.findtext("name"),
                "description": trophy.findtext("detail"),
                "points": points[trophy.attrib["ttype"]],
            }
            for trophy in trophies[1:]
        ],
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("pack", type=Path, help="Path to NPWR00874_00/TROPHY.TRP from your own disc")
    parser.add_argument("output", type=Path, help="Local JSON for the developer hub")
    args = parser.parse_args()
    args.output.write_text(json.dumps(build_list(args.pack), ensure_ascii=False, indent=2) + "\n",
                           encoding="utf-8")


if __name__ == "__main__":
    main()
