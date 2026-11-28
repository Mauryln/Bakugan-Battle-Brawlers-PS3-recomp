#!/usr/bin/env python3
"""Extract a bootable ELF from a PS3 SELF/fSELF or copy an existing ELF.

Faithful Python 3 port of installer/SelfExtract.cs for Linux packaging.
Contains no embedded encryption keys; retail encrypted SELFs require an
external key vault JSON (generated locally from gitignored keys/key_vault.cs)
or a user-supplied decrypted EBOOT.elf.
"""

from __future__ import annotations

import argparse
import json
import math
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import zlib

SELF_MAGIC = 0x53434500
ELF_MAGIC = 0x7F454C46
DEBUG_KEY_REV = 0x8000
SH_TYPE_NOBITS = 8
SH_FLAG_ALLOC = 2
META_SEC_PHDR = 2
META_COMPRESSED_ZLIB = 2
META_ENCRYPTED_AES_CTR = 3
MAX_ELF_SIZE = 512 * 1024 * 1024

EXIT_OK = 0
EXIT_INVALID = 2
EXIT_MISSING_KEY = 3


class ExtractionError(Exception):
    def __init__(self, message: str, exit_code: int = EXIT_INVALID) -> None:
        super().__init__(message)
        self.exit_code = exit_code


def u16(data: bytes, offset: int) -> int:
    return struct.unpack_from(">H", data, offset)[0]


def u32(data: bytes, offset: int) -> int:
    return struct.unpack_from(">I", data, offset)[0]


def u64(data: bytes, offset: int) -> int:
    return struct.unpack_from(">Q", data, offset)[0]


def entropy(data: bytes) -> float:
    length = len(data)
    if length <= 0:
        return 8.0
    counts = [0] * 256
    for b in data:
        counts[b] += 1
    h = 0.0
    for count in counts:
        if count:
            p = count / length
            h -= p * math.log2(p)
    return h


def aes_cbc_decrypt_nopad(data: bytes, key: bytes, iv: bytes) -> bytes:
    try:
        from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes

        decryptor = Cipher(algorithms.AES(key), modes.CBC(iv)).decryptor()
        return decryptor.update(data) + decryptor.finalize()
    except ImportError:
        proc = subprocess.run(
            [
                "openssl",
                "enc",
                "-aes-256-cbc",
                "-d",
                "-nopad",
                "-nosalt",
                "-K",
                key.hex(),
                "-iv",
                iv.hex(),
            ],
            input=data,
            capture_output=True,
            check=False,
        )
        if proc.returncode != 0:
            raise ExtractionError(
                f"openssl AES-256-CBC failed: {proc.stderr.decode('utf-8', 'replace').strip()}"
            )
        return proc.stdout


def aes_ctr_transform(data: bytes, key: bytes, iv: bytes) -> bytes:
    try:
        from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes

        decryptor = Cipher(algorithms.AES(key), modes.CTR(iv)).decryptor()
        return decryptor.update(data) + decryptor.finalize()
    except ImportError:
        proc = subprocess.run(
            [
                "openssl",
                "enc",
                "-aes-128-ctr",
                "-d",
                "-nopad",
                "-nosalt",
                "-K",
                key.hex(),
                "-iv",
                iv.hex(),
            ],
            input=data,
            capture_output=True,
            check=False,
        )
        if proc.returncode != 0:
            raise ExtractionError(
                f"openssl AES-128-CTR failed: {proc.stderr.decode('utf-8', 'replace').strip()}"
            )
        return proc.stdout


def inflate_zlib(data: bytes) -> bytes:
    try:
        return zlib.decompress(data)
    except zlib.error as exc:
        raise ExtractionError(f"Invalid zlib stream: {exc}") from exc


def atomic_write_bytes(path: Path, data: bytes) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp_path = path.with_name(f".{path.name}.tmp.{os.getpid()}")
    try:
        with open(tmp_path, "wb") as handle:
            handle.write(data)
        os.replace(tmp_path, path)
    finally:
        if tmp_path.exists():
            tmp_path.unlink()


def parse_byte_array(body: str) -> bytes:
    tokens = re.findall(r"0x[0-9A-Fa-f]+|\d+", body)
    return bytes(int(tok, 0) & 0xFF for tok in tokens)


