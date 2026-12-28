"""Package the PT-BR translation 1.3 (PAL + NTSC-U) as a complete Mods-catalog ZIP.

The 1.3 package ships the locally generated full pack for PAL BLES00758 and
NTSC-U BLUS30356 (pt_br_resources.bin, pt_br_resources_us.bin, pt_br_font.bin,
pt_br_scenes.bin, pt_br_scenes_us.bin and pt_br_voices.bin), authorized by
placionda and Mauryln, so it works directly after installation from the Mods
catalog / launcher.  The ZIP still contains no game archive, executable, disc
image or saved game.
"""

from __future__ import annotations

import argparse
import hashlib
import importlib.util
import json
import shutil
import urllib.request
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "360-data" / "pt-br" / "Bakugan_PTBR_RC2_Dev"
GAME_DIR = ROOT / "game" / "PS3_GAME" / "USRDIR"
US_GAME_DIR = (ROOT / "360-data" / "USA" / "Bakugan - Battle Brawlers USA" /
               "PS3_GAME" / "USRDIR")
DIST = ROOT / "dist" / "mods"
DIAG = ROOT / "diagnostics" / "ptbr-1.3"
MOD_ID = "pt_br"
VERSION = "1.3"
TAG = "ptbr-1.3"
ARCHIVE_NAME = "bakugan-ptbr-1.3.zip"
PREFIX = "pt_br/"
AUTHOR_NAME = "placionda"
AUTHOR_URL = "https://www.youtube.com/@placionda"


