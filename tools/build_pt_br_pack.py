"""Build the local PT-BR resource pack from the RC2 contribution and a PAL dump.

The RC2 package stores block deltas over the original English D00.ARC resources
(19 UI archives, 191 card textures and font/common_English.txb).  This tool
validates the original hashes, applies the deltas offline (including SEGS v5
repacking and PAR/pastrtbl rebuilds), expands every duplicate PAA entry that
holds the same bytes, and writes a compact pack consumed by
bakugan-recomp/pt_br_mod.h at runtime.

The generated pack is derivative game data: keep it outside version control.
"""

from __future__ import annotations

import argparse
import base64
import hashlib
import json
import os
import struct
import sys
import zlib
from collections import Counter, defaultdict
from dataclasses import dataclass
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DEFAULT_SOURCE = ROOT / "360-data" / "pt-br" / "Bakugan_PTBR_RC2_Dev"
DEFAULT_GAME = ROOT / "game" / "PS3_GAME" / "USRDIR"
MANIFEST_DIGEST = "313cb956501583df1fd36265629191d4a794e377d32b098880e2a12ebbc7feee"
PACK_MAGIC = b"PTBRPK1\0"
PACK_VERSION = 1


def default_out() -> Path:
    local = os.environ.get("LOCALAPPDATA")
    base = Path(local) / "BakuganRecomp" if local else ROOT
    return base / "mods" / "pt_br" / "pt_br_resources.bin"


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def align(value: int, multiple: int) -> int:
    return (value + multiple - 1) // multiple * multiple


def segs_unpack(blob: bytes):
    magic, ver, count, total, packed_len = struct.unpack_from(">4sHHII", blob)
    if magic != b"segs" or ver != 5 or packed_len != len(blob):
        raise ValueError("cabecera SEGS inesperada")
    chunks = []
    for i in range(count):
        comp_sz, raw_sz, off = struct.unpack_from(">HHI", blob, 16 + i * 8)
        pos = off & ~1
        data = blob[pos:pos + (comp_sz or 65536)]
        raw = zlib.decompress(data, -15) if off & 1 else data
        if len(raw) != (raw_sz or 65536):
            raise ValueError("segmento SEGS inválido")
        chunks.append((raw, data, bool(off & 1)))
    if sum(len(raw) for raw, _, _ in chunks) != total:
        raise ValueError("tamaño descomprimido SEGS inválido")
    return chunks


def segs_repack(original: bytes, modified: bytes) -> bytes:
    chunks = segs_unpack(original)
    count = len(chunks)
    header_end = align(16 + 8 * count, 16)
    out = bytearray(original[:16]) + bytearray(header_end - 16)
    cursor = 0
    for i, (raw, old_data, old_flag) in enumerate(chunks):
        new_raw = modified[cursor:cursor + len(raw)]
        cursor += len(raw)
        if new_raw != raw:
            comp = zlib.compressobj(9, zlib.DEFLATED, -15)
            compressed = comp.compress(new_raw) + comp.flush()
            flag = len(compressed) < len(new_raw)
            data = compressed if flag else new_raw
        else:
            data, flag = old_data, old_flag
        struct.pack_into(">HHI", out, 16 + i * 8, len(data) % 65536,
                         len(new_raw) % 65536, len(out) | int(flag))
        out += data
        out += bytes(align(len(out), 16) - len(out))
    if cursor != len(modified) or len(out) > len(original):
        raise ValueError(f"el recurso no cabe: {len(out)} > {len(original)}")
    out += bytes(len(original) - len(out))
    if b"".join(chunk[0] for chunk in segs_unpack(bytes(out))) != modified:
        raise ValueError("la revalidación SEGS falló")
    return bytes(out)


