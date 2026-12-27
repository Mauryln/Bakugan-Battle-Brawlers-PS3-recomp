#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"

VERSION="1.5.3.2"
PAYLOAD_ARG=""
ZIP_ARG=""
OUTPUT_ARG=""
APPIMAGETOOL_ARG=""
INCLUDE_LOCAL_KEYS=1

usage() {
    cat <<'EOF'
Construye Bakugan-Battle-Brawlers-Recomp-<version>-x86_64.AppImage.

Uso:
  build_appimage.sh [opciones]

Opciones:
  --payload <dir>        Carpeta payload ya armada
  --zip <ruta.zip>       ZIP de release Windows v1.4.0 con payload/
  --version <ver>        Versión del paquete (por defecto: 1.5.3.2)
  --output <ruta>        Ruta final del .AppImage
  --appimagetool <ruta>  Ruta a appimagetool
  --no-local-keys        No incluir keys/key_vault.json aunque exista keys/key_vault.cs
  -h, --help             Muestra esta ayuda
EOF
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --payload)
            PAYLOAD_ARG="$2"
            shift 2
            ;;
        --zip)
            ZIP_ARG="$2"
            shift 2
            ;;
        --version)
            VERSION="$2"
            shift 2
            ;;
        --output)
            OUTPUT_ARG="$2"
            shift 2
            ;;
        --appimagetool)
            APPIMAGETOOL_ARG="$2"
            shift 2
            ;;
        --no-local-keys)
            INCLUDE_LOCAL_KEYS=0
            shift
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        *)
            echo "ERROR: opción desconocida: $1" >&2
            usage >&2
            exit 2
            ;;
    esac
done

WORK_ROOT="$(mktemp -d "${TMPDIR:-/tmp}/bakugan-appimage-build.XXXXXX")"
trap 'rm -rf "$WORK_ROOT"' EXIT
APPDIR="$WORK_ROOT/BakuganRecomp.AppDir"
OUTPUT_APPIMAGE="${OUTPUT_ARG:-$REPO_ROOT/dist/Bakugan-Battle-Brawlers-Recomp-$VERSION-x86_64.AppImage}"

mkdir -p "$WORK_ROOT" "$(dirname "$OUTPUT_APPIMAGE")"

PAYLOAD_SRC=""
if [[ -n "$PAYLOAD_ARG" ]]; then
    PAYLOAD_SRC="$PAYLOAD_ARG"
else
    LATEST_RELEASE_PAYLOAD="$(find "$REPO_ROOT/diagnostics" -maxdepth 2 -type d -path "$REPO_ROOT/diagnostics/release-$VERSION-*/payload" 2>/dev/null | sort -r | head -n 1 || true)"
    if [[ -n "$LATEST_RELEASE_PAYLOAD" ]]; then
        PAYLOAD_SRC="$LATEST_RELEASE_PAYLOAD"
    else
        ZIP_PATH="${ZIP_ARG:-$REPO_ROOT/dist/Bakugan-Battle-Brawlers-Recomp-$VERSION-win64.zip}"
        if [[ -f "$ZIP_PATH" ]]; then
            PAYLOAD_SRC="$WORK_ROOT/zip-payload"
            python3 - "$ZIP_PATH" "$PAYLOAD_SRC" <<'PY'
from pathlib import Path
import shutil
import sys
import zipfile

zip_path = Path(sys.argv[1])
out_dir = Path(sys.argv[2])
out_dir.mkdir(parents=True, exist_ok=True)
with zipfile.ZipFile(zip_path) as zf:
    for member in zf.infolist():
        norm = member.filename.replace("\\", "/")
        if not norm.startswith("payload/") or norm.endswith("/"):
            continue
        rel = norm[len("payload/"):]
        dest = out_dir / rel
        dest.parent.mkdir(parents=True, exist_ok=True)
        with zf.open(member) as src, open(dest, "wb") as dst:
            shutil.copyfileobj(src, dst)
PY
        elif [[ -d "$REPO_ROOT/bakugan-recomp/build" ]]; then
            PAYLOAD_SRC="$REPO_ROOT/bakugan-recomp/build"
        fi
    fi
fi

if [[ -z "$PAYLOAD_SRC" || ! -d "$PAYLOAD_SRC" ]]; then
    echo "ERROR: No se encontró un payload válido para v$VERSION." >&2
    exit 1
fi

echo "Usando payload: $PAYLOAD_SRC"

REQUIRED_FILES=(
    "BakuganLauncher.exe"
    "BakuganRecomp.exe"
    "SDL3.dll"
    "dxcompiler.dll"
    "dxil.dll"
    "ffx_fsr3_x64.dll"
    "ffx_fsr3upscaler_x64.dll"
    "ffx_opticalflow_x64.dll"
    "ffx_frameinterpolation_x64.dll"
    "ffx_backend_dx12_x64.dll"
    "msvcp140.dll"
    "vcruntime140.dll"
    "vcruntime140_1.dll"
    "assets/launcher/Control.png"
    "assets/button_prompts/xbox/a748b20fa470925a.png"
    "assets/button_prompts/nintendo/a748b20fa470925a.png"
    "shaders/present.hlsl"
)

for rel in "${REQUIRED_FILES[@]}"; do
    if [[ ! -f "$PAYLOAD_SRC/$rel" ]]; then
        echo "ERROR: Falta archivo obligatorio del payload: $PAYLOAD_SRC/$rel" >&2
        exit 1
    fi
done

if [[ -d "$PAYLOAD_SRC/rpcs3" ]]; then
    echo "ERROR: El payload no debe contener una carpeta rpcs3/." >&2
    exit 1
fi