def load_builder():
    path = ROOT / "tools" / "build_pt_br_pack.py"
    spec = importlib.util.spec_from_file_location("pt_br_builder_pkg", path)
    module = importlib.util.module_from_spec(spec)
    assert spec.loader is not None
    spec.loader.exec_module(module)
    return module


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
    url = ("https://raw.githubusercontent.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/"
           "main/catalog.json")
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
        "url": (f"https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/"
                f"releases/download/{TAG}/{ARCHIVE_NAME}"),
        "sha256": digest,
        "page": (f"https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/"
                 f"releases/tag/{TAG}"),
        "install_dir": MOD_ID,
        "zip_prefix": PREFIX,
        "size_mb": max(1, round(size_bytes / 1048576)),
        "size_bytes": size_bytes,
        "filename": ARCHIVE_NAME,
        "pal_only": False,
        "min_port_version": "1.5.3.3",
        "name_es": "Português (BR) — Traducción",
        "name_en": "Brazilian Portuguese Translation",
        "desc_es": (f"Traducción al portugués de Brasil por {AUTHOR_NAME} "
                    f"({AUTHOR_URL}): textos, 19 bancos de UI, 191 cartas, subtítulos "
                    "de 26 escenas con 355 cues y subtítulos dinámicos de voces con 908 cues. "
                    "Compatible con PAL (BLES00758) y NTSC-U (BLUS30356)."),
        "desc_en": (f"Brazilian Portuguese translation by {AUTHOR_NAME} "
                    f"({AUTHOR_URL}): text, 19 UI banks, 191 cards, subtitles for "
                    "26 scenes / 355 cues and dynamic voice subtitles with 908 cues. "
                    "Supports PAL (BLES00758) and NTSC-U (BLUS30356)."),
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, default=SOURCE)
    parser.add_argument("--game-dir", type=Path, default=GAME_DIR)
    parser.add_argument("--us-game-dir", type=Path, default=US_GAME_DIR)
    parser.add_argument("--out", type=Path, default=DIST)
    parser.add_argument("--diag", type=Path, default=DIAG)
    args = parser.parse_args()

    args.diag.mkdir(parents=True, exist_ok=True)
    work = args.diag / "work"
    work.mkdir(parents=True, exist_ok=True)
    builder = load_builder()
    builder.build(args.source, args.game_dir, work / "pt_br_resources.bin", region="eu")
    builder.build(args.source, args.us_game_dir, work / "pt_br_resources_us.bin", region="us")

    stage = args.diag / "stage" / "pt_br"
    if stage.exists():
        shutil.rmtree(stage)
    stage.mkdir(parents=True)

    pack_files = ("pt_br_resources.bin", "pt_br_resources_us.bin",
                  "pt_br_font.bin", "pt_br_scenes.bin", "pt_br_scenes_us.bin",
                  "pt_br_voices.bin")
    for name in pack_files:
        source_file = work / name
        if not source_file.is_file():
            raise ValueError(f"falta el archivo generado {source_file}")
        shutil.copyfile(source_file, stage / name)

    for source_name, target_name in (
        ("README.md", "RC2_README.md"),
        ("GLOSSARIO.md", "RC2_GLOSSARIO.md"),
        ("INTEGRATION.md", "RC2_INTEGRATION.md"),
    ):
        source_file = args.source / source_name
        if source_file.is_file():
            (stage / target_name).write_bytes(source_file.read_bytes())

    files_meta = {}
    for name in pack_files:
        data = (stage / name).read_bytes()
        files_meta[name] = {"size": len(data), "sha256": sha256_bytes(data)}

    mod_json = {
        "format": 1,
        "id": MOD_ID,
        "kind": MOD_ID,
        "version": VERSION,
        "name_es": "Português (BR) — Traducción",
        "name_en": "Brazilian Portuguese Translation",
        "desc_es": (f"Traducción al portugués de Brasil por {AUTHOR_NAME} ({AUTHOR_URL}): "
                    "textos, 19 bancos de UI, 191 cartas, subtítulos de escenas y voces dinámicas."),
        "desc_en": (f"Brazilian Portuguese translation by {AUTHOR_NAME} ({AUTHOR_URL}): "
                    "text, 19 UI banks, 191 cards, scene and dynamic voice subtitles."),
        "region": "BLES00758+BLUS30356",
        "language": "pt-br",
        "pal_only": False,
        "min_port_version": "1.5.3.3",
        "author": AUTHOR_NAME,
        "author_url": AUTHOR_URL,
        "attribution": (f"Traducción: {AUTHOR_NAME} ({AUTHOR_URL}) — "
                        "Bakugan Recomp PT-BR 1.0 RC2 Dev (Unified Beta 2 + captions "
                        "v0.25); ver RC2_README.md y CREDITS.md"),
        "distribution": "Complete 1.3 dual-region package authorized by placionda and Mauryln.",
        "files": files_meta,
        "notes": [
            "Fase 1: 211 bancos / 242 rangos PAA del D00.ARC (19 UI SEGS, 191 cartas, common_English.txb) para PAL BLES00758 y NTSC-U BLUS30356.",
            "Fase 2: 26 escenas, 355 cues de subtítulos y fuente B original (PAL y NTSC-U).",
            "Incluye pt_br_resources.bin, pt_br_resources_us.bin, pt_br_font.bin, pt_br_scenes.bin, pt_br_scenes_us.bin y pt_br_voices.bin.",
            "Fase 3: 803 entradas / 908 cues de subtítulos dinámicos de voces y 808 alias.",
        ],
    }
    (stage / "mod.json").write_text(
        json.dumps(mod_json, ensure_ascii=False, indent=2) + "\n",
        encoding="utf-8", newline="\n")

    readme = f"""# Português (BR) — Tradução para Bakugan: Battle Brawlers (PS3Recomp) v1.3

Tradução para português do Brasil por **{AUTHOR_NAME}** — canal oficial:
**{AUTHOR_URL}**

Baseada no mod **Bakugan_PTBR_RC2_Dev** (Unified Beta 2 + captions v0.25),
adaptada ao port nativo PS3Recomp (**PAL BLES00758** e **NTSC-U BLUS30356**, base inglesa).

## Conteúdo

- **Fase 1:** 211 recursos (19 bancos de UI SEGS, 191 cartas e `font/common_English.txb`),
  242 rangos PAA de `D00.ARC` (tabelas PAL e NTSC-U).
- **Fase 2:** subtítulos de 26 escenas / 355 cues con la fuente B original (`pt_br_scenes.bin` y `pt_br_scenes_us.bin`).
- **Fase 3:** subtítulos dinámicos de voces (`falas_ptbr.json` / `voice_policy.json`):
  803 entradas, 908 cues y 808 alias en `pt_br_voices.bin`.
- **Pack completo 1.3:** incluye `pt_br_resources.bin`, `pt_br_resources_us.bin`,
  `pt_br_font.bin`, `pt_br_scenes.bin`, `pt_br_scenes_us.bin` y `pt_br_voices.bin`
  para funcionar directamente tras instalar en PAL y NTSC-U.

## Instalación y uso

1. Instala el mod desde **Mods** del launcher (se extrae en
   `%LOCALAPPDATA%\\BakuganRecomp\\mods\\pt_br`) o descomprime este ZIP ahí mismo.
2. Selecciona **Português (BR)** en el launcher o pon `Language=pt-br` en `player.ini`.
3. Reinicia el juego. En `en`/`es`/`fr` no se activa nada.
4. Si usas la traza: `BAKUGAN_PT_BR_TRACE=1` muestra la carga de fuente, escena y
   `draw cue: missing=0`.

Compatible con dumps PAL BLES00758 y NTSC-U BLUS30356. No incluye voces en portugués:
se usa la pista de audio inglesa.

## Créditos y atribución

- Autoría de la traducción: **{AUTHOR_NAME}** — canal oficial de YouTube:
  **{AUTHOR_URL}**
- Contenido de traducción: paquete **Bakugan Recomp PT-BR 1.0 RC2 Dev**
  (`Bakugan_PTBR_RC2_Dev`, Unified Beta 2 + captions v0.25). Se conservan
  `RC2_README.md`, `RC2_GLOSSARIO.md` y `RC2_INTEGRATION.md` del paquete original.
- Integración y empaquetado para PS3Recomp: **Mauryln** y colaboradores del port.
- Distribución del paquete completo 1.3 autorizada por placionda y Mauryln.
- Bakugan: Battle Brawlers pertenece a sus respectivos titulares. Este mod no está
  afiliado ni patrocinado por ellos.
"""
    (stage / "README.md").write_text(readme, encoding="utf-8", newline="\n")

    credits = f"""ATRIBUCIÓN — Português (BR) v1.3 para Bakugan: Battle Brawlers (PS3Recomp)

Autoría de la traducción:
  {AUTHOR_NAME}
  Canal oficial de YouTube: {AUTHOR_URL}

Base de traducción:
  Bakugan Recomp PT-BR 1.0 RC2 Dev
  Unified Beta 2 + captions v0.25
  Target: PAL BLES00758 y NTSC-U BLUS30356, English text/voice baseline.
  El paquete original no incluía archivos de juego, ejecutables, grabaciones de voz,
  bitmap de fuente, rutas de usuario ni partidas guardadas. Esta distribución conserva
  la atribución y cuenta con autorización de placionda y Mauryln para el paquete
  completo 1.3.

Integración PS3Recomp:
  Aplicación en memoria de los deltas de datos sobre el dump PAL o NTSC-U del usuario,
  renderizado de subtítulos con la fuente B original y empaquetado para el catálogo
  de mods.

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
                   ensure_ascii=False, indent=2) + "\n", encoding="utf-8", newline="\n")
    (args.diag / "catalog.json").write_text(
        json.dumps(catalog, ensure_ascii=False, indent=2) + "\n",
        encoding="utf-8", newline="\n")

    with zipfile.ZipFile(archive) as zf:
        names = sorted(zf.namelist())
        bad = [n for n in names if not n.startswith(PREFIX) or n.startswith("/") or
               ".." in n.split("/")]
        if bad:
            raise ValueError(f"entradas ZIP inseguras: {bad}")
        if zf.testzip() is not None:
            raise ValueError("ZIP corrupto")
        for name in names:
            info = zf.getinfo(name)
            if not info.is_dir():
                print(f"  {name} ({info.file_size} bytes)")

    print(f"ZIP: {archive}")
    print(f"tamaño exacto: {archive.stat().st_size} bytes")
    print(f"sha256: {digest}")
    print(f"catálogo: {args.diag / 'catalog.json'} (base {origin})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
