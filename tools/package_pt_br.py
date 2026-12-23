"""Package the PT-BR translation as a redistributable Mods-catalog ZIP.

The ZIP shipped to the Mods repository contains only translation patches,
subtitle cues, metadata and attribution.  It does not include full game
resources, extracted font bitmaps or the locally generated pt_br_resources.bin.
The runtime reconstructs each patched resource in memory from the player's own
PAL BLES00758 dump.
"""

from __future__ import annotations

import argparse
import hashlib
import importlib.util
import json
import os
import shutil
import struct
import urllib.request
import zipfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "360-data" / "pt-br" / "Bakugan_PTBR_RC2_Dev"
GAME_DIR = ROOT / "game" / "PS3_GAME" / "USRDIR"
DIST = ROOT / "dist" / "mods"
DIAG = ROOT / "diagnostics" / "ptbr-1.0"
MOD_ID = "pt_br"
VERSION = "1.0"
TAG = "ptbr-1.0"
ARCHIVE_NAME = "bakugan-ptbr-1.0.zip"
PREFIX = "pt_br/"
MOD_MAGIC = b"PTBRMD1\0"
RES_MAGIC = b"PTBRPK1\0"


def load_builder():
    path = ROOT / "tools" / "build_pt_br_pack.py"
    spec = importlib.util.spec_from_file_location("pt_br_builder_pkg", path)
    module = importlib.util.module_from_spec(spec)
    assert spec.loader is not None
    spec.loader.exec_module(module)
    return module


def raw_deflate(data: bytes, level: int = 9) -> bytes:
    comp = zlib.compressobj(level, zlib.DEFLATED, -15)
    return comp.compress(data) + comp.flush()


def raw_inflate(data: bytes) -> bytes:
    return zlib.decompress(data, -15)


def parse_resource_pack(path: Path):
    data = path.read_bytes()
    magic, version, bank_count, range_count = struct.unpack_from("<8sIII", data, 0)
    if magic != RES_MAGIC or version != 1:
        raise ValueError("pack local de recursos inválido")
    pos = 20
    banks = []
    for _ in range(bank_count):
        data_off, comp_size, raw_size = struct.unpack_from("<QII", data, pos)
        pos += 16
        banks.append((data_off, comp_size, raw_size))
    ranges = []
    for _ in range(range_count):
        ranges.append(struct.unpack_from("<III", data, pos))
        pos += 12
    blobs = []
    for data_off, comp_size, raw_size in banks:
        raw = raw_inflate(data[data_off:data_off + comp_size])
        if len(raw) != raw_size:
            raise ValueError("banco local con tamaño inconsistente")
        blobs.append(raw)
    return blobs, ranges


def parse_segs(blob: bytes):
    magic, version, count, total, packed_len = struct.unpack_from(">4sHHII", blob, 0)
    if magic != b"segs" or version != 5 or packed_len != len(blob):
        raise ValueError("SEGS original inesperado")
    if count == 0 or count > 4096:
        raise ValueError("número de segmentos SEGS inesperado")
    chunks = []
    for i in range(count):
        comp_word, raw_word, off = struct.unpack_from(">HHI", blob, 16 + i * 8)
        comp_size = comp_word or 65536
        raw_size = raw_word or 65536
        start = off & ~1
        if start + comp_size > len(blob):
            raise ValueError("segmento SEGS fuera de rango")
        chunks.append((bool(off & 1), raw_size, blob[start:start + comp_size]))
    if sum(raw_size for _, raw_size, _ in chunks) != total:
        raise ValueError("total SEGS inconsistente")
    return chunks


