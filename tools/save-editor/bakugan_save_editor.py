#!/usr/bin/env python3
"""Bakugan: Battle Brawlers save editor (PS3 PLAYER.BIN).

Tested against saves written by the Bakugan PS3 recomp (BLES00758 / BLUS30356).

Layout (big-endian, magic "BKN\\0"):
  0x00C4  utf-16-be  profile name (read only)
  0x27DC  188 bytes  card collection: 0/1 per card (6 groups, 36/32/31/25/28/36)
  0x2AAC  u32        total accumulated BP
  0x2AB0  u32        current BP
  0x2FF   20 bytes x 471 slots  Bakugan inventory:
            +0  species id (u8)
            +4  attribute (u8, 0=Pyrus 1=Aquos 2=Subterra 3=Haos 4=Darkus 5=Ventus)
            +5  G-power (u16 BE)
            +8  5 stats (u8 each, 10..50)
            +13 level/flag (u8)

The body has no checksum: saves with identical bodies differ only in the header
stamp (0x07/0x14), so editing does not invalidate the save. Always keep the
automatic backup.

Usage:
  python bakugan_save_editor.py                 # GUI
  python bakugan_save_editor.py --print
  python bakugan_save_editor.py --set 9999999
  python bakugan_save_editor.py --unlock-bakugan --unlock-cards
  python bakugan_save_editor.py --max-stats
  python bakugan_save_editor.py --selftest
"""
from __future__ import annotations

import argparse
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import time
from pathlib import Path

MAGIC = b"BKN\x00"
NAME_OFFSET = 0xC4
TOTAL_OFFSET = 0x2AAC
BP_OFFSET = 0x2AB0
BKN_BASE = 0x2FF
BKN_STRIDE = 0x14
BKN_SLOTS = 471
CARD_OFFSET = 0x27DC
CARD_COUNT = 188
MIN_SIZE = 0x2AB8
MAX_BP = 99_999_999
MIN_STAT = 10
MAX_STAT = 50
GAME_EXES = ("bakuganrecomp.exe", "bakuganlauncher.exe")

ATTRS = ("Pyrus", "Aquos", "Subterra", "Haos", "Darkus", "Ventus")

# Species sold by the store (store table, 38 slots). The mod enables all six
# attributes for these, plus Naga (Darkus). 62/63 are story species with all
# six attributes in the vanilla table.
STORE_SPECIES = (
    0, 1, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 25, 26, 27, 28, 29, 30,
    39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 52, 56, 58, 60, 61,
    64, 65,
)

# BakuganParam table from EBOOT.elf (VA 0x5FAC70, 24 bytes/species):
#   (G-power, stat1..stat5, avail[6])
PARAMS = {
    0: (340, 20, 20, 40, 10, 40, 1, 0, 0, 0, 0, 0),
    1: (450, 40, 30, 50, 10, 40, 1, 0, 0, 0, 0, 0),
    2: (0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0),
    3: (0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0),
    4: (340, 10, 40, 40, 10, 30, 0, 0, 0, 1, 0, 0),
    5: (450, 40, 40, 50, 10, 30, 0, 0, 0, 1, 0, 0),
    6: (400, 40, 20, 30, 30, 20, 0, 1, 0, 0, 0, 0),
    7: (400, 40, 20, 30, 30, 40, 0, 1, 0, 0, 0, 0),
    8: (400, 40, 20, 30, 30, 40, 0, 1, 0, 0, 0, 0),
    9: (380, 40, 40, 40, 10, 10, 0, 0, 1, 0, 0, 0),
    10: (450, 50, 50, 40, 10, 10, 0, 0, 1, 0, 0, 0),
    11: (360, 20, 20, 20, 40, 40, 0, 0, 0, 0, 0, 1),
    12: (450, 20, 40, 20, 40, 50, 0, 0, 0, 0, 0, 1),
    13: (400, 40, 40, 20, 30, 10, 0, 0, 0, 0, 1, 0),
    14: (450, 50, 30, 30, 50, 10, 0, 0, 0, 0, 1, 0),
    15: (0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0),
    16: (0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0),
    17: (0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0),
    18: (0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0),
    19: (0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0),
    20: (0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0),
    21: (0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0),
    22: (0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0),
    23: (0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0),
    24: (0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0),
    25: (290, 10, 40, 20, 50, 30, 0, 1, 1, 1, 1, 1),
    26: (370, 40, 30, 40, 20, 10, 0, 0, 1, 0, 0, 0),
    27: (370, 30, 20, 20, 40, 20, 0, 1, 0, 0, 0, 0),
    28: (370, 30, 40, 30, 30, 20, 1, 0, 0, 0, 0, 0),
    29: (370, 30, 20, 30, 30, 30, 0, 0, 0, 1, 0, 0),
    30: (370, 20, 20, 20, 40, 40, 0, 0, 0, 0, 0, 1),
    31: (0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0),
    32: (0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0),
    33: (0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0),
    34: (0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0),
    35: (0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0),
    36: (0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0),
    37: (0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0),
    38: (0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0),
    39: (170, 10, 40, 20, 40, 20, 1, 1, 1, 1, 1, 1),
    40: (200, 40, 20, 30, 20, 20, 1, 1, 1, 1, 1, 1),
    41: (180, 20, 40, 20, 30, 10, 1, 1, 1, 1, 1, 1),
    42: (150, 20, 30, 30, 20, 40, 1, 1, 1, 1, 1, 1),
    43: (260, 50, 10, 20, 30, 40, 1, 1, 1, 1, 1, 1),
    44: (210, 20, 40, 30, 20, 20, 1, 1, 1, 1, 1, 1),
    45: (230, 20, 20, 40, 20, 30, 1, 1, 1, 1, 1, 1),
    46: (320, 10, 30, 40, 50, 20, 1, 1, 1, 1, 1, 1),
    47: (240, 10, 50, 40, 20, 10, 1, 1, 1, 1, 1, 1),
    48: (270, 40, 30, 30, 30, 20, 1, 1, 1, 1, 1, 1),
    49: (280, 30, 30, 40, 20, 30, 1, 1, 1, 1, 1, 1),
    50: (270, 40, 40, 20, 40, 20, 1, 1, 1, 1, 1, 0),
    51: (0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0),
    52: (250, 20, 40, 10, 30, 40, 1, 1, 1, 0, 1, 1),
    53: (0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0),
    54: (0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0),
    55: (0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0),
    56: (230, 40, 30, 30, 10, 30, 0, 0, 1, 1, 0, 1),
    57: (0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0),
    58: (250, 10, 20, 20, 40, 40, 1, 0, 0, 1, 0, 1),
    59: (0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0),
    60: (250, 40, 20, 40, 20, 20, 1, 1, 0, 0, 1, 0),
    61: (300, 20, 20, 20, 40, 50, 1, 0, 0, 1, 0, 1),
    62: (340, 30, 20, 20, 30, 30, 1, 1, 1, 1, 1, 1),
    63: (470, 40, 30, 30, 30, 30, 1, 1, 1, 1, 1, 1),
    64: (340, 20, 50, 50, 10, 20, 0, 0, 0, 0, 1, 0),
    65: (470, 30, 50, 50, 20, 30, 0, 0, 0, 0, 1, 0),
    # Naga (mod, BakuganParam VA 0x5FB2A0), Darkus only.
    66: (470, 40, 40, 40, 30, 40, 0, 0, 0, 0, 1, 0),
}