def extract_braced_block(text: str, open_brace_idx: int) -> str:
    depth = 0
    for idx in range(open_brace_idx, len(text)):
        ch = text[idx]
        if ch == "{":
            depth += 1
        elif ch == "}":
            depth -= 1
            if depth == 0:
                return text[open_brace_idx + 1 : idx]
    return text[open_brace_idx + 1 :]


def import_cs_keys(cs_path: Path, out_json: Path) -> int:
    text = cs_path.read_text(encoding="utf-8")
    pattern = re.compile(
        r"if\s*\(\s*selfType\s*==\s*(0x[0-9A-Fa-f]+|\d+)\s*&&\s*keyRev\s*==\s*(0x[0-9A-Fa-f]+|\d+)\s*\)\s*\{",
        re.S,
    )
    entries = []
    for match in pattern.finditer(text):
        self_type = int(match.group(1), 0)
        key_rev = int(match.group(2), 0)
        block = extract_braced_block(text, match.end() - 1)
        erk_match = re.search(r"erk\s*=\s*new\s+byte\s*\[\s*\]\s*\{(.*?)\}", block, re.S)
        riv_match = re.search(r"riv\s*=\s*new\s+byte\s*\[\s*\]\s*\{(.*?)\}", block, re.S)
        if not erk_match or not riv_match:
            continue
        erk = parse_byte_array(erk_match.group(1))
        riv = parse_byte_array(riv_match.group(1))
        if len(erk) == 32 and len(riv) == 16:
            entries.append(
                {
                    "self_type": self_type,
                    "key_rev": key_rev,
                    "erk": erk.hex(),
                    "riv": riv.hex(),
                }
            )
    if not entries:
        raise ExtractionError("No valid key entries found in C# key vault")

    out_json.parent.mkdir(parents=True, exist_ok=True)
    tmp_path = out_json.with_name(f".{out_json.name}.tmp.{os.getpid()}")
    try:
        with open(tmp_path, "w", encoding="utf-8", newline="\n") as handle:
            json.dump(entries, handle, indent=2)
            handle.write("\n")
        os.chmod(tmp_path, 0o600)
        os.replace(tmp_path, out_json)
        os.chmod(out_json, 0o600)
    finally:
        if tmp_path.exists():
            tmp_path.unlink()
    return len(entries)


def load_key(self_type: int, key_rev: int, explicit_keys: Path | None) -> tuple[bytes, bytes] | None:
    candidates: list[Path] = []
    if explicit_keys is not None:
        candidates.append(explicit_keys)
    env_vault = os.environ.get("BAKUGAN_KEY_VAULT")
    if env_vault:
        candidates.append(Path(env_vault))
    candidates.append(Path(__file__).resolve().with_name("key_vault.json"))

    for vault_path in candidates:
        if not vault_path.is_file():
            continue
        try:
            entries = json.loads(vault_path.read_text(encoding="utf-8"))
        except (OSError, json.JSONDecodeError):
            continue
        for entry in entries:
            if int(entry.get("self_type", -1)) == self_type and int(entry.get("key_rev", -1)) == key_rev:
                erk = bytes.fromhex(entry["erk"])
                riv = bytes.fromhex(entry["riv"])
                if len(erk) == 32 and len(riv) == 16:
                    return erk, riv
    return None


def segments_look_plain(d: bytes, seg_info_off: int, phnum: int) -> bool:
    for i in range(phnum):
        si = seg_info_off + i * 0x20
        if si + 0x20 > len(d):
            return False
        f_off = u64(d, si)
        f_size = u64(d, si + 8)
        comp = u32(d, si + 16)
        if f_off == 0 or f_size < 4096 or f_off + f_size > len(d):
            continue
        blob = d[f_off : f_off + f_size]
        if comp == META_COMPRESSED_ZLIB:
            try:
                blob = inflate_zlib(blob)
            except ExtractionError:
                return False
        return entropy(blob[: min(65536, len(blob))]) < 7.5
    return False