def reconstruct_segs(original: bytes, payload: bytes) -> bytes:
    chunks = parse_segs(original)
    if len(payload) < 4:
        raise ValueError("payload SEGS sin cabecera")
    count = struct.unpack_from("<I", payload, 0)[0]
    pos = 4
    replacements = {}
    for _ in range(count):
        if pos + 16 > len(payload):
            raise ValueError("payload SEGS truncado")
        index, flag, raw_size, data_size = struct.unpack_from("<IIII", payload, pos)
        pos += 16
        if index >= len(chunks) or index in replacements or flag > 1 or not data_size:
            raise ValueError("registro SEGS inválido")
        if raw_size != chunks[index][1] or pos + data_size > len(payload):
            raise ValueError("tamaño de segmento SEGS inconsistente")
        replacements[index] = (bool(flag), raw_size, payload[pos:pos + data_size])
        pos += data_size
    out = bytearray(len(original))
    out[:16] = original[:16]
    cursor = (16 + 8 * len(chunks) + 15) // 16 * 16
    for i, (flag, raw_size, data) in enumerate(chunks):
        if i in replacements:
            flag, raw_size, data = replacements[i]
        if cursor + len(data) > len(out):
            raise ValueError("SEGS reconstruido excede el original")
        out[cursor:cursor + len(data)] = data
        struct.pack_into(">HHI", out, 16 + i * 8, len(data) % 65536,
                         raw_size % 65536, cursor | int(flag))
        cursor = (cursor + len(data) + 15) // 16 * 16
        if cursor > len(out):
            raise ValueError("padding SEGS fuera de rango")
    return bytes(out)