def _target_combos() -> frozenset[tuple[int, int]]:
    combos = {(sp, attr) for sp in STORE_SPECIES for attr in range(6)}
    combos |= {(62, attr) for attr in range(6)}
    combos |= {(63, attr) for attr in range(6)}
    combos.add((66, 4))
    return frozenset(combos)


TARGET_COMBOS = _target_combos()
TARGET_SPECIES = tuple(sorted({sp for sp, _ in TARGET_COMBOS}))


class SaveError(Exception):
    pass


# --------------------------------------------------------------------------- data
def default_candidates() -> list[Path]:
    candidates: list[Path] = []
    local = os.environ.get("LOCALAPPDATA")
    if local:
        base = Path(local) / "BakuganRecomp" / "dev_hdd0" / "home" / "00000001" / "savedata"
        candidates.extend(sorted(base.glob("*/PLAYER.BIN")))
    repo_root = Path(__file__).resolve().parents[2]
    gamedata = repo_root / "gamedata" / "dev_hdd0" / "home" / "00000001" / "savedata"
    candidates.extend(sorted(gamedata.glob("*/PLAYER.BIN")))
    candidates.sort(key=lambda p: (0 if "BLES" in p.parent.name else 1, str(p)))
    return candidates


def detect_save() -> Path | None:
    for candidate in default_candidates():
        if candidate.is_file():
            return candidate
    return None


def read_bytes(path: Path) -> bytes:
    try:
        data = path.read_bytes()
    except OSError as exc:
        raise SaveError(f"No se pudo leer {path}:\n{exc}") from exc
    if len(data) < MIN_SIZE:
        raise SaveError(f"Archivo demasiado pequeno ({len(data)} bytes): {path}")
    if data[:4] != MAGIC:
        raise SaveError(f"Firma BKN no encontrada en {path}\n¿Es un PLAYER.BIN de Bakugan?")
    return data


def u32(data: bytes, offset: int) -> int:
    return struct.unpack_from(">I", data, offset)[0]


def profile_name(data: bytes) -> str:
    chunk = data[NAME_OFFSET:NAME_OFFSET + 64]
    end = 0
    while end + 1 < len(chunk) and chunk[end:end + 2] != b"\x00\x00":
        end += 2
    try:
        return chunk[:end].decode("utf-16-be").strip() or "(sin nombre)"
    except UnicodeDecodeError:
        return "(sin nombre)"


def game_running() -> bool:
    flags = getattr(subprocess, "CREATE_NO_WINDOW", 0)
    for exe in GAME_EXES:
        try:
            out = subprocess.run(
                ["tasklist", "/FI", f"IMAGENAME eq {exe}", "/NH"],
                capture_output=True, text=True, timeout=8,
                creationflags=flags,
            ).stdout.lower()
        except (OSError, subprocess.SubprocessError):
            return False
        if exe in out:
            return True
    return False


def backup(path: Path) -> Path:
    stamp = time.strftime("%Y%m%d-%H%M%S")
    target = path.with_name(f"{path.name}.bak-{stamp}")
    n = 1
    while target.exists():
        target = path.with_name(f"{path.name}.bak-{stamp}-{n}")
        n += 1
    shutil.copy2(path, target)
    return target


