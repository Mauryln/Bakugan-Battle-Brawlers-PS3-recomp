# Português (BR) — integración RC2 (Fase 1)

La traducción usa el paquete **Bakugan Recomp PT-BR 1.0 RC2 Dev** (Unified Beta 2,
captions v0.25) como datos de origen. Esa contribución está pensada para
**BLES00758 con base inglesa**: no se instalan PNG en `mods/custom_textures` ni
se selecciona el idioma español.

## Qué cambia en el juego

- `Language=pt-br` en `player.ini` (o **Português (BR)** en el launcher) hace que
  el guest reciba `CELL_SYSUTIL_LANG_ENGLISH_US`.
- El port sustituye en memoria, al leer `D00.ARC`, **211 recursos** ingleses:
  - 19 archivos de UI `spani/*/*.dat` (SEGS v5);
  - 191 texturas de cartas `texture/card/001..191.bin`;
  - `font/common_English.txb` (2.240 cadenas en 7 tablas `pastrtbl`).
- Se cubren las **242 entradas PAA** equivalentes, incluidas las copias
  duplicadas de `D00.BIN` (31 entradas extra en 19 recursos).
- `Language=en` y `Language=es` quedan intactos. El pack solo se activa con
  `PS3_LANG=pt-br`; si falta o no coincide, se registra el aviso y se usa el
  recurso inglés original.

## Paquete local

Los deltas del RC2 no se aplican en runtime: se convierten una vez en un pack de
bytes finales verificado, con los mismos tamaños que los recursos originales.

```powershell
python tools\build_pt_br_pack.py
```

Salida por defecto:

```text
%LOCALAPPDATA%\BakuganRecomp\mods\pt_br\pt_br_resources.bin
```

El pack es dato derivado del juego: no se versiona. Se puede guardar en otra
ruta con `--out` y pasar la carpeta en `BAKUGAN_PT_BR_DIR`. El constructor valida
los hashes `before` y `after` del RC2, la firma `index_sha256` de `D00.BIN` y
expande las copias PAA duplicadas. La distribución del contenido del RC2 requiere
acordar antes la atribución con sus autores.

Fase 1 implementada: texturas de UI, cartas y banco de texto. Los subtítulos de
escenas (`legendas.json`) y de voces (`falas_ptbr.json` / `voice_policy.json`) se
integrarán en fases posteriores.