def extract_unencrypted_self(
    d: bytes,
    key_rev: int,
    elf_size: int,
    elf_off: int,
    phdr_off: int,
    shdr_off: int,
    seg_info_off: int,
    e_phoff: int,
    e_shoff: int,
    e_phentsize: int,
    e_phnum: int,
    e_shentsize: int,
    e_shnum: int,
) -> tuple[bytes, str]:
    elf = bytearray(elf_size)
    elf[0:0x40] = d[elf_off : elf_off + 0x40]
    ph_bytes = e_phnum * e_phentsize
    if e_phoff + ph_bytes > len(elf):
        raise ExtractionError("Program headers do not fit inside ELF")
    elf[e_phoff : e_phoff + ph_bytes] = d[phdr_off : phdr_off + ph_bytes]

    for i in range(e_phnum):
        ph = phdr_off + i * e_phentsize
        p_offset = u64(d, ph + 8)
        p_filesz = u64(d, ph + 32)
        si = seg_info_off + i * 0x20
        if si + 0x20 > len(d):
            raise ExtractionError("Segment info outside SELF bounds")
        f_off = u64(d, si)
        f_size = u64(d, si + 8)
        comp = u32(d, si + 16)
        if f_off == 0 or f_size == 0:
            continue
        if f_off + f_size > len(d):
            raise ExtractionError(f"Segment {i} outside SELF bounds")
        blob = d[f_off : f_off + f_size]
        if comp == META_COMPRESSED_ZLIB:
            blob = inflate_zlib(blob)
        if len(blob) != p_filesz:
            raise ExtractionError(f"Segment {i}: size {len(blob)} != {p_filesz}")
        if p_offset + p_filesz > len(elf):
            raise ExtractionError(f"Segment {i} outside ELF bounds")
        elf[p_offset : p_offset + p_filesz] = blob

    if e_shnum > 0 and e_shentsize >= 0x40 and shdr_off + e_shnum * e_shentsize <= len(d):
        delta = shdr_off - e_shoff
        for i in range(e_shnum):
            sh = shdr_off + i * e_shentsize
            sh_type = u32(d, sh + 4)
            sh_flags = u64(d, sh + 8)
            sh_off = u64(d, sh + 24)
            sh_size = u64(d, sh + 32)
            if sh_type == SH_TYPE_NOBITS or sh_size == 0 or (sh_flags & SH_FLAG_ALLOC) != 0:
                continue
            src = sh_off + delta
            if src < 0 or src + sh_size > len(d) or sh_off + sh_size > len(elf):
                continue
            elf[sh_off : sh_off + sh_size] = d[src : src + sh_size]
        sh_bytes = e_shnum * e_shentsize
        if e_shoff + sh_bytes <= len(elf):
            elf[e_shoff : e_shoff + sh_bytes] = d[shdr_off : shdr_off + sh_bytes]

    label = "Extracted debug fSELF" if key_rev == DEBUG_KEY_REV else "Extracted unencrypted SELF"
    return bytes(elf), label


def is_valid_metadata_info(info: bytes) -> bool:
    if len(info) < 0x40:
        return False
    return all(b == 0 for b in info[0x10:0x20]) and all(b == 0 for b in info[0x30:0x40])