def write_save(path: Path, data: bytes) -> Path:
    original = read_bytes(path)
    if len(data) != len(original):
        raise SaveError("El tamano del save cambiaria; abortado por seguridad.")
    if data[:4] != MAGIC:
        raise SaveError("La firma BKN se perdio; abortado.")
    backup_path = backup(path)
    with open(path, "r+b") as fh:
        fh.seek(0)
        fh.write(data)
        fh.flush()
        os.fsync(fh.fileno())
    check = read_bytes(path)
    if check != data:
        raise SaveError(f"Verificacion fallida tras escribir. Respaldo: {backup_path}")
    return backup_path


# ---------------------------------------------------------------------- Bakugan
def bakugan_records(data: bytes) -> list[dict]:
    out: list[dict] = []
    for slot in range(BKN_SLOTS):
        off = BKN_BASE + slot * BKN_STRIDE
        rec = data[off:off + BKN_STRIDE]
        if not any(rec):
            continue
        out.append({
            "slot": slot,
            "sp": rec[0],
            "attr": rec[4],
            "g": struct.unpack_from(">H", rec, 5)[0],
            "stats": tuple(rec[8:13]),
            "level": rec[13],
        })
    return out


def owned_combos(data: bytes) -> set[tuple[int, int]]:
    return {(rec["sp"], rec["attr"]) for rec in bakugan_records(data)}


def missing_combos(data: bytes) -> list[tuple[int, int]]:
    # Non-zero species first: species 0 is Dragonoid/partner-adjacent and is a
    # poor first test target if the game handles it specially.
    return sorted(TARGET_COMBOS - owned_combos(data),
                  key=lambda combo: (combo[0] == 0, combo[0], combo[1]))


def free_slots(data: bytes) -> list[int]:
    free = []
    for slot in range(BKN_SLOTS):
        off = BKN_BASE + slot * BKN_STRIDE
        if not any(data[off:off + BKN_STRIDE]):
            free.append(slot)
    return free


def add_bakugan(data: bytearray, combos: list[tuple[int, int]]) -> int:
    free = free_slots(data)
    if len(combos) > len(free):
        raise SaveError(f"No hay slots libres suficientes ({len(free)} libres, {len(combos)} necesarios).")
    for slot, (sp, attr) in zip(free, combos):
        params = PARAMS[sp]
        rec = bytearray(BKN_STRIDE)
        rec[0] = sp
        rec[4] = attr
        struct.pack_into(">H", rec, 5, params[0])
        rec[8:13] = bytes(params[1:6])
        rec[13] = 1
        off = BKN_BASE + slot * BKN_STRIDE
        data[off:off + BKN_STRIDE] = rec
    return len(combos)


def set_stats(data: bytearray, slots: list[int], value: int) -> int:
    if not MIN_STAT <= value <= MAX_STAT:
        raise SaveError(f"Stat fuera de rango: {MIN_STAT}..{MAX_STAT}")
    changed = 0
    for slot in slots:
        off = BKN_BASE + slot * BKN_STRIDE
        if not any(data[off:off + BKN_STRIDE]):
            continue
        data[off + 8:off + 13] = bytes([value] * 5)
        changed += 1
    return changed


# ------------------------------------------------------------------------ cards
def card_owned(data: bytes) -> int:
    return sum(1 for byte in data[CARD_OFFSET:CARD_OFFSET + CARD_COUNT] if byte)


def unlock_cards(data: bytearray) -> int:
    data[CARD_OFFSET:CARD_OFFSET + CARD_COUNT] = b"\x01" * CARD_COUNT
    return CARD_COUNT


