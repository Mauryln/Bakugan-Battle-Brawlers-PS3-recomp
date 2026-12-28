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
import math
import os
import re
import struct
import sys
import unicodedata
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
SCENES_MAGIC = b"PTBRSC1\0"
FONT_MAGIC = b"PTBRFT1\0"
VOICES_MAGIC = b"PTBRVC1\0"
FONT_B_SHA256 = "c53b61471111e934926ae5a61df4657d01810460122f511959bc176c48b25797"
REQUIRED_PT_GLYPHS = "\u00e3\u00f5\u00e7\u00e1\u00e9\u00ed\u00f3\u00fa\u00e2\u00ea\u00f4" \
                      "\u00c3\u00d5\u00c7\u00c1\u00c9\u00cd\u00d3\u00da\u00c2\u00ca\u00d4"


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


def adapt_txb_ops_for_us(ops: list[dict]) -> list[dict]:
    """Adapt EU common_English.txb text ops for NTSC-U (BLUS30356):
    - Discard PAL-only common IDs 1068 and 1069.
    - Remap staffcredits IDs by -1 (skipping any ID < 1).
    """
    adapted: list[dict] = []
    for op in ops:
        table = op.get("table", "")
        idx = op.get("id", -1)
        if table == "common" and idx in (1068, 1069):
            continue
        if table == "staffcredits":
            if idx <= 0:
                continue
            new_op = dict(op)
            new_op["id"] = idx - 1
            adapted.append(new_op)
            continue
        adapted.append(op)
    return adapted


def build_resource(original: bytes, record: dict, region: str = "eu") -> bytes:
    if "ops" in record:
        ops = adapt_txb_ops_for_us(record["ops"]) if region == "us" else record["ops"]
        if region == "eu":
            if not compatible(original, record):
                raise ValueError("original incompatible: " + record["name"])
        result = rebuild_text(original, ops)
        if region == "eu" and (len(result) != record["size"] or sha256(result) != record["after"]):
            raise ValueError("error al validar los textos")
        if len(result) != len(original):
            raise ValueError("el banco de textos cambió de tamaño")
        return result
    if not compatible(original, record):
        raise ValueError("original incompatible: " + record["name"])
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


def parse_legendas(path: Path) -> dict[int, list[dict]]:
    data = json.loads(path.read_bytes().decode("utf-8"))
    if data.get("format_version") != 1:
        raise ValueError("versión de legendas.json inesperada")
    raw = data.get("scenes")
    if not isinstance(raw, dict) or not raw:
        raise ValueError("legendas.json sin escenas")
    scenes: dict[int, list[dict]] = {}
    for key, cues in raw.items():
        scene_id = int(key)
        if scene_id in scenes or not isinstance(cues, list):
            raise ValueError(f"escena inválida: {key}")
        previous = 0.0
        parsed = []
        for cue in cues:
            start = float(cue["start"])
            end = float(cue["end"])
            text = unicodedata.normalize("NFC", str(cue["text"]))
            if not (math.isfinite(start) and math.isfinite(end) and
                    0.0 <= previous <= start < end < 600.0):
                raise ValueError(f"intervalo inválido en escena {scene_id}")
            if not text or "\0" in text:
                raise ValueError(f"texto inválido en escena {scene_id}")
            parsed.append({"id": int(cue.get("id", 0)), "start": start,
                           "end": end, "text": text})
            previous = end
        scenes[scene_id] = parsed
    return scenes


def map_scripts_to_scenes(entries: list["PaaEntry"], scene_ids: list[int]) -> dict[int, "PaaEntry"]:
    pattern = re.compile(r"^story/cutscene/script_mev_(\d+)(?:_([a-z]))?\.bin$")
    scripts = []
    for entry in entries:
        match = pattern.match(entry.name)
        if match:
            scripts.append(((int(match.group(1)), match.group(2) or "", entry.index), entry))
    scripts.sort(key=lambda item: item[0])
    ordered = sorted(scene_ids)
    if len(scripts) != len(ordered):
        raise ValueError(f"scripts de escena ({len(scripts)}) != escenas ({len(ordered)})")
    return {scene_id: item[1] for scene_id, item in zip(ordered, scripts)}