def extract_retail_encrypted_self(
    d: bytes,
    self_type: int,
    key_rev: int,
    meta_off: int,
    hdr_len: int,
    elf_size: int,
    elf_off: int,
    phdr_off: int,
    shdr_off: int,
    e_phoff: int,
    e_shoff: int,
    e_phentsize: int,
    e_phnum: int,
    e_shentsize: int,
    e_shnum: int,
    explicit_keys: Path | None,
) -> tuple[bytes, str]:
    meta_info_off = meta_off + 0x20
    meta_body_off = meta_info_off + 0x40
    if meta_info_off > len(d) or meta_body_off > hdr_len or hdr_len > len(d):
        raise ExtractionError("SELF metadata header out of range")

    key_pair = load_key(self_type, key_rev, explicit_keys)
    if key_pair is None:
        raise ExtractionError(
            f"EBOOT.BIN es un SELF retail cifrado (revisión 0x{key_rev:04X}) y no se encontró clave local. "
            "Proporciona un EBOOT.elf ya descifrado (--eboot) o coloca un key_vault.json local.",
            exit_code=EXIT_MISSING_KEY,
        )
    erk, riv = key_pair

    meta_info = aes_cbc_decrypt_nopad(d[meta_info_off : meta_info_off + 0x40], erk, riv)
    if not is_valid_metadata_info(meta_info):
        raise ExtractionError("Local key failed to decrypt SELF metadata header")

    meta_key = meta_info[0x00:0x10]
    meta_iv = meta_info[0x20:0x30]
    meta_body = aes_ctr_transform(d[meta_body_off:hdr_len], meta_key, meta_iv)
    if len(meta_body) < 0x20:
        raise ExtractionError("MetadataHeader too small")

    section_count = u32(meta_body, 0x0C)
    key_count = u32(meta_body, 0x10)
    sections_bytes = section_count * 0x30
    keys_bytes = key_count * 0x10
    if 0x20 + sections_bytes + keys_bytes > len(meta_body):
        raise ExtractionError("Metadata section/key table out of range")
    keys_base = 0x20 + sections_bytes

    ph_bytes = e_phnum * e_phentsize
    sh_bytes = e_shnum * e_shentsize if (e_shnum > 0 and e_shentsize >= 0x40) else 0
    total_elf_size = max(elf_size, e_phoff + ph_bytes, e_shoff + sh_bytes)
    for i in range(e_phnum):
        ph = phdr_off + i * e_phentsize
        p_offset = u64(d, ph + 8)
        p_filesz = u64(d, ph + 32)
        if p_filesz > 0:
            total_elf_size = max(total_elf_size, p_offset + p_filesz)
    if total_elf_size < 0x40 or total_elf_size > MAX_ELF_SIZE:
        raise ExtractionError("Resulting ELF size out of bounds")

    elf = bytearray(total_elf_size)
    elf[0:0x40] = d[elf_off : elf_off + 0x40]
    if e_phoff + ph_bytes > len(elf):
        raise ExtractionError("Program headers do not fit inside ELF")
    elf[e_phoff : e_phoff + ph_bytes] = d[phdr_off : phdr_off + ph_bytes]

    for i in range(section_count):
        ms = 0x20 + i * 0x30
        data_offset = u64(meta_body, ms + 0x00)
        data_size = u64(meta_body, ms + 0x08)
        sec_type = u32(meta_body, ms + 0x10)
        program_idx = u32(meta_body, ms + 0x14)
        encrypted = u32(meta_body, ms + 0x20)
        key_idx = u32(meta_body, ms + 0x24)
        iv_idx = u32(meta_body, ms + 0x28)
        compressed = u32(meta_body, ms + 0x2C)

        if sec_type != META_SEC_PHDR or data_size == 0:
            continue
        if program_idx >= e_phnum:
            raise ExtractionError(f"Invalid program header index in section {i}")
        ph = phdr_off + program_idx * e_phentsize
        p_offset = u64(d, ph + 8)
        p_filesz = u64(d, ph + 32)
        if p_filesz == 0:
            continue
        if data_offset + data_size > len(d):
            raise ExtractionError(f"Section {i} outside SELF bounds")

        blob = d[data_offset : data_offset + data_size]
        if encrypted == META_ENCRYPTED_AES_CTR:
            if key_idx >= key_count or iv_idx >= key_count:
                raise ExtractionError(f"Invalid key/IV index in section {i}")
            seg_key = meta_body[keys_base + key_idx * 16 : keys_base + key_idx * 16 + 16]
            seg_iv = meta_body[keys_base + iv_idx * 16 : keys_base + iv_idx * 16 + 16]
            blob = aes_ctr_transform(blob, seg_key, seg_iv)
        if compressed == META_COMPRESSED_ZLIB:
            blob = inflate_zlib(blob)
        if len(blob) < p_filesz:
            raise ExtractionError(f"Section {i} truncated: {len(blob)} < {p_filesz}")
        if p_offset + p_filesz > len(elf):
            raise ExtractionError(f"Section {i} outside ELF bounds")
        elf[p_offset : p_offset + p_filesz] = blob[:p_filesz]

    if sh_bytes > 0 and shdr_off + sh_bytes <= len(d) and e_shoff + sh_bytes <= len(elf):
        elf[e_shoff : e_shoff + sh_bytes] = d[shdr_off : shdr_off + sh_bytes]

    if u32(elf, 0) != ELF_MAGIC:
        raise ExtractionError("Extracted output does not start with valid ELF header")

    return bytes(elf), "Extracted retail encrypted SELF"