# ------------------------------------------------------------------------- GUI
def run_gui(initial: Path | None) -> int:
    import tkinter as tk
    from tkinter import filedialog, messagebox, ttk

    root = tk.Tk()
    root.title("Bakugan Save Editor")
    root.geometry("980x640")
    root.minsize(820, 520)

    path_var = tk.StringVar(value=str(initial) if initial else "")
    name_var = tk.StringVar(value="-")
    bp_var = tk.StringVar(value="-")
    total_var = tk.StringVar(value="-")
    bp_entry = tk.StringVar(value="")
    total_toggle = tk.BooleanVar(value=True)
    status_var = tk.StringVar(value="")
    bkn_count_var = tk.StringVar(value="-")
    unlock_info_var = tk.StringVar(value="-")
    cards_var = tk.StringVar(value="-")
    cards_bar_var = tk.DoubleVar(value=0.0)
    filter_var = tk.StringVar(value="Todos")

    style = ttk.Style(root)
    try:
        style.theme_use("vista")
    except tk.TclError:
        pass

    outer = ttk.Frame(root, padding=10)
    outer.pack(fill="both", expand=True)
    outer.columnconfigure(0, weight=1)
    outer.rowconfigure(1, weight=1)

    top = ttk.Frame(outer)
    top.grid(row=0, column=0, sticky="we")
    top.columnconfigure(1, weight=1)

    ttk.Label(top, text="Save (PLAYER.BIN):").grid(row=0, column=0, sticky="w")
    ttk.Entry(top, textvariable=path_var).grid(row=0, column=1, sticky="we", padx=(6, 6))
    ttk.Button(top, text="Examinar...", command=lambda: browse()).grid(row=0, column=2)
    ttk.Button(top, text="Recargar", command=lambda: refresh()).grid(row=0, column=3, padx=(6, 0))
    ttk.Button(top, text="Detectar", command=lambda: detect()).grid(row=0, column=4, padx=(6, 0))

    notebook = ttk.Notebook(outer)
    notebook.grid(row=1, column=0, sticky="nsew", pady=(10, 0))

    # ---- BP tab
    bp_tab = ttk.Frame(notebook, padding=12)
    notebook.add(bp_tab, text="Puntos BP")
    bp_tab.columnconfigure(1, weight=1)
    ttk.Label(bp_tab, text="Perfil:").grid(row=0, column=0, sticky="w")
    ttk.Label(bp_tab, textvariable=name_var).grid(row=0, column=1, sticky="w")
    ttk.Label(bp_tab, text="BP actuales:").grid(row=1, column=0, sticky="w", pady=(8, 0))
    ttk.Label(bp_tab, textvariable=bp_var, font=("Segoe UI", 20, "bold")).grid(
        row=1, column=1, sticky="w", pady=(8, 0))
    ttk.Label(bp_tab, text="Total acumulado:").grid(row=2, column=0, sticky="w")
    ttk.Label(bp_tab, textvariable=total_var).grid(row=2, column=1, sticky="w")
    ttk.Label(bp_tab, text="Nuevos BP:").grid(row=3, column=0, sticky="w", pady=(16, 0))
    ttk.Entry(bp_tab, textvariable=bp_entry, width=16, justify="right").grid(
        row=3, column=1, sticky="w", pady=(16, 0))
    presets = ttk.Frame(bp_tab)
    presets.grid(row=4, column=0, columnspan=2, sticky="w", pady=(8, 0))
    for label, value in (("100.000", 100_000), ("1.000.000", 1_000_000), ("9.999.999", 9_999_999)):
        ttk.Button(presets, text=label, width=11,
                   command=lambda v=value: bp_entry.set(str(v))).pack(side="left", padx=(0, 6))
    ttk.Checkbutton(bp_tab, text="Subir tambien el total acumulado si es menor",
                    variable=total_toggle).grid(row=5, column=0, columnspan=2, sticky="w", pady=(8, 0))
    ttk.Button(bp_tab, text="Aplicar BP", command=lambda: apply_bp()).grid(
        row=6, column=0, columnspan=2, sticky="w", pady=(12, 0))

    # ---- Bakugan tab
    bkn_tab = ttk.Frame(notebook, padding=10)
    notebook.add(bkn_tab, text="Bakugan")
    bkn_tab.columnconfigure(0, weight=1)
    bkn_tab.rowconfigure(2, weight=1)

    bkn_top = ttk.Frame(bkn_tab)
    bkn_top.grid(row=0, column=0, sticky="we")
    ttk.Label(bkn_top, textvariable=bkn_count_var).pack(side="left")
    ttk.Label(bkn_top, text="  Atributo:").pack(side="left", padx=(12, 0))
    filter_box = ttk.Combobox(bkn_top, textvariable=filter_var, width=10, state="readonly",
                              values=("Todos",) + ATTRS)
    filter_box.pack(side="left", padx=(4, 0))
    filter_box.bind("<<ComboboxSelected>>", lambda _e: fill_bakugan())

    bkn_buttons = ttk.Frame(bkn_tab)
    bkn_buttons.grid(row=1, column=0, sticky="we", pady=(8, 6))
    ttk.Button(bkn_buttons, text="Max 50 seleccionados",
               command=lambda: max_selected()).pack(side="left")
    ttk.Button(bkn_buttons, text="Max 50 todos",
               command=lambda: max_all()).pack(side="left", padx=(6, 0))
    ttk.Label(bkn_buttons, text="  Valor:").pack(side="left", padx=(12, 0))
    stat_entry = ttk.Entry(bkn_buttons, width=5)
    stat_entry.insert(0, "50")
    stat_entry.pack(side="left", padx=(4, 0))
    ttk.Button(bkn_buttons, text="Aplicar a seleccionados",
               command=lambda: apply_custom(stat_entry.get())).pack(side="left", padx=(6, 0))

    cols = ("slot", "sp", "attr", "g", "s1", "s2", "s3", "s4", "s5", "lvl")
    tree = ttk.Treeview(bkn_tab, columns=cols, show="headings", selectmode="extended")
    headings = {
        "slot": "Slot", "sp": "Especie", "attr": "Atributo", "g": "G",
        "s1": "S1", "s2": "S2", "s3": "S3", "s4": "S4", "s5": "S5", "lvl": "Nivel",
    }
    widths = {"slot": 55, "sp": 65, "attr": 80, "g": 55, "s1": 45, "s2": 45,
              "s3": 45, "s4": 45, "s5": 45, "lvl": 55}
    for col in cols:
        tree.heading(col, text=headings[col])
        tree.column(col, width=widths[col], anchor="center")
    tree.grid(row=2, column=0, sticky="nsew")
    bkn_scroll = ttk.Scrollbar(bkn_tab, orient="vertical", command=tree.yview)
    bkn_scroll.grid(row=2, column=1, sticky="ns")
    tree.configure(yscrollcommand=bkn_scroll.set)

    # ---- Unlock tab
    unlock_tab = ttk.Frame(notebook, padding=10)
    notebook.add(unlock_tab, text="Desbloquear")
    unlock_tab.columnconfigure(0, weight=1)
    unlock_tab.rowconfigure(3, weight=1)

    ttk.Label(unlock_tab, textvariable=unlock_info_var).grid(row=0, column=0, sticky="w")
    unlock_buttons = ttk.Frame(unlock_tab)
    unlock_buttons.grid(row=2, column=0, sticky="w", pady=(8, 6))
    ttk.Button(unlock_buttons, text="Añadir 1 de prueba",
               command=lambda: unlock_one()).pack(side="left")
    ttk.Button(unlock_buttons, text="Añadir TODOS (deshabilitado)",
               state="disabled").pack(side="left", padx=(6, 0))
    ttk.Label(
        unlock_tab, foreground="#b00020", wraplength=860, justify="left",
        text="AVISO: el juego solo tiene nombre/modelo para una parte del roster. "
             "Añadir variantes no soportadas crea entradas COM_BNAME_XX_DUMMY. "
             "Deshabilitado hasta validar la lista real. Usa la tienda para comprar "
             "los Bakugan que falten.").grid(row=1, column=0, sticky="w", pady=(4, 0))

    ucols = ("sp", "attr", "g", "stats")
    utree = ttk.Treeview(unlock_tab, columns=ucols, show="headings", height=12)
    for col, text, width in (("sp", "Especie", 80), ("attr", "Atributo", 100),
                             ("g", "G", 60), ("stats", "Stats", 220)):
        utree.heading(col, text=text)
        utree.column(col, width=width, anchor="center")
    utree.grid(row=3, column=0, sticky="nsew")
    uscroll = ttk.Scrollbar(unlock_tab, orient="vertical", command=utree.yview)
    uscroll.grid(row=3, column=1, sticky="ns")
    utree.configure(yscrollcommand=uscroll.set)

    # ---- Cards tab
    cards_tab = ttk.Frame(notebook, padding=16)
    notebook.add(cards_tab, text="Cartas")
    cards_tab.columnconfigure(0, weight=1)
    ttk.Label(cards_tab, text="Coleccion de cartas (0x27DC, 188 flags):").grid(
        row=0, column=0, sticky="w")
    ttk.Label(cards_tab, textvariable=cards_var, font=("Segoe UI", 16, "bold")).grid(
        row=1, column=0, sticky="w", pady=(6, 6))
    ttk.Progressbar(cards_tab, maximum=CARD_COUNT, variable=cards_bar_var,
                    length=420).grid(row=2, column=0, sticky="w")
    ttk.Button(cards_tab, text="Desbloquear las 188 (deshabilitado)",
               state="disabled").grid(row=3, column=0, sticky="w", pady=(16, 0))
    ttk.Label(cards_tab, foreground="#b00020", wraplength=820, justify="left",
              text="AVISO: algunos slots del album no tienen nombre valido y salen como "
                   "COM_CNAME_XX_DUMMY. Desbloqueo masivo deshabilitado hasta validar "
                   "la lista real de cartas.").grid(row=4, column=0, sticky="w", pady=(10, 0))

    # ---- Advanced tab
    adv_tab = ttk.Frame(notebook, padding=10)
    notebook.add(adv_tab, text="Avanzado")
    adv_tab.columnconfigure(0, weight=1)
    adv_tab.rowconfigure(3, weight=1)
    ttk.Label(adv_tab, text="Snapshots para comparar cambios (por ejemplo, comprar 1 Bakugan):").grid(
        row=0, column=0, sticky="w")
    adv_buttons = ttk.Frame(adv_tab)
    adv_buttons.grid(row=1, column=0, sticky="w", pady=(8, 6))
    ttk.Button(adv_buttons, text="Guardar snapshot", command=lambda: save_snapshot()).pack(side="left")
    ttk.Button(adv_buttons, text="Comparar con snapshot",
               command=lambda: compare_snapshot()).pack(side="left", padx=(6, 0))
    ttk.Button(adv_buttons, text="Restaurar snapshot",
               command=lambda: restore_snapshot()).pack(side="left", padx=(6, 0))
    ttk.Label(adv_tab, text="Cambios:").grid(row=2, column=0, sticky="w")
    diff_text = tk.Text(adv_tab, height=18, wrap="none", font=("Consolas", 9))
    diff_text.grid(row=3, column=0, sticky="nsew")
    diff_scroll = ttk.Scrollbar(adv_tab, orient="vertical", command=diff_text.yview)
    diff_scroll.grid(row=3, column=1, sticky="ns")
    diff_text.configure(yscrollcommand=diff_scroll.set)

    status_label = ttk.Label(outer, textvariable=status_var, foreground="#555")
    status_label.grid(row=2, column=0, sticky="w", pady=(8, 0))

    # ---- helpers
    def current_path() -> Path:
        return Path(path_var.get().strip().strip('"'))

    def set_status(text: str, error: bool = False) -> None:
        status_var.set(text)
        status_label.configure(foreground="#b00020" if error else "#555")

    def load() -> bytearray:
        path = current_path()
        if not path.is_file():
            raise SaveError("Selecciona un PLAYER.BIN valido.")
        return bytearray(read_bytes(path))

    def commit(data: bytes, message: str) -> None:
        if game_running():
            raise SaveError(
                "BakuganRecomp.exe esta en ejecucion.\n\n"
                "Cierra el juego (Alt+F4 o guarda y sal) antes de editar.")
        backup_path = write_save(current_path(), data)
        refresh()
        messagebox.showinfo("Bakugan Save Editor",
                            f"{message}\n\nRespaldo: {backup_path.name}")

    def refresh() -> None:
        path = current_path()
        if not path.is_file():
            set_status("Selecciona un PLAYER.BIN valido.", True)
            return
        try:
            data = read_bytes(path)
        except SaveError as exc:
            set_status(str(exc), True)
            return
        name_var.set(profile_name(data))
        bp = u32(data, BP_OFFSET)
        total = u32(data, TOTAL_OFFSET)
        bp_var.set(f"{bp:,}".replace(",", "."))
        total_var.set(f"{total:,}".replace(",", "."))
        if not bp_entry.get().strip():
            bp_entry.set(str(bp))
        fill_bakugan()
        fill_unlock()
        owned = card_owned(data)
        cards_var.set(f"{owned} / {CARD_COUNT}")
        cards_bar_var.set(owned)
        if game_running():
            set_status("AVISO: el juego esta abierto. Cierralo antes de aplicar.", True)
        else:
            set_status(f"OK - {len(data)} bytes", False)

    def fill_bakugan() -> None:
        tree.delete(*tree.get_children())
        try:
            data = read_bytes(current_path())
        except SaveError:
            bkn_count_var.set("-")
            return
        records = bakugan_records(data)
        wanted = filter_var.get()
        visible = [r for r in records if wanted == "Todos" or ATTRS[r["attr"]] == wanted]
        for rec in visible:
            attr = ATTRS[rec["attr"]] if 0 <= rec["attr"] < len(ATTRS) else f"?{rec['attr']}"
            tree.insert("", "end", iid=str(rec["slot"]), values=(
                rec["slot"], rec["sp"], attr, rec["g"],
                *rec["stats"], rec["level"]))
        in_target = sum(1 for r in records if (r["sp"], r["attr"]) in TARGET_COMBOS)
        bkn_count_var.set(
            f"{len(records)} registros ({in_target} del roster mod de {len(TARGET_COMBOS)})")

    def fill_unlock() -> None:
        utree.delete(*utree.get_children())
        try:
            data = read_bytes(current_path())
        except SaveError:
            unlock_info_var.set("-")
            return
        missing = missing_combos(data)
        unlock_info_var.set(
            f"Faltan {len(missing)} de {len(TARGET_COMBOS)} Bakugan del roster del mod "
            f"({len(TARGET_SPECIES)} especies x 6 atributos + Naga).")
        for sp, attr in missing:
            params = PARAMS[sp]
            utree.insert("", "end", values=(
                sp, ATTRS[attr], params[0], "/".join(str(v) for v in params[1:6])))

    def browse() -> None:
        initial_dir = current_path().parent if path_var.get().strip() else None
        chosen = filedialog.askopenfilename(
            title="Selecciona PLAYER.BIN",
            initialdir=str(initial_dir) if initial_dir else None,
            filetypes=[("Bakugan save", "PLAYER.BIN"), ("Todos los archivos", "*.*")],
        )
        if chosen:
            path_var.set(chosen)
            refresh()

    def detect() -> None:
        found = detect_save()
        if found:
            path_var.set(str(found))
            refresh()
        else:
            messagebox.showwarning("Bakugan Save Editor",
                                   "No encontre PLAYER.BIN automaticamente.\nUsa Examinar...")

    # ---- BP actions
    def apply_bp() -> None:
        raw = bp_entry.get().strip().replace(".", "").replace(",", "")
        if not raw.isdigit():
            messagebox.showerror("Bakugan Save Editor", "Introduce un numero entero de BP.")
            return
        value = int(raw)
        if not 0 <= value <= MAX_BP:
            messagebox.showerror("Bakugan Save Editor",
                                 f"Rango valido: 0 a {MAX_BP:,}".replace(",", "."))
            return
        try:
            data = load()
            old = u32(data, BP_OFFSET)
            struct.pack_into(">I", data, BP_OFFSET, value)
            if total_toggle.get():
                new_total = max(u32(data, TOTAL_OFFSET), value)
                struct.pack_into(">I", data, TOTAL_OFFSET, new_total)
            commit(bytes(data), f"BP: {old} -> {value}")
        except SaveError as exc:
            messagebox.showerror("Bakugan Save Editor", str(exc))
            set_status(str(exc), True)

    # ---- Bakugan actions
    def selected_slots() -> list[int]:
        return [int(iid) for iid in tree.selection()]

    def max_selected() -> None:
        try:
            data = load()
            changed = set_stats(data, selected_slots(), MAX_STAT)
            if not changed:
                raise SaveError("Selecciona al menos un Bakugan.")
            commit(bytes(data), f"Stats puestos a 50 en {changed} Bakugan.")
        except SaveError as exc:
            messagebox.showerror("Bakugan Save Editor", str(exc))

    def max_all() -> None:
        try:
            data = load()
            slots = [rec["slot"] for rec in bakugan_records(data)]
            changed = set_stats(data, slots, MAX_STAT)
            commit(bytes(data), f"Stats puestos a 50 en {changed} Bakugan.")
        except SaveError as exc:
            messagebox.showerror("Bakugan Save Editor", str(exc))

    def apply_custom(raw: str) -> None:
        raw = raw.strip()
        if not raw.isdigit() or not MIN_STAT <= int(raw) <= MAX_STAT:
            messagebox.showerror("Bakugan Save Editor", f"Valor valido: {MIN_STAT}..{MAX_STAT}")
            return
        try:
            data = load()
            changed = set_stats(data, selected_slots(), int(raw))
            if not changed:
                raise SaveError("Selecciona al menos un Bakugan.")
            commit(bytes(data), f"Stats puestos a {raw} en {changed} Bakugan.")
        except SaveError as exc:
            messagebox.showerror("Bakugan Save Editor", str(exc))

    # ---- Unlock actions
    def unlock_one() -> None:
        try:
            data = load()
            missing = missing_combos(data)
            if not missing:
                raise SaveError("No falta ningun Bakugan del roster.")
            combo = missing[0]
            add_bakugan(data, [combo])
            commit(bytes(data),
                   f"Añadido 1 de prueba: especie {combo[0]} / {ATTRS[combo[1]]}.")
        except SaveError as exc:
            messagebox.showerror("Bakugan Save Editor", str(exc))

    def unlock_all() -> None:
        try:
            data = load()
            missing = missing_combos(data)
            if not missing:
                raise SaveError("No falta ningun Bakugan del roster.")
            if not messagebox.askyesno(
                    "Bakugan Save Editor",
                    f"Se añadiran {len(missing)} Bakugan en slots libres.\n\n"
                    f"Respaldo automatico antes de escribir. ¿Continuar?"):
                return
            add_bakugan(data, missing)
            commit(bytes(data), f"Añadidos {len(missing)} Bakugan del roster del mod.")
        except SaveError as exc:
            messagebox.showerror("Bakugan Save Editor", str(exc))

    # ---- Card actions
    def unlock_all_cards() -> None:
        try:
            data = load()
            if not messagebox.askyesno(
                    "Bakugan Save Editor",
                    "Se marcaran las 188 cartas como poseidas.\n\n"
                    "Respaldo automatico. ¿Continuar?"):
                return
            unlock_cards(data)
            commit(bytes(data), "Cartas desbloqueadas: 188/188.")
        except SaveError as exc:
            messagebox.showerror("Bakugan Save Editor", str(exc))

    # ---- Snapshot actions
    def snapshot_path() -> Path:
        return current_path().with_name(current_path().name + ".snapshot")

    def save_snapshot() -> None:
        try:
            path = current_path()
            read_bytes(path)
            snap = snapshot_path()
            if snap.exists() and not messagebox.askyesno(
                    "Bakugan Save Editor", f"{snap.name} ya existe. ¿Sobrescribir?"):
                return
            shutil.copy2(path, snap)
            set_status(f"Snapshot guardado: {snap.name}")
        except SaveError as exc:
            messagebox.showerror("Bakugan Save Editor", str(exc))

    def compare_snapshot() -> None:
        diff_text.delete("1.0", "end")
        try:
            path = current_path()
            snap = snapshot_path()
            if not snap.is_file():
                raise SaveError("No hay snapshot. Guarda uno primero.")
            old = snap.read_bytes()
            new = path.read_bytes()
            if len(old) != len(new):
                diff_text.insert("end", f"Tamano distinto: {len(old)} vs {len(new)}\n")
                return
            ranges = []
            i = 0
            while i < len(new):
                if old[i] != new[i]:
                    start = i
                    while i < len(new) and old[i] != new[i]:
                        i += 1
                    ranges.append((start, i))
                else:
                    i += 1
            diff_text.insert("end", f"{len(ranges)} rangos distintos\n\n")
            for start, end in ranges[:400]:
                diff_text.insert(
                    "end",
                    f"{start:04X}-{end - 1:04X}  {new[start:end].hex(' ')}\n")
            if len(ranges) > 400:
                diff_text.insert("end", f"... y {len(ranges) - 400} mas\n")
        except (SaveError, OSError) as exc:
            messagebox.showerror("Bakugan Save Editor", str(exc))

    def restore_snapshot() -> None:
        try:
            snap = snapshot_path()
            if not snap.is_file():
                raise SaveError("No hay snapshot guardado.")
            if not messagebox.askyesno(
                    "Bakugan Save Editor",
                    "Se restaurara el snapshot y se respaldara el save actual. ¿Continuar?"):
                return
            current = current_path().read_bytes()
            snap_data = snap.read_bytes()
            if len(current) != len(snap_data):
                raise SaveError("El snapshot tiene otro tamano; no se restaura.")
            data = bytearray(current)
            data[:] = snap_data
            commit(bytes(data), "Snapshot restaurado.")
        except (SaveError, OSError) as exc:
            messagebox.showerror("Bakugan Save Editor", str(exc))

    root.bind("<F5>", lambda _e: refresh())
    if path_var.get():
        refresh()
    else:
        detect()
    root.mainloop()
    return 0


