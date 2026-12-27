# Português (BR) — integración RC2 (Fase 1)

La traducción usa el paquete **Bakugan Recomp PT-BR 1.0 RC2 Dev** (Unified Beta 2,
captions v0.25) como datos de origen. Esa contribución está pensada para
**BLES00758 con base inglesa**: no se instalan PNG en `mods/custom_textures` ni
se selecciona el idioma español.

## Créditos y atribución

- Autoría de la traducción: **placionda** — canal oficial de YouTube:
  **https://www.youtube.com/@placionda**
- Base de datos de traducción: paquete **Bakugan Recomp PT-BR 1.0 RC2 Dev**
  (Unified Beta 2 + captions v0.25). Su atribución debe conservarse en toda
  redistribución.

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

Fases 1, 2 y 3 implementadas: texturas de UI, 191 cartas, banco de texto,
subt?tulos de escenas (`legendas.json`, 26 escenas / 355 cues) y subt?tulos
din?micos de voces (`falas_ptbr.json` / `voice_policy.json`, 803 entradas con
908 cues y 808 alias en `pt_br_voices.bin`).

## Subtítulos de escenas (Fase 2)

El constructor extrae además `pt_br_scenes.bin` (cues y rangos de los scripts
`story/cutscene/script_mev_*.bin`) y `pt_br_font.bin` (glifos de la fuente B
original de `font/font.bin`, con soporte verificado para `ã õ ç á é í ó ú â ê ô`
y mayúsculas acentuadas). El runtime solo los carga si `PS3_LANG=pt-br` y el
pack existe; en `en`, `es` o sin pack no hay ninguna activación.

Durante una cinemática, `stubs.cpp` lee el estado y el tiempo de
`CCutSceneTask`/su objeto de escena (`task+0x14`, `task+0x18`, `cs+0x6FC` y
`cs+0x730`) y el puente de `D00.ARC` observa qué script de escena se carga. El
subtítulo se dibuja con la fuente B en el overlay final (texto blanco, contorno
oscuro, sin barra), centrado en el área 16:9 con la base al 88 % de la altura.
Se limpia al terminar o saltar la escena y no se dibuja si el selector de
guardado o el diálogo de salida están encima.

Traza opcional para validar la numeración provisional de escenas:

```powershell
$env:BAKUGAN_PT_BR_TRACE='1'
$env:PS3_LANG='pt-br'
.\BakuganBrawlers.cmd
```

El log muestra `[pt-br][trace] script read -> scene N (script_mev_XXX.bin)`,
`[pt-br][trace] font loaded: ...` con los primeros codepoints/avances y
`[pt-br][trace] draw cue: missing=... drawn=... opaque=... outline=...` al
cambiar de subtítulo, además de `[pt-br][trace] task=... state=... cs_state=...
time=... pending=... active=... cue=... text=...`. Sin la variable no se emite
nada.


## Subt?tulos de voces (Fase 3)

`pt_br_voices.bin` incluye las 803 entradas con cues de `falas_ptbr.json` y
`voice_policy.json`. El runtime detecta la lectura/reproducci?n de
`VCM*.PAST`/`VCP*.PAST` y de los bloques `SNDP` dentro de `GV_*.PAS` le?dos
desde `D00.ARC` (`VO_BATTLE_*`). Aplica supresi?n de entradas `ui_only` y de
texto nativo duplicado, oculta voces marcadas `hide_with_dialogue` mientras hay
di?logo nativo, respeta la fase de entrada (`entrance_context`) y usa los
placements de selecci?n, batalla, `above_tips`, `below_banner` y `win_gap`.