def par_tables(bank: bytes):
    if bank[:4] != b"PAR\x02" or struct.unpack_from(">I", bank, 8)[0] != 8:
        raise ValueError("formato PAR inesperado")
    starts = struct.unpack_from(">8I", bank, 16)
    sizes = struct.unpack_from(">8I", bank, 0x150)
    if starts[0] != 0x180 or any(start % 128 for start in starts):
        raise ValueError("alineación PAR inesperada")
    result = []
    for j, (start, size) in enumerate(zip(starts, sizes)):
        limit = starts[j + 1] if j < 7 else len(bank)
        if start + size > limit or any(bank[start + size:limit]):
            raise ValueError("límites PAR inválidos")
        name = bank[48 + 32 * j:80 + 32 * j].split(b"\0")[0].decode().split(".")[0]
        table = bank[start:start + size]
        if table[:8] != b"pastrtbl":
            raise ValueError("tabla inesperada")
        count, offsets_off, lengths_off = struct.unpack_from(">III", table, 12)
        offsets = struct.unpack_from(f">{count}I", table, offsets_off)
        lengths = struct.unpack_from(f">{count}H", table, lengths_off)
        if (offsets_off != 32 or
                lengths_off != align(offsets_off + 4 * count, 16) or
                offsets[0] != align(lengths_off + 2 * count, 16)):
            raise ValueError("cabecera pastrtbl inesperada")
        strings = []
        for i, offset in enumerate(offsets):
            next_offset = offsets[i + 1] if i + 1 < count else len(table)
            raw_len = lengths[i] * 2
            if (offset % 16 or next_offset != align(offset + raw_len + 2, 16) or
                    any(table[offset + raw_len:next_offset])):
                raise ValueError(f"registro inválido: {name}/{i}")
            strings.append(table[offset:offset + raw_len].decode("utf-16-be"))
        result.append((name, table[:offsets[0]], offsets_off, lengths_off, strings))
    return result


def message_tokens(text: str) -> Counter:
    return Counter(ch for ch in text
                   if 0xE000 <= ord(ch) <= 0xF8FF or 0x2460 <= ord(ch) <= 0x2473)