# --------------------------------------------------------------------------- CLI
def cli(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description="Bakugan save editor")
    parser.add_argument("--file", type=Path, help="Ruta a PLAYER.BIN")
    parser.add_argument("--print", dest="show", action="store_true")
    parser.add_argument("--set", type=int, metavar="BP")
    parser.add_argument("--no-total", action="store_true")
    parser.add_argument("--unlock-bakugan", action="store_true",
                        help="Anadir todos los Bakugan del roster que falten")
    parser.add_argument("--unlock-one", action="store_true",
                        help="Anadir 1 Bakugan de prueba")
    parser.add_argument("--unlock-cards", action="store_true")
    parser.add_argument("--max-stats", action="store_true")
    parser.add_argument("--force", action="store_true", help="Ignorar el juego abierto")
    parser.add_argument("--accept-dummies", action="store_true",
                        help="Permitir desbloqueo masivo (puede crear entradas DUMMY)")
    parser.add_argument("--selftest", action="store_true")
    args = parser.parse_args(argv)

    if args.selftest:
        return selftest()

    path = args.file or detect_save()
    if path is None:
        print("No encontre PLAYER.BIN. Usa --file RUTA.")
        return 2
    path = Path(path)
    data = bytearray(read_bytes(path))

    if args.show or not any((args.set is not None, args.unlock_bakugan,
                             args.unlock_one, args.unlock_cards, args.max_stats)):
        print(f"Archivo: {path}")
        print(f"Perfil:  {profile_name(data)}")
        print(f"BP:      {u32(data, BP_OFFSET)} (total {u32(data, TOTAL_OFFSET)})")
        records = bakugan_records(data)
        print(f"Bakugan: {len(records)} registros, faltan {len(missing_combos(data))} "
              f"de {len(TARGET_COMBOS)}")
        print(f"Cartas:  {card_owned(data)}/{CARD_COUNT}")
        return 0

    if not args.force and game_running():
        print("ERROR: BakuganRecomp.exe esta en ejecucion. Cierralo o usa --force.")
        return 3

    if (args.unlock_bakugan or args.unlock_cards) and not args.accept_dummies:
        print("AVISO: el desbloqueo masivo puede crear entradas COM_*_DUMMY que no "
              "existen en el juego.\nVuelve a ejecutar con --accept-dummies si aun "
              "quieres hacerlo.")
        return 4

    messages = []
    if args.set is not None:
        if not 0 <= args.set <= MAX_BP:
            print(f"ERROR: BP fuera de rango 0..{MAX_BP}")
            return 2
        old = u32(data, BP_OFFSET)
        struct.pack_into(">I", data, BP_OFFSET, args.set)
        if not args.no_total:
            struct.pack_into(">I", data, TOTAL_OFFSET, max(u32(data, TOTAL_OFFSET), args.set))
        messages.append(f"BP {old} -> {args.set}")

    if args.unlock_one:
        missing = missing_combos(data)
        if not missing:
            print("No falta ningun Bakugan.")
            return 0
        add_bakugan(data, [missing[0]])
        messages.append(f"Bakugan de prueba: {missing[0]}")

    if args.unlock_bakugan:
        missing = missing_combos(data)
        add_bakugan(data, missing)
        messages.append(f"Bakugan añadidos: {len(missing)}")

    if args.unlock_cards:
        unlock_cards(data)
        messages.append(f"Cartas: {CARD_COUNT}/{CARD_COUNT}")

    if args.max_stats:
        changed = set_stats(data, [rec["slot"] for rec in bakugan_records(data)], MAX_STAT)
        messages.append(f"Stats a 50: {changed}")

    backup_path = write_save(path, bytes(data))
    print("; ".join(messages) if messages else "Sin cambios")
    print(f"Respaldo: {backup_path}")
    return 0


