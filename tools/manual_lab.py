"""Prepare and verify a private Manual session for play.ps1. Never launch the game."""
import hashlib
import os
from pathlib import Path
import re
import shutil
import sys

SAVE = Path("dev_hdd0/home/00000001/savedata")
FILES = ("PLAYER.BIN", "PARAM.SFO", "PARAM.PFD", "ICON0.PNG")
ROOT = Path(__file__).resolve().parents[1]


def fingerprint(folder):
    digest = hashlib.sha256()
    for path in sorted(folder.rglob("*")):
        if path.is_file():
            digest.update(path.relative_to(folder).as_posix().encode())
            digest.update(hashlib.sha256(path.read_bytes()).digest())
    return digest.digest()


def profile(slot, title):
    if not re.fullmatch(title + r"-PLAYER-DATA-\d{2}", slot.name):
        raise ValueError("Slot o region incorrectos")
    if not (slot / "PARAM.SFO").is_file():
        raise ValueError("Falta PARAM.SFO, el HLE no puede enumerar el slot")
    file = slot / "PLAYER.BIN"
    if not file.is_file() or file.stat().st_size != 0x3670:
        raise ValueError("Falta PLAYER.BIN compatible")
    data = file.read_bytes()
    if data[:6] != b"BKN\0\0\x05" or data[8:12] != b"\0\0\x36\x70":
        raise ValueError("Cabecera BKN incompatible")
    return data[16:]


def copy_slot(src, dest):
    # Only plain copies, including when a user chooses a slot from a backup.
    dest.mkdir(parents=True, exist_ok=False)
    for name in FILES:
        if (src / name).is_file():
            shutil.copyfile(src / name, dest / name)


def sources(data, title):
    standard = title + "-PLAYER-DATA-00"
    lab = data / "manual-lab"
    a = lab / "profiles" / "A" / standard
    b = lab / "profiles" / "B" / (title + "-PLAYER-DATA-01")
    if not a.exists() and not b.exists():
        a, b = data / SAVE / standard, lab / standard
    return (Path(os.environ.get("BAKUGAN_MANUAL_A", a)),
            Path(os.environ.get("BAKUGAN_MANUAL_B", b)))


def originals(data, title, mode):
    a, b = sources(data, title)
    return (fingerprint(data / SAVE) + (fingerprint(a) if mode == "A" else b"") +
            (fingerprint(b) if mode != "C" else b""))


def prepare(run, data, title, mode):
    if title not in ("BLES00758", "BLUS30356") or mode not in ("create-b", "ab", "b-only"):
        raise ValueError("Usa create-b, ab o b-only")
    a, b = sources(data, title)
    code = {"ab": "A", "b-only": "B", "create-b": "C"}[mode]
    if code == "C":
        if (data / "manual-lab" / (title + "-PLAYER-DATA-00")).exists():
            raise ValueError("Ya existe B. Usa ab o b-only")
    else:
        body = profile(b, title)
        if code == "A" and profile(a, title) == body:
            raise ValueError("A y B deben tener cuerpos BKN diferentes")
    run.mkdir(parents=True, exist_ok=False)
    (run / SAVE).mkdir(parents=True)
    (run / "before").write_bytes(originals(data, title, code))
    if code != "C":
        copy_slot(b, run / "B" / b.name)
        if code == "A":
            copy_slot(a, run / "A" / a.name)
            copy_slot(a, run / SAVE / a.name)
    (run / f"{title}.ready").write_text(code)


def finish(run, data, title):
    marker = run / f"{title}.ready"
    mode = marker.read_text()
    if originals(data, title, mode) != (run / "before").read_bytes():
        raise ValueError("Los archivos originales han cambiado. Revisa la sesion")
    print("Hashes de Historia intactos.")
    if mode == "C":
        candidates = [p.parent for p in (run / SAVE).glob(title + "-PLAYER-DATA-??/PLAYER.BIN")]
        if not candidates:
            raise ValueError("No se guardo B. Repite create-b y guarda en Historia")
        slot = max(candidates, key=lambda p: (p / "PLAYER.BIN").stat().st_mtime_ns)
        profile(slot, title)
        copy_slot(slot, data / "manual-lab" / (title + "-PLAYER-DATA-00"))
        print("Perfil B de laboratorio preparado.")
    elif not (run / "manual.log").is_file():
        raise ValueError("No se genero la traza")
    # Only remove subtrees of this fresh session. Keep the trace for review.
    for name in ("A", "B", "dev_hdd0"):
        child = run / name
        if child.exists() and child.resolve().parent == run.resolve():
            shutil.rmtree(child)
    marker.unlink()
    (run / "before").unlink()


def main():
    action, token, title = sys.argv[1:]
    if not re.fullmatch("[a-f0-9]{32}", token) or title not in ("BLES00758", "BLUS30356"):
        raise ValueError("Sesion invalida")
    run = ROOT / "diagnostics" / ("manual-" + token)
    data = Path(os.environ["LOCALAPPDATA"]) / "BakuganRecomp"
    if action == "prepare":
        prepare(run, data, title, os.environ.get("BAKUGAN_MANUAL_MODE"))
    elif action == "finish" and run.resolve().parent == (ROOT / "diagnostics").resolve():
        finish(run, data, title)
    else:
        raise ValueError("Operacion invalida")


if __name__ == "__main__":
    try:
        main()
    except OSError:
        sys.exit("Comprueba los slots, permisos y que B no exista ya en manual-lab.")
    except ValueError as exc:
        sys.exit(str(exc))
