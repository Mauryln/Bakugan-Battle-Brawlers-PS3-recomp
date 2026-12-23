"""Stage a release asset and a catalog candidate locally. Never publish."""
import argparse
import hashlib
import json
import struct
from pathlib import Path
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED


def verify_dll_pe(dll: bytes, name: str) -> None:
    if name != "BakuganChallenge.dll" or not dll.startswith(b"MZ") or b"bakugan_challenge_api" not in dll:
        raise ValueError("Expected the x64 BakuganChallenge.dll module")
    pe_off = struct.unpack_from("<I", dll, 0x3C)[0]
    if dll[pe_off:pe_off + 4] != b"PE\0\0":
        raise ValueError("Invalid PE signature")
    machine, nsec, _, _, _, opt_size, _ = struct.unpack_from("<HHIIIHH", dll, pe_off + 4)
    opt_off = pe_off + 24
    magic = struct.unpack_from("<H", dll, opt_off)[0]
    if machine != 0x8664 or magic != 0x020B:
        raise ValueError(f"Expected PE32+ x64 DLL (got machine=0x{machine:04X}, magic=0x{magic:04X})")
    dll_chars = struct.unpack_from("<H", dll, opt_off + 70)[0]
    required_flags = {
        "HIGHENTROPYVA": 0x0020,
        "DYNAMICBASE": 0x0040,
        "NXCOMPAT": 0x0100,
        "GUARD:CF": 0x4000,
    }
    missing = [flag for flag, bit in required_flags.items() if not (dll_chars & bit)]
    if missing:
        raise ValueError(f"BakuganChallenge.dll missing PE security flags: {', '.join(missing)}")
    num_rva = struct.unpack_from("<I", dll, opt_off + 108)[0]
    dd_off = opt_off + 112
    dirs = [struct.unpack_from("<II", dll, dd_off + i * 8) for i in range(min(num_rva, 16))]
    if len(dirs) > 6 and (dirs[6][0] != 0 or dirs[6][1] != 0):
        raise ValueError("BakuganChallenge.dll must not contain a PE Debug Directory")
    for forbidden in (b"RSDS", b".pdb", b".PDB"):
        if forbidden in dll:
            raise ValueError(f"BakuganChallenge.dll contains forbidden debug marker: {forbidden!r}")
    sec_off = opt_off + opt_size
    sections = []
    for i in range(nsec):
        _, vsz, va, rsz, rptr, _, _, _, _, _ = struct.unpack_from("<8sIIIIIIHHI", dll, sec_off + i * 40)
        sections.append((va, vsz, rptr, rsz))

    def rva_to_off(rva: int) -> int:
        for va, vsz, rptr, rsz in sections:
            if va <= rva < va + max(vsz, rsz):
                return rptr + (rva - va)
        raise ValueError(f"Unmapped RVA 0x{rva:X}")

    imp_rva, _ = dirs[1]
    if not imp_rva:
        raise ValueError("Missing PE import table")
    imports = []
    off = rva_to_off(imp_rva)
    while True:
        ilt, _, _, name_rva, iat = struct.unpack_from("<IIIII", dll, off)
        if not (ilt or name_rva or iat):
            break
        noff = rva_to_off(name_rva)
        end = dll.index(b"\0", noff)
        imports.append(dll[noff:end].decode("ascii", errors="strict"))
        off += 20
    if [imp.upper() for imp in imports] != ["KERNEL32.DLL"]:
        raise ValueError(f"Expected only KERNEL32.dll import, got {imports}")


def main():
    root = Path(__file__).resolve().parents[1]
    parser = argparse.ArgumentParser()
    parser.add_argument("catalog", type=Path, help="Current catalog.json from the Mods repository")
    parser.add_argument("--dll", type=Path, default=root / "diagnostics/challenge-build/BakuganChallenge.dll")
    parser.add_argument("--ini", type=Path, default=root / "challenge-mod/challenge_rules.ini")
    parser.add_argument("--out", type=Path, default=root / "diagnostics/challenge-1.1")
    args = parser.parse_args()
    catalog = json.loads(args.catalog.read_text(encoding="utf-8-sig"))
    entry, = [row for row in catalog["mods"] if row["id"] == "challenge_mode"]
    if catalog["format"] != 1 or entry["kind"] != "challenge_mode":
        parser.error("Unsupported catalog")
    dll = args.dll.read_bytes()
    try:
        verify_dll_pe(dll, args.dll.name)
    except ValueError as exc:
        parser.error(str(exc))
    ini = args.ini.read_bytes()
    args.out.mkdir(exist_ok=True, parents=True)
    tag = "challenge-mode-1.1"
    repo = "Mauryln/Bakugan-Battle-Brawlers-PS3-Mods"
    asset = args.out / f"bakugan-{tag}.zip"
    with ZipFile(asset, "w") as archive:
        archive.writestr(ZipInfo("challenge_mode/BakuganChallenge.dll"), dll, compress_type=ZIP_DEFLATED)
        archive.writestr(ZipInfo("challenge_mode/challenge_rules.ini"), ini, compress_type=ZIP_DEFLATED)
    digest = hashlib.sha256(asset.read_bytes()).hexdigest()
    entry.update(version="1.1", tag=tag, min_port_version="1.5.3",
                 url=f"https://raw.githubusercontent.com/{repo}/main/{asset.name}",
                 page=f"https://github.com/{repo}",
                 sha256=digest, install_dir="challenge_mode", zip_prefix="challenge_mode/",
                 desc_es="IA difícil independiente o retos con progresión por torneo. Nuzlocke y Randomlock eliminan los Bakugan derrotados.",
                 desc_en="Hard AI only or tournament-based challenges. Nuzlocke and Randomlock permanently remove defeated Bakugan.")
    output = args.out / "catalog.json"
    if output.resolve() == args.catalog.resolve():
        parser.error("Use a separate destination for the candidate catalog")
    output.write_text(json.dumps(catalog, ensure_ascii=False, indent=4) + "\n",
                      encoding="utf-8", newline="\n")
    with ZipFile(asset) as archive:
        if archive.read(entry["zip_prefix"] + args.dll.name) != dll:
            raise RuntimeError("ZIP DLL verification failed")
        if archive.read(entry["zip_prefix"] + args.ini.name) != ini:
            raise RuntimeError("ZIP INI verification failed")
    print(digest, asset.name)


if __name__ == "__main__":
    main()