mkdir -p \
    "$APPDIR/usr/share/bakugan-recomp/payload" \
    "$APPDIR/usr/lib/bakugan-recomp" \
    "$APPDIR/usr/share/applications" \
    "$APPDIR/usr/share/icons/hicolor/256x256/apps"

cp -a "$PAYLOAD_SRC"/. "$APPDIR/usr/share/bakugan-recomp/payload/"
rm -f "$APPDIR/usr/share/bakugan-recomp/payload/Uninstall.exe"

MANIFEST_SRC="$REPO_ROOT/recomplauncher.json"
if [[ ! -f "$MANIFEST_SRC" ]]; then
    echo "ERROR: Falta recomplauncher.json en la raíz del repositorio: $MANIFEST_SRC" >&2
    exit 1
fi
install -m 0644 "$MANIFEST_SRC" "$APPDIR/recomplauncher.json"

install -m 0755 "$SCRIPT_DIR/AppRun" "$APPDIR/AppRun"
install -m 0644 "$SCRIPT_DIR/bakugan-recomp.desktop" "$APPDIR/bakugan-recomp.desktop"
install -m 0644 "$SCRIPT_DIR/bakugan-recomp.desktop" "$APPDIR/usr/share/applications/bakugan-recomp.desktop"
install -m 0755 "$SCRIPT_DIR/self_extract.py" "$APPDIR/usr/lib/bakugan-recomp/self_extract.py"
if command -v desktop-file-validate >/dev/null 2>&1; then
    desktop-file-validate "$APPDIR/bakugan-recomp.desktop"
fi

ICON_SRC="$REPO_ROOT/bakugan-recomp/assets/game_icon.png"
ICON_DST="$APPDIR/bakugan-recomp.png"
if python3 - "$ICON_SRC" "$ICON_DST" <<'PY'
import sys
from PIL import Image

img = Image.open(sys.argv[1]).convert("RGBA")
w, h = img.size
side = min(w, h)
left = (w - side) // 2
top = (h - side) // 2
square = img.crop((left, top, left + side, top + side)).resize((256, 256), Image.LANCZOS)
square.save(sys.argv[2], format="PNG")
PY
then
    :
elif command -v magick >/dev/null 2>&1; then
    magick "$ICON_SRC" -gravity center -crop 176x176+0+0 +repage -resize 256x256 "$ICON_DST"
else
    cp -f "$ICON_SRC" "$ICON_DST"
fi

cp -f "$ICON_DST" "$APPDIR/usr/share/icons/hicolor/256x256/apps/bakugan-recomp.png"
ln -sfn "bakugan-recomp.png" "$APPDIR/.DirIcon"

if [[ "$INCLUDE_LOCAL_KEYS" -eq 1 && -f "$REPO_ROOT/keys/key_vault.cs" ]]; then
    echo "Incluyendo keys/key_vault.cs local (gitignored) como key_vault.json en el AppImage."
    python3 "$SCRIPT_DIR/self_extract.py" --import-cs-keys \
        "$REPO_ROOT/keys/key_vault.cs" \
        "$APPDIR/usr/lib/bakugan-recomp/key_vault.json" >/dev/null
    # The AppImage is run by another user; the helper must be world-readable.
    chmod 0644 "$APPDIR/usr/lib/bakugan-recomp/key_vault.json"
elif [[ "$INCLUDE_LOCAL_KEYS" -eq 1 ]]; then
    echo "AVISO: no se encontró keys/key_vault.cs; el AppImage necesitará un EBOOT.elf ya descifrado." >&2
fi

APPIMAGETOOL=""
for candidate in \
    "$APPIMAGETOOL_ARG" \
    "$(command -v appimagetool 2>/dev/null || true)" \
    "$HOME/.local/bin/appimagetool" \
    "$REPO_ROOT/tools/bin/appimagetool-x86_64.AppImage"; do
    if [[ -n "$candidate" && -x "$candidate" ]]; then
        APPIMAGETOOL="$candidate"
        break
    fi
done

if [[ -z "$APPIMAGETOOL" ]]; then
    echo "ERROR: No se encontró appimagetool. Instálalo en ~/.local/bin/appimagetool o usa --appimagetool." >&2
    exit 1
fi

# Ensure all directories and files in the AppDir are world-readable/traversable
# when mounted via FUSE by non-root users (even if built as root or with strict umask).
chmod -R a+rX "$APPDIR"

rm -f "$OUTPUT_APPIMAGE" "$OUTPUT_APPIMAGE.sha256"
if ! ARCH=x86_64 "$APPIMAGETOOL" --no-appstream "$APPDIR" "$OUTPUT_APPIMAGE"; then
    echo "Reintentando appimagetool con APPIMAGE_EXTRACT_AND_RUN=1..."
    ARCH=x86_64 APPIMAGE_EXTRACT_AND_RUN=1 "$APPIMAGETOOL" --no-appstream "$APPDIR" "$OUTPUT_APPIMAGE"
fi

chmod +x "$OUTPUT_APPIMAGE"
(
    cd "$(dirname "$OUTPUT_APPIMAGE")"
    sha256sum "$(basename "$OUTPUT_APPIMAGE")" > "$(basename "$OUTPUT_APPIMAGE").sha256"
)

SIZE_MB="$(python3 -c 'import os, sys; print(f"{os.path.getsize(sys.argv[1]) / (1024*1024):.1f}")' "$OUTPUT_APPIMAGE")"
HASH_LINE="$(cat "$OUTPUT_APPIMAGE.sha256")"
echo "AppImage: $OUTPUT_APPIMAGE (${SIZE_MB} MB)"
echo "SHA256:   $HASH_LINE"