def alpha_dxt5(data: bytes, width: int, height: int) -> bytes:
    if len(data) != width * height:
        raise ValueError("dimensión de textura DXT5 incompatible")
    out = bytearray(width * height)
    offset = 0
    for y in range(0, height, 4):
        for x in range(0, width, 4):
            a0, a1 = data[offset], data[offset + 1]
            if a0 > a1:
                values = [a0, a1] + [(a0 * (7 - i) + a1 * i) // 7 for i in range(1, 7)]
            else:
                values = ([a0, a1] + [(a0 * (5 - i) + a1 * i) // 5 for i in range(1, 5)] +
                          [0, 255])
            bits = int.from_bytes(data[offset + 2:offset + 8], "little")
            offset += 16
            for j in range(4):
                row = (y + j) * width + x
                for i in range(4):
                    out[row + i] = values[(bits >> (3 * (j * 4 + i))) & 7]
    return bytes(out)


def extract_font_b(game_dir: Path, entries: list["PaaEntry"]) -> dict[int, tuple[bytes, int]]:
    entry = next((item for item in entries if item.name == "font/font.bin"), None)
    if entry is None:
        raise ValueError("font/font.bin no está en D00.BIN")
    with (game_dir / "D00.ARC").open("rb") as arc:
        arc.seek(entry.arc_off)
        data = arc.read(entry.arc_size)
    if sha256(data) != FONT_B_SHA256:
        raise ValueError("font/font.bin no coincide con la fuente B PAL esperada")
    offset, length = struct.unpack_from(">II", data, 20)
    font_data = data[offset:offset + length]
    table_offset = struct.unpack_from(">I", font_data, 16)[0]
    table = font_data[table_offset:]
    tex_offset, tex_size = struct.unpack_from(">II", table, 16)
    if table[24] != 0x88 or struct.unpack_from(">HH", table, 32) != (1024, 1024):
        raise ValueError("formato inesperado de la fuente B")
    if tex_size != 1024 * 1024:
        raise ValueError("tamaño inesperado del atlas de la fuente B")
    alpha = alpha_dxt5(table[tex_offset:tex_offset + tex_size], 1024, 1024)
    glyphs: dict[int, tuple[bytes, int]] = {}
    for code in range(32, 256):
        cell = code - 3
        x = (cell % 32) * 32
        y = (cell // 32) * 32
        glyph = bytes(alpha[(y + j) * 1024 + x + k] for j in range(32) for k in range(32))
        columns = [index % 32 for index, value in enumerate(glyph) if value > 8]
        if columns:
            glyphs[code] = (glyph, max(columns) + 3)
    glyphs[32] = (bytes(1024), 8)
    missing = [ch for ch in REQUIRED_PT_GLYPHS if ord(ch) not in glyphs]
    if missing:
        raise ValueError("la fuente B no soporta glifos portugueses: " + "".join(missing))
    return glyphs


def caption_clean(text: str) -> str:
    replacements = {
        "\u2026": "...", "\u2019": "'", "\u2018": "'", "\u201c": '"', "\u201d": '"',
        "\u2013": "-", "\u2014": "-", "\u00a0": " ",
    }
    out = []
    for ch in unicodedata.normalize("NFC", text):
        out.append(replacements.get(ch, ch))
    return "".join(out)


def caption_supported(glyphs: dict[int, tuple[bytes, int]], text: str) -> bool:
    for ch in caption_clean(text):
        if ch == "\n":
            continue
        if ord(ch) > 255 or ord(ch) not in glyphs:
            return False
    return True


def build_font_blob(glyphs: dict[int, tuple[bytes, int]]) -> bytes:
    records = sorted(glyphs.items())
    out = bytearray(struct.pack("<8sII", FONT_MAGIC, 1, len(records)))
    for code, (alpha, advance) in records:
        if not (0 <= code <= 255 and len(alpha) == 1024 and 0 < advance <= 255):
            raise ValueError(f"glifo inválido: {code}")
        out += struct.pack("<BBH", code, advance, 0) + alpha
    return bytes(out)


def build_scenes_blob(scenes: dict[int, list[dict]],
                      scripts: dict[int, "PaaEntry"],
                      glyphs: dict[int, tuple[bytes, int]]) -> tuple[bytes, dict]:
    strings = bytearray()
    cache: dict[str, tuple[int, int]] = {}

    def add_string(text: str) -> tuple[int, int]:
        if text in cache:
            return cache[text]
        raw = text.encode("utf-8")
        result = (len(strings), len(raw))
        strings.extend(raw)
        cache[text] = result
        return result

    scene_records = []
    cue_records = []
    for scene_id in sorted(scenes):
        first = len(cue_records)
        for cue in scenes[scene_id]:
            if not caption_supported(glyphs, cue["text"]):
                bad = sorted({ch for ch in caption_clean(cue["text"])
                              if ch != "\n" and (ord(ch) > 255 or ord(ch) not in glyphs)})
                raise ValueError(f"glifos no soportados en escena {scene_id}: {bad}")
            text_off, text_len = add_string(cue["text"])
            cue_records.append((cue["start"], cue["end"], text_off, text_len, cue["id"], 0))
        script = scripts.get(scene_id)
        if script is not None:
            name_off, name_len = add_string(script.name.rsplit("/", 1)[-1])
            script_off, script_size = script.arc_off, script.arc_size
        else:
            name_off = name_len = script_off = script_size = 0
        scene_records.append((scene_id, first, len(scenes[scene_id]),
                              script_off, script_size, name_off, name_len, 0))
    header = struct.pack("<8sIIII", SCENES_MAGIC, 1, len(scene_records),
                         len(cue_records), len(strings))
    out = bytearray(header)
    for record in scene_records:
        out += struct.pack("<IIIIIIII", *record)
    for record in cue_records:
        out += struct.pack("<ddIIII", *record)
    out += strings
    return bytes(out), {"scenes": len(scene_records), "cues": len(cue_records),
                        "bytes": len(out)}


def parse_scenes_blob(blob: bytes) -> dict:
    magic, version, scene_count, cue_count, string_size = struct.unpack_from("<8sIIII", blob, 0)
    if magic != SCENES_MAGIC or version != 1:
        raise ValueError("blob de escenas inválido")
    cursor = 24
    scene_records = []
    for _ in range(scene_count):
        scene_records.append(struct.unpack_from("<IIIIIIII", blob, cursor))
        cursor += 32
    cue_records = []
    for _ in range(cue_count):
        cue_records.append(struct.unpack_from("<ddIIII", blob, cursor))
        cue_records[-1] = {"start": cue_records[-1][0], "end": cue_records[-1][1],
                           "text_off": cue_records[-1][2], "text_len": cue_records[-1][3],
                           "id": cue_records[-1][4]}
        cursor += 32
    if cursor + string_size != len(blob):
        raise ValueError("tamaño de blob de escenas inconsistente")
    strings = blob[cursor:]
    return {"scenes": scene_records, "cues": cue_records, "strings": strings}


def parse_font_blob(blob: bytes) -> dict[int, tuple[bytes, int]]:
    magic, version, count = struct.unpack_from("<8sII", blob, 0)
    if magic != FONT_MAGIC or version != 1:
        raise ValueError("blob de fuente inválido")
    if 16 + count * 1028 != len(blob):
        raise ValueError("tamaño de blob de fuente inconsistente")
    glyphs = {}
    cursor = 16
    for _ in range(count):
        code, advance, _reserved = struct.unpack_from("<BBH", blob, cursor)
        alpha = blob[cursor + 4:cursor + 1028]
        cursor += 1028
        if code in glyphs:
            raise ValueError(f"glifo duplicado: {code}")
        glyphs[code] = (alpha, advance)
    return glyphs

VOICE_CONTEXTS = {"battle": 0, "tutorial": 1, "selection": 2, "intro": 3}
VOICE_PLACEMENTS = {"normal": 0, "below_banner": 1, "victory": 2, "above_tips": 3}


def parse_voices(source: Path) -> dict:
    data_dir = source / "data"
    falas = json.loads((data_dir / "falas_ptbr.json").read_text(encoding="utf-8"))
    policy = json.loads((data_dir / "voice_policy.json").read_text(encoding="utf-8"))
    if not isinstance(falas, dict) or not isinstance(falas.get("entries"), dict):
        raise ValueError("invalid falas_ptbr.json")
    if not isinstance(policy, dict):
        raise ValueError("invalid voice_policy.json")
    return {"entries": falas["entries"], "policy": policy}


def _voice_flag(entry: dict, policy: dict) -> int:
    if policy["context"] not in VOICE_CONTEXTS:
        raise ValueError(f"invalid voice context: {policy['context']}")
    if policy["entrance_context"] not in VOICE_CONTEXTS:
        raise ValueError(f"invalid entrance context: {policy['entrance_context']}")
    if policy["placement"] not in VOICE_PLACEMENTS:
        raise ValueError(f"invalid placement: {policy['placement']}")
    flags = 0
    if policy.get("ui_only"):
        flags |= 1
    if policy.get("hide_with_dialogue"):
        flags |= 2
    flags |= VOICE_CONTEXTS[policy["context"]] << 2
    flags |= VOICE_CONTEXTS[policy["entrance_context"]] << 4
    flags |= VOICE_PLACEMENTS[policy["placement"]] << 6
    if entry.get("status") == "texto_nativo_correspondente":
        flags |= 1 << 9
    return flags


def build_voices_blob(data: dict) -> tuple[bytes, dict]:
    entries_in = data["entries"]
    policy = data["policy"]
    strings = bytearray()
    cache: dict[str, tuple[int, int]] = {}

    def add_string(text: str) -> tuple[int, int]:
        if not text:
            return 0, 0
        if text in cache:
            return cache[text]
        raw = text.encode("utf-8")
        result = (len(strings), len(raw))
        strings.extend(raw)
        cache[text] = result
        return result

    prepared = []
    for key, entry in entries_in.items():
        item = dict(entry)
        item["_hash"] = key
        prepared.append(item)
    prepared.sort(key=lambda e: (str(e.get("tag", "")).upper(),
                                 tuple(str(a).lower() for a in e.get("aliases", []))))

    records = []
    cues = []
    aliases = []
    for entry in prepared:
        if not entry.get("cues"):
            continue
        tag = str(entry.get("tag", ""))
        if not tag:
            raise ValueError("voice entry without tag")
        entry_aliases = entry.get("aliases") or []
        if not entry_aliases:
            raise ValueError(f"voice entry without aliases: {tag}")
        if len(entry_aliases) > 65535:
            raise ValueError(f"too many aliases: {tag}")
        key = entry["_hash"]
        if key not in policy:
            raise ValueError(f"missing voice_policy for {tag}")
        pol = policy[key]
        cue_start = len(cues)
        for cue in entry["cues"]:
            start = float(cue["start"])
            end = float(cue["end"])
            text = str(cue.get("text", ""))
            if not (math.isfinite(start) and math.isfinite(end) and 0.0 <= start < end < 600.0):
                raise ValueError(f"invalid voice cue in {tag}")
            if not text:
                raise ValueError(f"empty voice cue in {tag}")
            text_off, text_len = add_string(text)
            cues.append((start, end, text_off, text_len, int(cue.get("id", 0)), 0))
        alias_start = len(aliases)
        for alias in entry_aliases:
            off, ln = add_string(str(alias).lower())
            aliases.append((off, ln))
        duration = float(entry.get("duration_s", 0.0))
        if not math.isfinite(duration) or duration <= 0.0 or duration >= 600.0:
            raise ValueError(f"invalid voice duration in {tag}")
        tag_off, tag_len = add_string(tag)
        speaker_off, speaker_len = add_string(str(pol.get("speaker", "")))
        records.append((tag_off, tag_len, speaker_off, speaker_len,
                        cue_start, len(entry["cues"]), alias_start, len(entry_aliases),
                        duration, _voice_flag(entry, pol), 0))

    header = struct.pack("<8sIIIII", VOICES_MAGIC, 1, len(records), len(cues),
                         len(aliases), len(strings))
    out = bytearray(header)
    for record in records:
        out += struct.pack("<IIIIIIIIdII", *record)
    for record in cues:
        out += struct.pack("<ddIIII", *record)
    for record in aliases:
        out += struct.pack("<II", *record)
    out += strings
    return bytes(out), {"entries": len(records), "cues": len(cues),
                        "aliases": len(aliases), "bytes": len(out)}


def parse_voices_blob(blob: bytes) -> dict:
    magic, version, entry_count, cue_count, alias_count, string_size = struct.unpack_from(
        "<8sIIIII", blob, 0)
    if magic != VOICES_MAGIC or version != 1:
        raise ValueError("invalid voice blob")
    expected = 28 + entry_count * 48 + cue_count * 32 + alias_count * 8 + string_size
    if expected != len(blob):
        raise ValueError("inconsistent voice blob size")
    cursor = 28
    entries = []
    for _ in range(entry_count):
        entries.append(struct.unpack_from("<IIIIIIIIdII", blob, cursor))
        cursor += 48
    cues = []
    for _ in range(cue_count):
        cues.append(struct.unpack_from("<ddIIII", blob, cursor))
        cursor += 32
    aliases = []
    for _ in range(alias_count):
        aliases.append(struct.unpack_from("<II", blob, cursor))
        cursor += 8
    if cursor + string_size != len(blob):
        raise ValueError("voice strings out of range")
    return {"entries": entries, "cues": cues, "aliases": aliases, "strings": blob[cursor:]}


def build(source: Path, game_dir: Path, out_path: Path, region: str = "auto") -> None:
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
    is_eu_bin = sha256(bin_bytes) == manifest["index_sha256"]
    if region == "auto":
        region = "eu" if is_eu_bin else "us"
    elif region == "eu" and not is_eu_bin:
        raise SystemExit("D00.BIN no es la edición PAL BLES00758 esperada")
    entries = read_paa(bin_path)

    by_key = defaultdict(list)
    by_name = defaultdict(list)
    for entry in entries:
        by_key[(entry.arc_off, entry.arc_size)].append(entry)
        by_name[entry.name].append(entry)

    banks = manifest["banks"]
    bank_blobs: list[bytes] = []
    ranges: list[tuple[int, int, int]] = []
    seen_ranges: set[tuple[int, int]] = set()
    duplicate_groups = 0
    duplicate_extra = 0

    with arc_path.open("rb") as arc:
        for bank in banks:
            is_txb = "ops" in bank
            if region == "eu":
                own = by_key.get((bank["offset"], bank["size"]), [])
                if not own:
                    raise SystemExit(f"no hay entrada PAA para el banco {bank['id']} ({bank['name']})")
                names = {entry.name for entry in own}
                candidates = [entry for entry in entries
                              if entry.name in names and entry.arc_size == bank["size"]]
            else:
                # NTSC-U (BLUS30356): resolve real PAA path from entry index (dados.json
                # stores human labels for some banks such as id 35 / 2530).
                bank_id = bank["id"]
                target_name = (entries[bank_id].name
                               if 0 <= bank_id < len(entries) else bank["name"])
                candidates = [entry for entry in by_name.get(target_name, [])
                              if is_txb or entry.arc_size == bank["size"]]
                if not candidates:
                    raise SystemExit(f"no hay entrada PAA US para el banco {bank['id']} ({target_name})")
                own = [candidates[0]]

            matched = []
            for entry in candidates:
                arc.seek(entry.arc_off)
                original = arc.read(entry.arc_size)
                if len(original) != entry.arc_size:
                    raise SystemExit(f"D00.ARC truncado en {entry.name}")
                if (region == "us" and is_txb) or compatible(original, bank):
                    matched.append(entry)
            if not matched:
                raise SystemExit(f"el banco {bank['id']} ({bank['name']}) no coincide con su original ({region})")
            if region == "eu":
                own_indices = {entry.index for entry in own}
                matched_indices = {entry.index for entry in matched}
                if not own_indices.issubset(matched_indices):
                    raise SystemExit(f"el banco {bank['id']} ({bank['name']}) no coincide con su original")
            if len(matched) > len(own):
                duplicate_groups += 1
                duplicate_extra += len(matched) - len(own)

            primary = own[0] if region == "eu" else matched[0]
            arc.seek(primary.arc_off)
            original = arc.read(primary.arc_size)
            if len(original) != primary.arc_size:
                raise SystemExit(f"D00.ARC truncado en el banco {bank['id']}")
            patched = build_resource(original, bank, region=region)
            if len(patched) != primary.arc_size:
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

    scenes_path = source / "data" / "legendas.json"
    scenes = parse_legendas(scenes_path)
    script_map = map_scripts_to_scenes(entries, sorted(scenes))
    glyphs = extract_font_b(game_dir, entries)
    scenes_blob, scene_stats = build_scenes_blob(scenes, script_map, glyphs)
    font_blob = build_font_blob(glyphs)
    parsed_scenes = parse_scenes_blob(scenes_blob)
    if len(parsed_scenes["scenes"]) != len(scenes) or len(parsed_scenes["cues"]) != scene_stats["cues"]:
        raise SystemExit("falló la revalidación del blob de escenas")
    if parse_font_blob(font_blob) != glyphs:
        raise SystemExit("font blob revalidation failed")
    voices = parse_voices(source)
    voices_blob, voice_stats = build_voices_blob(voices)
    parsed_voices = parse_voices_blob(voices_blob)
    if (len(parsed_voices["entries"]) != voice_stats["entries"] or
            len(parsed_voices["cues"]) != voice_stats["cues"]):
        raise SystemExit("voice blob revalidation failed")

    pack_dir = out_path.parent
    scenes_name = "pt_br_scenes_us.bin" if region == "us" else "pt_br_scenes.bin"
    scenes_out = pack_dir / scenes_name
    font_out = pack_dir / "pt_br_font.bin"
    voices_out = pack_dir / "pt_br_voices.bin"
    for path, data in ((scenes_out, scenes_blob), (font_out, font_blob),
                       (voices_out, voices_blob)):
        temp = path.with_name(path.name + ".tmp")
        temp.write_bytes(data)
        os.replace(temp, path)

    print(f"PT-BR pack: {len(banks)} bancos, {len(ranges)} rangos PAA "
          f"({duplicate_extra} duplicados extra en {duplicate_groups} recursos)")
    print(f"escrito: {out_path} ({len(out):,} bytes)")
    print(f"verificado: {len(banks)}/{len(banks)} hashes 'after' y {len(ranges)} rangos")
    print(f"subtA-tulos: {scene_stats['scenes']} escenas, {scene_stats['cues']} cues, "
          f"{len(glyphs)} glifos ({scenes_out.name} {len(scenes_blob):,} bytes, "
          f"{font_out.name} {len(font_blob):,} bytes)")
    print(f"voces: {voice_stats['entries']} entradas, {voice_stats['cues']} cues, "
          f"{voice_stats['aliases']} alias ({voices_out.name} {len(voices_blob):,} bytes)")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, default=DEFAULT_SOURCE,
                        help="carpeta Bakugan_PTBR_RC2_Dev del paquete RC2")
    parser.add_argument("--game-dir", type=Path, default=DEFAULT_GAME,
                        help="carpeta USRDIR con D00.BIN y D00.ARC (PAL BLES00758 o NTSC-U BLUS30356)")
    parser.add_argument("--region", choices=("auto", "eu", "us"), default="auto",
                        help="región objetivo (auto detecta PAL vs NTSC-U por hash de D00.BIN)")
    parser.add_argument("--out", type=Path, default=None,
                        help="archivo de salida (por defecto pt_br_resources.bin o pt_br_resources_us.bin)")
    args = parser.parse_args()
    if args.out:
        out_path = args.out
    else:
        out_path = default_out()
        if args.region == "us":
            out_path = out_path.with_name("pt_br_resources_us.bin")
    build(args.source, args.game_dir, out_path, region=args.region)
    return 0


if __name__ == "__main__":
    sys.exit(main())