def rebuild_text(original: bytes, ops: list[dict]) -> bytes:
    changes = {(op["table"], op["id"]): op["text"] for op in ops}
    if len(changes) != len(ops):
        raise ValueError("IDs duplicados")
    new = bytearray(original[:0x180])
    used = set()
    for j, (name, head, offsets_off, lengths_off, strings) in enumerate(par_tables(original)):
        table = bytearray(head)
        for i, old in enumerate(strings):
            key = (name, i)
            text = changes.get(key, old)
            if key in changes:
                used.add(key)
                if message_tokens(text) != message_tokens(old) or "\0" in text:
                    raise ValueError(f"control inválido: {key}")
            raw = text.encode("utf-16-be")
            struct.pack_into(">I", table, offsets_off + i * 4, len(table))
            struct.pack_into(">H", table, lengths_off + i * 2, len(raw) // 2)
            table.extend(raw + b"\0\0")
            table.extend(bytes(align(len(table), 16) - len(table)))
        new.extend(bytes(align(len(new), 128) - len(new)))
        struct.pack_into(">I", new, 16 + 4 * j, len(new))
        struct.pack_into(">I", new, 0x150 + 4 * j, len(table))
        new.extend(table)
    if used != set(changes):
        raise ValueError("IDs inexistentes")
    if len(new) > len(original):
        raise ValueError(f"el banco excede el espacio disponible: {len(new)} > {len(original)}")
    new.extend(bytes(len(original) - len(new)))
    old_tables = par_tables(original)
    new_tables = par_tables(bytes(new))
    for (name, _, _, _, before), (new_name, _, _, _, after) in zip(old_tables, new_tables):
        if name != new_name or len(before) != len(after):
            raise ValueError("tabla alterada indebidamente")
        if any(text != changes.get((name, i), before[i]) for i, text in enumerate(after)):
            raise ValueError("falló la revalidación de textos")
    return bytes(new)


def raw_resource(blob: bytes) -> bytes:
    return b"".join(chunk[0] for chunk in segs_unpack(blob))


def decoded_resource(blob: bytes, record: dict) -> bytes:
    return raw_resource(blob) if record["packed"] else blob


def compatible(blob: bytes, record: dict) -> bool:
    if len(blob) != record["size"]:
        return False
    try:
        return sha256(decoded_resource(blob, record)) == record["before"]
    except Exception:
        return False


def build_resource(original: bytes, record: dict) -> bytes:
    if not compatible(original, record):
        raise ValueError("original incompatible: " + record["name"])
    if "ops" in record:
        result = rebuild_text(original, record["ops"])
        if len(result) != record["size"] or sha256(result) != record["after"]:
            raise ValueError("error al validar los textos")
        return result
    data = bytearray(decoded_resource(original, record))
    if sha256(data) != record["before"]:
        raise ValueError("error al decodificar " + record["name"])
    diff = zlib.decompress(base64.b64decode(record["patch"], validate=True))
    if len(diff) != record["blocks"] * 20:
        raise ValueError("bloques del paquete incompletos")
    end = 0
    for offset, block in struct.iter_unpack(">I16s", diff):
        if offset < end or offset % 16 or offset + 16 > len(data):
            raise ValueError("posición de textura incorrecta")
        data[offset:offset + 16] = bytes(a ^ b for a, b in zip(data[offset:offset + 16], block))
        end = offset + 16
    if sha256(data) != record["after"]:
        raise ValueError("falló la validación de las texturas traducidas")
    if not record["packed"]:
        return bytes(data)
    packed = segs_repack(original, bytes(data))
    if len(packed) != record["size"] or sha256(raw_resource(packed)) != record["after"]:
        raise ValueError("falló la validación tras compactar " + record["name"])
    return packed


@dataclass(frozen=True)
class PaaEntry:
    index: int
    name: str
    arc_off: int
    arc_size: int


def read_paa(bin_path: Path) -> list[PaaEntry]:
    data = bin_path.read_bytes()
    if len(data) < 0x24 or data[:4] != b"PAA\0":
        raise ValueError(f"cabecera PAA inválida en {bin_path}")
    _magic, _ver, count, table_off, dir_off = struct.unpack_from(">4sIIII", data, 0)
    if table_off + count * 16 > len(data) or dir_off + count * 4 > len(data):
        raise ValueError("tabla PAA fuera de rango")
    entries = []
    for i in range(count):
        name_off, arc_size, _u2, _u3 = struct.unpack_from(">IIII", data, table_off + i * 16)
        (arc_off,) = struct.unpack_from(">I", data, dir_off + i * 4)
        if name_off >= len(data):
            raise ValueError("nombre PAA fuera de rango")
        end = data.find(b"\0", name_off)
        if end < 0:
            raise ValueError("nombre PAA sin terminador")
        name = data[name_off:end].decode("ascii", errors="replace")
        entries.append(PaaEntry(i, name, arc_off, arc_size))
    return entries


def build(source: Path, game_dir: Path, out_path: Path) -> None:
    manifest_path = source / "data" / "dados.json"
    manifest_bytes = manifest_path.read_bytes()
    if sha256(manifest_bytes) != MANIFEST_DIGEST:
        raise SystemExit("dados.json no coincide con el snapshot RC2 esperado")
    manifest = json.loads(manifest_bytes.decode("utf-8"))

    bin_path = game_dir / "D00.BIN"
    arc_path = game_dir / "D00.ARC"
    for path in (bin_path, arc_path):
        if not path.is_file():
            raise SystemExit(f"falta el dump del juego: {path}")
    bin_bytes = bin_path.read_bytes()
    if sha256(bin_bytes) != manifest["index_sha256"]:
        raise SystemExit("D00.BIN no es la edición PAL BLES00758 esperada")
    entries = read_paa(bin_path)

    by_key = defaultdict(list)
    by_name_size = defaultdict(list)
    for entry in entries:
        by_key[(entry.arc_off, entry.arc_size)].append(entry)
        by_name_size[(entry.name, entry.arc_size)].append(entry)

    banks = manifest["banks"]
    bank_blobs: list[bytes] = []
    ranges: list[tuple[int, int, int]] = []
    seen_ranges: set[tuple[int, int]] = set()
    duplicate_groups = 0
    duplicate_extra = 0

    with arc_path.open("rb") as arc:
        for bank in banks:
            own = by_key.get((bank["offset"], bank["size"]), [])
            if not own:
                raise SystemExit(f"no hay entrada PAA para el banco {bank['id']} ({bank['name']})")
            names = {entry.name for entry in own}
            candidates = [entry for entry in entries
                          if entry.name in names and entry.arc_size == bank["size"]]
            matched = []
            for entry in candidates:
                arc.seek(entry.arc_off)
                original = arc.read(entry.arc_size)
                if len(original) != entry.arc_size:
                    raise SystemExit(f"D00.ARC truncado en {entry.name}")
                if compatible(original, bank):
                    matched.append(entry)
            own_indices = {entry.index for entry in own}
            matched_indices = {entry.index for entry in matched}
            if not own_indices.issubset(matched_indices):
                raise SystemExit(f"el banco {bank['id']} ({bank['name']}) no coincide con su original")
            if len(matched) > len(own):
                duplicate_groups += 1
                duplicate_extra += len(matched) - len(own)

            arc.seek(bank["offset"])
            original = arc.read(bank["size"])
            if len(original) != bank["size"]:
                raise SystemExit(f"D00.ARC truncado en el banco {bank['id']}")
            patched = build_resource(original, bank)
            if len(patched) != bank["size"]:
                raise SystemExit(f"el banco {bank['id']} cambió de tamaño")
            bank_index = len(bank_blobs)
            bank_blobs.append(patched)
            for entry in matched:
                key = (entry.arc_off, entry.arc_size)
                if key in seen_ranges:
                    continue
                seen_ranges.add(key)
                ranges.append((entry.arc_off, entry.arc_size, bank_index))

    ranges.sort(key=lambda item: (item[0], item[1]))
    for previous, current in zip(ranges, ranges[1:]):
        if previous[0] + previous[1] > current[0]:
            raise SystemExit("rangos PAA solapados entre bancos distintos")

    compressed = []
    for blob in bank_blobs:
        comp = zlib.compressobj(9, zlib.DEFLATED, -15)
        compressed.append(comp.compress(blob) + comp.flush())

    header_size = 20 + 16 * len(bank_blobs) + 12 * len(ranges)
    cursor = header_size
    offsets = []
    for blob in compressed:
        offsets.append(cursor)
        cursor += len(blob)

    out = bytearray()
    out += struct.pack("<8sIII", PACK_MAGIC, PACK_VERSION, len(bank_blobs), len(ranges))
    for raw_blob, offset, blob in zip(bank_blobs, offsets, compressed):
        out += struct.pack("<QII", offset, len(blob), len(raw_blob))
    for arc_off, size, bank_index in ranges:
        out += struct.pack("<III", arc_off, size, bank_index)
    if len(out) != header_size:
        raise SystemExit("cabecera del pack inconsistente")
    for raw_blob, blob in zip(bank_blobs, compressed):
        out += blob
        if zlib.decompress(bytes(blob), -15) != raw_blob:
            raise SystemExit("falló la verificación del pack comprimido")

    out_path.parent.mkdir(parents=True, exist_ok=True)
    temp_path = out_path.with_name(out_path.name + ".tmp")
    temp_path.write_bytes(bytes(out))
    os.replace(temp_path, out_path)

    print(f"PT-BR pack: {len(banks)} bancos, {len(ranges)} rangos PAA "
          f"({duplicate_extra} duplicados extra en {duplicate_groups} recursos)")
    print(f"escrito: {out_path} ({len(out):,} bytes)")
    print(f"verificado: {len(banks)}/{len(banks)} hashes 'after' y {len(ranges)} rangos")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, default=DEFAULT_SOURCE,
                        help="carpeta Bakugan_PTBR_RC2_Dev del paquete RC2")
    parser.add_argument("--game-dir", type=Path, default=DEFAULT_GAME,
                        help="carpeta USRDIR con D00.BIN y D00.ARC (PAL BLES00758)")
    parser.add_argument("--out", type=Path, default=None,
                        help="archivo de salida (por defecto %%LOCALAPPDATA%%\\BakuganRecomp\\mods\\pt_br\\pt_br_resources.bin)")
    args = parser.parse_args()
    out_path = args.out if args.out else default_out()
    build(args.source, args.game_dir, out_path)
    return 0


if __name__ == "__main__":
    sys.exit(main())