def extract_self(bin_path: Path, out_path: Path, explicit_keys: Path | None) -> str:
    d = bin_path.read_bytes()
    if len(d) < 0x70:
        raise ExtractionError("EBOOT.BIN is too small")

    magic = u32(d, 0)
    if magic == ELF_MAGIC:
        out_path.parent.mkdir(parents=True, exist_ok=True)
        tmp_path = out_path.with_name(f".{out_path.name}.tmp.{os.getpid()}")
        try:
            shutil.copy2(bin_path, tmp_path)
            os.replace(tmp_path, out_path)
        finally:
            if tmp_path.exists():
                tmp_path.unlink()
        return "EBOOT.BIN is already a decrypted ELF"

    if magic != SELF_MAGIC:
        raise ExtractionError("Input file is neither SELF nor ELF")

    key_rev = u16(d, 8)
    hdr_type = u16(d, 10)
    if hdr_type != 1:
        raise ExtractionError("SCE header is not a SELF")

    meta_off = u32(d, 0x0C)
    hdr_len = u64(d, 0x10)
    elf_size = u64(d, 0x18)
    app_info_off = u64(d, 0x28)
    elf_off = u64(d, 0x30)
    phdr_off = u64(d, 0x38)
    shdr_off = u64(d, 0x40)
    seg_info_off = u64(d, 0x48)

    if elf_off + 0x40 > len(d) or u32(d, elf_off) != ELF_MAGIC:
        raise ExtractionError("SELF does not contain a valid ELF header")
    if elf_size == 0 or elf_size > MAX_ELF_SIZE:
        raise ExtractionError("Invalid ELF size in SELF header")

    e_phoff = u64(d, elf_off + 0x20)
    e_shoff = u64(d, elf_off + 0x28)
    e_phentsize = u16(d, elf_off + 0x36)
    e_phnum = u16(d, elf_off + 0x38)
    e_shentsize = u16(d, elf_off + 0x3A)
    e_shnum = u16(d, elf_off + 0x3C)

    if e_phnum == 0 or e_phentsize < 0x38 or phdr_off + e_phnum * e_phentsize > len(d):
        raise ExtractionError("Invalid ELF program header table in SELF")

    if key_rev == DEBUG_KEY_REV or segments_look_plain(d, seg_info_off, e_phnum):
        elf_bytes, reason = extract_unencrypted_self(
            d,
            key_rev,
            elf_size,
            elf_off,
            phdr_off,
            shdr_off,
            seg_info_off,
            e_phoff,
            e_shoff,
            e_phentsize,
            e_phnum,
            e_shentsize,
            e_shnum,
        )
    else:
        self_type = u32(d, app_info_off + 12) if app_info_off + 16 <= len(d) else 0
        elf_bytes, reason = extract_retail_encrypted_self(
            d,
            self_type,
            key_rev,
            meta_off,
            hdr_len,
            elf_size,
            elf_off,
            phdr_off,
            shdr_off,
            e_phoff,
            e_shoff,
            e_phentsize,
            e_phnum,
            e_shentsize,
            e_shnum,
            explicit_keys,
        )

    atomic_write_bytes(out_path, elf_bytes)
    return reason


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description="Extract PS3 SELF/EBOOT.BIN into EBOOT.elf")
    parser.add_argument("--import-cs-keys", nargs=2, metavar=("KEY_VAULT_CS", "OUT_JSON"))
    parser.add_argument("--keys", type=Path, default=None, help="Path to key_vault.json")
    parser.add_argument("input", nargs="?", type=Path, help="Input EBOOT.BIN or EBOOT.elf")
    parser.add_argument("output", nargs="?", type=Path, help="Output EBOOT.elf")
    args = parser.parse_args(argv)

    try:
        if args.import_cs_keys:
            cs_path = Path(args.import_cs_keys[0])
            out_json = Path(args.import_cs_keys[1])
            count = import_cs_keys(cs_path, out_json)
            print(f"Imported {count} key entry(s) into {out_json}")
            return EXIT_OK

        if not args.input or not args.output:
            parser.print_help(sys.stderr)
            return EXIT_INVALID

        reason = extract_self(args.input, args.output, args.keys)
        print(reason)
        return EXIT_OK
    except ExtractionError as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        return exc.exit_code


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