def selftest() -> int:
    with tempfile.TemporaryDirectory(prefix="bakugan-save-") as tmp:
        path = Path(tmp) / "PLAYER.BIN"
        data = bytearray(13936)
        data[:8] = MAGIC + b"\x00\x05\x01\x23"
        struct.pack_into(">I", data, 0x08, len(data))
        struct.pack_into(">I", data, TOTAL_OFFSET, 1000)
        struct.pack_into(">I", data, BP_OFFSET, 1000)
        encoded = "Test".encode("utf-16-be")
        data[NAME_OFFSET:NAME_OFFSET + len(encoded)] = encoded

        # one owned Bakugan (species 4 / Subterra), like a real record
        off = BKN_BASE + 7 * BKN_STRIDE
        rec = bytearray(BKN_STRIDE)
        rec[0] = 4
        rec[4] = 2
        struct.pack_into(">H", rec, 5, 340)
        rec[8:13] = bytes((10, 40, 40, 10, 30))
        rec[13] = 1
        data[off:off + BKN_STRIDE] = rec
        data[CARD_OFFSET:CARD_OFFSET + 5] = b"\x01\x01\x01\x01\x01"
        path.write_bytes(data)

        state = read_bytes(path)
        assert profile_name(state) == "Test"
        assert u32(state, BP_OFFSET) == 1000
        records = bakugan_records(state)
        assert len(records) == 1 and records[0]["sp"] == 4
        assert missing_combos(state)

        working = bytearray(state)
        assert set_stats(working, [7], 50) == 1
        assert bakugan_records(bytes(working))[0]["stats"] == (50, 50, 50, 50, 50)

        missing = missing_combos(bytes(working))
        added = add_bakugan(working, missing)
        assert added == len(missing)
        assert not missing_combos(bytes(working))
        assert len(bakugan_records(bytes(working))) == 1 + added

        unlock_cards(working)
        assert card_owned(bytes(working)) == CARD_COUNT

        backup_path = write_save(path, bytes(working))
        assert backup_path.is_file()
        assert read_bytes(path) == bytes(working)
        after = {rec["slot"]: rec for rec in bakugan_records(read_bytes(path))}
        assert after[7]["stats"] == (50, 50, 50, 50, 50)

        try:
            set_stats(working, [7], 51)
        except SaveError:
            pass
        else:
            raise AssertionError("stat out of range accepted")

        bad = Path(tmp) / "BAD.BIN"
        bad.write_bytes(b"XXXX" + bytes(100))
        try:
            read_bytes(bad)
        except SaveError:
            pass
        else:
            raise AssertionError("invalid magic accepted")
    print(f"PASS: BP, stats, {len(TARGET_COMBOS)} Bakugan roster, {CARD_COUNT} cartas, backup")
    return 0


def main() -> int:
    if len(sys.argv) > 1:
        return cli(sys.argv[1:])
    return run_gui(detect_save())


if __name__ == "__main__":
    raise SystemExit(main())