def build_mod_pack(source: Path, game_dir: Path, work: Path) -> dict:
    builder = load_builder()
    work.mkdir(parents=True, exist_ok=True)
    local_pack = work / "pt_br_resources.bin"
    builder.build(source, game_dir, local_pack)
    final_blobs, ranges = parse_resource_pack(local_pack)
    bank_off = {}
    for arc_off, size, bank_index in ranges:
        bank_off.setdefault(bank_index, (arc_off, size))
    arc_path = game_dir / "D00.ARC"
    arc = arc_path.open("rb")
    bank_records = []
    payloads = []
    stats = {"xor": 0, "segs": 0, "changed_chunks": 0}
    try:
        for index, final_blob in enumerate(final_blobs):
            if index not in bank_off:
                raise ValueError(f"banco {index} sin rango PAA")
            source_off, source_size = bank_off[index]
            if source_size != len(final_blob):
                raise ValueError(f"banco {index}: tamaño final distinto")
            arc.seek(source_off)
            original = arc.read(source_size)
            if len(original) != source_size:
                raise ValueError(f"D00.ARC truncado en banco {index}")
            if original.startswith(b"segs") and final_blob.startswith(b"segs"):
                old_chunks = parse_segs(original)
                new_chunks = parse_segs(final_blob)
                if len(old_chunks) != len(new_chunks):
                    raise ValueError(f"banco {index}: cambia el número de segmentos")
                records = []
                for chunk_index, (old, new) in enumerate(zip(old_chunks, new_chunks)):
                    if old[1] != new[1]:
                        raise ValueError(f"banco {index}: cambia el tamaño raw de un segmento")
                    if old != new:
                        flag, raw_size, data = new
                        records.append(struct.pack("<IIII", chunk_index, int(flag),
                                                   raw_size, len(data)) + data)
                payload = struct.pack("<I", len(records)) + b"".join(records)
                if reconstruct_segs(original, payload) != final_blob:
                    raise ValueError(f"banco {index}: la reconstrucción SEGS no coincide")
                mode = 2
                stats["segs"] += 1
                stats["changed_chunks"] += len(records)
            else:
                if len(original) != len(final_blob):
                    raise ValueError(f"banco {index}: delta de tamaño distinto")
                delta = bytes(a ^ b for a, b in zip(original, final_blob))
                payload = raw_deflate(delta)
                if raw_inflate(payload) != delta:
                    raise ValueError(f"banco {index}: delta no verificable")
                mode = 1
                stats["xor"] += 1
            bank_records.append((len(payload), len(final_blob), mode, source_off, source_size))
            payloads.append(payload)
    finally:
        arc.close()

    header_size = 20 + len(bank_records) * 32 + len(ranges) * 12
    offsets = []
    cursor = header_size
    for (payload_len, _, _, _, _), payload in zip(bank_records, payloads):
        offsets.append(cursor)
        cursor += payload_len
    out = bytearray()
    out += struct.pack("<8sIII", MOD_MAGIC, 1, len(bank_records), len(ranges))
    for (payload_len, raw_size, mode, source_off, source_size), data_off in zip(bank_records, offsets):
        out += struct.pack("<QIIIIII", data_off, payload_len, raw_size, mode,
                           source_off, source_size, 0)
    for arc_off, size, bank_index in ranges:
        out += struct.pack("<III", arc_off, size, bank_index)
    for payload in payloads:
        out += payload
    mod_path = work / "pt_br_mod.bin"
    mod_path.write_bytes(bytes(out))

    # Independently read the generated delta pack back and rebuild every bank.
    pack_data = mod_path.read_bytes()
    magic, version, bank_count, range_count = struct.unpack_from("<8sIII", pack_data, 0)
    if magic != MOD_MAGIC or version != 1 or bank_count != len(final_blobs) or range_count != len(ranges):
        raise ValueError("cabecera del pack delta inconsistente")
    pos = 20
    check_banks = []
    for _ in range(bank_count):
        check_banks.append(struct.unpack_from("<QIIIIII", pack_data, pos))
        pos += 32
    ranges_read = []
    for _ in range(range_count):
        ranges_read.append(struct.unpack_from("<III", pack_data, pos))
        pos += 12
    if ranges_read != ranges:
        raise ValueError("tabla de rangos del pack delta inconsistente")
    arc = arc_path.open("rb")
    try:
        for index, (data_off, payload_len, raw_size, mode, source_off, source_size, _) in enumerate(check_banks):
            original = None
            if source_size:
                arc.seek(source_off)
                original = arc.read(source_size)
                if len(original) != source_size:
                    raise ValueError("D00.ARC truncado al verificar el pack delta")
            payload = pack_data[data_off:data_off + payload_len]
            if mode == 1:
                delta = raw_inflate(payload)
                if len(delta) != raw_size or original is None:
                    raise ValueError("delta reconstruido inválido")
                rebuilt = bytes(a ^ b for a, b in zip(original, delta))
            else:
                if original is None:
                    raise ValueError("falta original para SEGS")
                rebuilt = reconstruct_segs(original, payload)
            if rebuilt != final_blobs[index]:
                raise ValueError(f"banco {index}: el pack delta no reproduce el recurso final")
    finally:
        arc.close()

    scenes = work / "pt_br_scenes.bin"
    if not scenes.is_file():
        raise ValueError("el constructor no generó pt_br_scenes.bin")
    return {"mod_path": mod_path, "scenes_path": scenes, "stats": stats,
            "banks": len(final_blobs), "ranges": len(ranges),
            "pack_bytes": len(pack_data)}


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def write_zip(stage: Path, archive: Path) -> None:
    files = sorted(p for p in stage.rglob("*") if p.is_file())
    archive.parent.mkdir(parents=True, exist_ok=True)
    temp = archive.with_suffix(archive.suffix + ".tmp")
    with zipfile.ZipFile(temp, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as zf:
        for path in files:
            rel = path.relative_to(stage).as_posix()
            if rel.startswith("/") or ".." in rel.split("/"):
                raise ValueError(f"ruta insegura en el ZIP: {rel}")
            info = zipfile.ZipInfo(PREFIX + rel, date_time=(2026, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = 0o644 << 16
            zf.writestr(info, path.read_bytes(), compress_type=zipfile.ZIP_DEFLATED)
    temp.replace(archive)


def fetch_catalog() -> tuple[dict, str]:
    url = "https://raw.githubusercontent.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/main/catalog.json"
    try:
        raw = urllib.request.urlopen(url, timeout=20).read()
        return json.loads(raw.decode("utf-8")), "live"
    except Exception as exc:
        local = ROOT / "tools" / "mods_catalog.json"
        print(f"aviso: catálogo remoto no disponible ({exc}); usando {local}")
        return json.loads(local.read_text(encoding="utf-8")), "local"


def make_catalog_entry(archive: Path, digest: str) -> dict:
    size_bytes = archive.stat().st_size
    return {
        "id": MOD_ID,
        "kind": MOD_ID,
        "version": VERSION,
        "tag": TAG,
        "url": f"https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/releases/download/{TAG}/{ARCHIVE_NAME}",
        "sha256": digest,
        "page": f"https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/releases/tag/{TAG}",
        "install_dir": MOD_ID,
        "zip_prefix": PREFIX,
        "size_mb": max(1, round(size_bytes / 1048576)),
        "size_bytes": size_bytes,
        "filename": ARCHIVE_NAME,
        "pal_only": True,
        "min_port_version": "1.5.3.1",
        "name_es": "Português (BR) — Traducción",
        "name_en": "Brazilian Portuguese Translation",
        "desc_es": "Traducción al portugués de Brasil por placionda (https://www.youtube.com/@placionda): textos, 19 bancos de UI, 191 cartas y subtítulos de 26 escenas con 355 cues. No incluye archivos del juego; requiere tu propio dump PAL BLES00758.",
        "desc_en": "Brazilian Portuguese translation by placionda (https://www.youtube.com/@placionda): text, 19 UI banks, 191 cards and subtitles for 26 scenes / 355 cues. Does not include game files; requires your own PAL BLES00758 dump.",
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, default=SOURCE)
    parser.add_argument("--game-dir", type=Path, default=GAME_DIR)
    parser.add_argument("--out", type=Path, default=DIST)
    parser.add_argument("--diag", type=Path, default=DIAG)
    args = parser.parse_args()

    args.diag.mkdir(parents=True, exist_ok=True)
    pack_info = build_mod_pack(args.source, args.game_dir, args.diag / "work")
    stage = args.diag / "stage" / "pt_br"
    if stage.exists():
        shutil.rmtree(stage)
    stage.mkdir(parents=True)

    mod_bytes = pack_info["mod_path"].read_bytes()
    scenes_bytes = pack_info["scenes_path"].read_bytes()
    (stage / "pt_br_mod.bin").write_bytes(mod_bytes)
    (stage / "pt_br_scenes.bin").write_bytes(scenes_bytes)

    rc2_readme = args.source / "README.md"
    rc2_glossario = args.source / "GLOSSARIO.md"
    rc2_integration = args.source / "INTEGRATION.md"
    if rc2_readme.is_file():
        (stage / "RC2_README.md").write_bytes(rc2_readme.read_bytes())
    if rc2_glossario.is_file():
        (stage / "RC2_GLOSSARIO.md").write_bytes(rc2_glossario.read_bytes())
    if rc2_integration.is_file():
        (stage / "RC2_INTEGRATION.md").write_bytes(rc2_integration.read_bytes())

    files_meta = {}
    for name in ("pt_br_mod.bin", "pt_br_scenes.bin"):
        data = (stage / name).read_bytes()
        files_meta[name] = {"size": len(data), "sha256": sha256_bytes(data)}

    mod_json = {
        "format": 1,
        "id": MOD_ID,
        "kind": MOD_ID,
        "version": VERSION,
        "name_es": "Português (BR) — Traducción",
        "name_en": "Brazilian Portuguese Translation",
        "desc_es": "Traducción al portugués de Brasil por placionda (https://www.youtube.com/@placionda): textos, 19 bancos de UI, 191 cartas y subtítulos de escenas. No contiene archivos originales del juego.",
        "desc_en": "Brazilian Portuguese translation by placionda (https://www.youtube.com/@placionda): text, 19 UI banks, 191 cards and scene subtitles. Contains no original game files.",
        "region": "BLES00758",
        "language": "pt-br",
        "pal_only": True,
        "min_port_version": "1.5.3.1",
        "author": "placionda",
        "author_url": "https://www.youtube.com/@placionda",
        "attribution": "Traducción: placionda (https://www.youtube.com/@placionda) — Bakugan Recomp PT-BR 1.0 RC2 Dev (Unified Beta 2 + captions v0.25); ver RC2_README.md y CREDITS.md",
        "files": files_meta,
        "notes": [
            "Fase 1: 211 bancos / 242 rangos PAA del D00.ARC (19 UI SEGS, 191 cartas, common_English.txb).",
            "Fase 2: 26 escenas, 355 cues de subtítulos y fuente B extraída en runtime del dump del usuario.",
            "Fase 3 (subtítulos de voces) pendiente.",
        ],
    }
    (stage / "mod.json").write_text(
        json.dumps(mod_json, ensure_ascii=False, indent=2) + "\n", encoding="utf-8", newline="\n")

    readme = """# Português (BR) — Tradução para Bakugan: Battle Brawlers (PS3Recomp)

Tradução para português do Brasil por **placionda** — canal oficial:
**https://www.youtube.com/@placionda**

Baseada no mod **Bakugan_PTBR_RC2_Dev** (Unified Beta 2 + captions v0.25),
adaptada ao port nativo PS3Recomp (PAL BLES00758, base inglesa).

## Conteúdo

- **Fase 1:** 211 recursos (19 bancos de UI SEGS, 191 cartas e `font/common_English.txb`),
  242 rangos PAA de `D00.ARC`.
- **Fase 2:** subtítulos de 26 escenas / 355 cues con la fuente B original.
- **Fase 3:** los subtítulos de voces (`falas_ptbr.json` / `voice_policy.json`) quedan
  para una versión posterior.

El ZIP **no contiene** `pt_br_resources.bin`, imágenes, texturas completas ni la fuente B
extraída: solo incluye deltas/parches de traducción (`pt_br_mod.bin`), las tablas de
subtítulos (`pt_br_scenes.bin`), metadatos y documentación. El runtime reconstruye los
recursos en memoria a partir de tu propio dump legal BLES00758 y extrae la fuente B de
`font/font.bin` en tu equipo.

## Instalación y uso

1. Instala el mod desde **Mods** del launcher (se extrae en
   `%LOCALAPPDATA%\\BakuganRecomp\\mods\\pt_br`) o descomprime este ZIP ahí mismo.
2. Selecciona **Português (BR)** en el launcher o pon `Language=pt-br` en `player.ini`.
3. Reinicia el juego. En `en`/`es` no se activa nada.
4. Si usas la traza: `BAKUGAN_PT_BR_TRACE=1` muestra la carga de fuente, escena y
   `draw cue: missing=0`.

Requiere una versión del port con soporte de pack delta PT-BR (`pt_br_mod.bin`) y una
copia PAL BLES00758. No incluye voces en portugués: se usa la pista de audio inglesa.

## Créditos y atribución

- Autoría de la traducción: **placionda** — canal oficial de YouTube:
  **https://www.youtube.com/@placionda**
- Contenido de traducción: paquete **Bakugan Recomp PT-BR 1.0 RC2 Dev**
  (`Bakugan_PTBR_RC2_Dev`, Unified Beta 2 + captions v0.25). Se conservan
  `RC2_README.md`, `RC2_GLOSSARIO.md` y `RC2_INTEGRATION.md` del paquete original.
- Integración y empaquetado para PS3Recomp: **Mauryln** y colaboradores del port.
- Bakugan: Battle Brawlers pertenece a sus respectivos titulares. Este mod no está
  afiliado ni patrocinado por ellos. La distribución del contenido RC2 requiere
  mantener la atribución acordada con sus autores.
"""
    (stage / "README.md").write_text(readme, encoding="utf-8", newline="\n")
    credits = """ATRIBUCIÓN — Português (BR) para Bakugan: Battle Brawlers (PS3Recomp)

Autoría de la traducción:
  placionda
  Canal oficial de YouTube: https://www.youtube.com/@placionda

Base de traducción:
  Bakugan Recomp PT-BR 1.0 RC2 Dev
  Unified Beta 2 + captions v0.25
  Target: European BLES00758, English text/voice baseline.
  El paquete original no incluía archivos de juego, ejecutables, grabaciones de voz,
  bitmap de fuente, rutas de usuario ni partidas guardadas. Esta distribución conserva
  la atribución y no afirma permiso de publicación en nombre de sus contribuyentes.

Integración PS3Recomp:
  Aplicación en memoria de los deltas de datos sobre el dump PAL del usuario,
  renderizado de subtítulos con la fuente B extraída en tiempo de ejecución del
  propio dump y empaquetado para el catálogo de mods.

Todos los derechos de Bakugan: Battle Brawlers pertenecen a sus titulares.
"""
    (stage / "CREDITS.md").write_text(credits, encoding="utf-8", newline="\n")

    archive = args.out / ARCHIVE_NAME
    write_zip(stage, archive)
    digest = sha256_bytes(archive.read_bytes())
    checksum = args.out / (ARCHIVE_NAME + ".sha256")
    checksum.write_text(f"{digest}  {ARCHIVE_NAME}\n", encoding="ascii")

    catalog, origin = fetch_catalog()
    catalog["mods"] = [m for m in catalog.get("mods", []) if m.get("id") != MOD_ID]
    entry = make_catalog_entry(archive, digest)
    catalog["mods"].append(entry)
    (args.diag / "catalog.base.json").write_text(
        json.dumps({"format": 1, "mods": [m for m in catalog["mods"] if m.get("id") != MOD_ID]},
                   ensure_ascii=False, indent=4) + "\n", encoding="utf-8", newline="\n")
    (args.diag / "catalog.json").write_text(
        json.dumps(catalog, ensure_ascii=False, indent=4) + "\n", encoding="utf-8", newline="\n")

    with zipfile.ZipFile(archive) as zf:
        names = sorted(zf.namelist())
        bad = [n for n in names if not n.startswith(PREFIX) or n.startswith("/") or ".." in n.split("/")]
        if bad:
            raise ValueError(f"entradas ZIP inseguras: {bad}")
        for name in names:
            info = zf.getinfo(name)
            if info.is_dir():
                continue
            print(f"  {name} ({info.file_size} bytes)")

    # Private test package for the creator: includes the locally generated
    # full pack (pt_br_resources.bin + pt_br_font.bin + pt_br_scenes.bin).
    # Never upload this one as the public catalog asset.
    creator_stage = args.diag / "stage_creator" / "pt_br"
    if creator_stage.exists():
        shutil.rmtree(creator_stage)
    shutil.copytree(stage, creator_stage)
    (creator_stage / "pt_br_mod.bin").unlink(missing_ok=True)
    work = args.diag / "work"
    for extra in ("pt_br_resources.bin", "pt_br_font.bin"):
        source_file = work / extra
        if not source_file.is_file():
            raise ValueError(f"falta el archivo de prueba {source_file}")
        shutil.copyfile(source_file, creator_stage / extra)
    (creator_stage / "TEST_PRIVATE.txt").write_text(
        "Paquete de prueba privado para placionda (https://www.youtube.com/@placionda).\n"
        "Incluye pt_br_resources.bin y pt_br_font.bin generados localmente para verificar\n"
        "el mod completo. No distribuir este ZIP como asset público del catálogo.\n"
        "El ZIP público limpio es bakugan-ptbr-1.0.zip (pt_br_mod.bin + pt_br_scenes.bin).\n",
        encoding="utf-8", newline="\n")
    creator_archive = args.diag / "bakugan-ptbr-1.0-creator-test.zip"
    write_zip(creator_stage, creator_archive)
    creator_digest = sha256_bytes(creator_archive.read_bytes())
    (args.diag / "bakugan-ptbr-1.0-creator-test.zip.sha256").write_text(
        f"{creator_digest}  {creator_archive.name}\n", encoding="ascii")

    print(f"ZIP: {archive}")
    print(f"tamaño exacto: {archive.stat().st_size} bytes")
    print(f"sha256: {digest}")
    print(f"catálogo: {args.diag / 'catalog.json'} (base {origin})")
    print(f"delta pack: {pack_info['banks']} bancos, {pack_info['ranges']} rangos, "
          f"{pack_info['stats']}, {pack_info['pack_bytes']} bytes")
    print(f"prueba privada creador: {creator_archive} "
          f"({creator_archive.stat().st_size} bytes, sha256 {creator_digest})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
