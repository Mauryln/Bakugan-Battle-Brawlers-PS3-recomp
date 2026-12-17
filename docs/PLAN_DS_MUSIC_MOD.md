# Plan de implementación: Mod de Banda Sonora de Nintendo DS (Issue #12)

Plan técnico para implementar el **Issue #12 (*Choice of Music*)** como un **mod opcional no destructivo** que permite alternar entre la banda sonora original de consola (PS3) y la banda sonora de la versión de **Nintendo DS** extraída directamente de la ROM local del usuario (`Ds-Mod/*.nds`), utilizando como referencia exacta las tablas de escenas y decodificación CRI ADX v4 / Nitro SDAT de la decompilación nativa [`tylzars/bakubrawlers`](https://github.com/tylzars/bakubrawlers).

---

## 1. Objetivo

Permitir que el jugador genere o cargue un paquete de música en `mods/ds_music/` a partir de su propia ROM de Nintendo DS y active o desactive la banda sonora de DS desde `player.ini`, `BakuganLauncher.exe` y `recomplauncher.json`, sin alterar los archivos originales de `PS3_GAME/USRDIR/SOUND/` ni introducir latencia en el camino crítico de audio/render.

---

## 2. Estado actual verificado (evidencia técnica)

### 2.1. Arquitectura de música en PS3 (`USRDIR/SOUND/*.PAST`)
- **Contenedor `SNDP` (`.PAST`) de 48 bytes (`0x30` B) + PCM crudo:**
  - `0x00..0x03`: Magic `"SNDP"` (`53 4E 44 50`).
  - `0x04..0x07`: `u32 BE = 0`.
  - `0x08..0x0B`: `u32 BE = 1` (formato PCM lineal sin comprimir).
  - `0x0C..0x0D`: `u16 BE` canales (`2` estéreo en BGM/jingles, `1` mono en `B_POWBTL.PAST`).
  - `0x0E..0x0F`: `u16 BE` bits por muestra (`16`).
  - `0x10..0x13`: `u32 BE` frecuencia de muestreo (`44100` Hz = `0x0000AC44`).
  - `0x14..0x17`: `u32 BE` `data_bytes` (`file_size - 0x30`).
  - `0x18..0x1B`: `u32 BE` `loop_start_bytes` (offset de inicio del bucle en bytes desde `0x30`; `0` si no tiene bucle).
  - `0x1C..0x1F`: `u32 BE` `loop_length_bytes` (longitud del tramo en bucle; `loop_start_bytes + loop_length_bytes == data_bytes`, o `0` en jingles sin bucle).
  - `0x20..0x2F`: `16` bytes a `0`.
  - `0x30..EOF`: muestras **PCM `int16` little-endian** intercaladas (`L, R`).
- **Tabla de pistas `SETABLE.BIN`:** archivo `PAR\x02` con tres subarchivos (`setable_.bin`, `bgmtable.bin` en `0x3F80`, `sndparam.bin` en `0x8B80`). `bgmtable.bin` contiene exclusivamente nombres de 16 bytes terminados en `\0` (sin tamaños ni duraciones hardcodeadas), por lo que el motor de PS3 lee tamaño y puntos de bucle directamente de la cabecera `SNDP` de cada `.PAST` al abrirlo por `cellFs` / `sys_fs`.
- **Por qué en consola el menú "solo suena parcialmente" (detalle clave del Issue #12):** en PS3 existen **dos** pistas de menú: `B_MENU_I.PAST` (`20.78 s`, sub-bucle corto de introducción/espera) y `B_MENU.PAST` (`178.54 s`, tema completo en submenús). En Nintendo DS (`TitleScene.cpp`, `OptionScene.cpp`, `ArenaWindowScene.cpp`), **todos** los menús llaman a `FrameTask::Get().StartChannel(0, 0x10)` (`cridata/bgm0160.adx`, bucle completo de `71.71 s`). Al reemplazar tanto `B_MENU_I.PAST` como `B_MENU.PAST` por `bgm0160.adx`, se corrige automáticamente el comportamiento que menciona el autor del issue.

### 2.2. Arquitectura de música en Nintendo DS (`Ds-Mod/*.nds` + `tylzars/bakubrawlers`)
La inspección directa de `Ds-Mod/Bakugan - Battle Brawlers (Europe) (En,Fr,De,Es,It,Nl,Sv) (Toys'R'Us).nds` (`Code='B6RZ'`) y del código fuente de `tylzars/bakubrawlers` (`FrameTask.cpp`, `cri_adx_hdrparse.c`, `SoundManager.cpp`, `*Scene.cpp`, `BattlePlayerList.cpp`, `BattleResult.cpp`) confirma que:
1. **27 pistas BGM/jingles en streaming CRI ADX v4** viven fuera de `SDAT`, en NitroFS bajo `cridata/bgm0000.adx` .. `cridata/bgm0260.adx` (estéreo, `24546 Hz`, bloques ADPCM de `18 B` -> `32` muestras por canal, `enc_type = 3`, `version = 4`).
   - En `cri_adx_hdrparse.c` (`CriHdrParse`), para `version == 4`, la estructura de bucle comienza en `0x20` (`pad16`, `na = loop_count` en `0x22`, y `CriHdrA` en `0x24..0x37` con `loop_start_sample` en `0x28` y `loop_end_sample` en `0x30`). `bgm0000`..`bgm0230` tienen `loop = 1` con puntos de bucle exactos a nivel de muestra; `bgm0240`..`bgm0260` son jingles sin bucle.
2. **2 secuencias sintetizadas Nitro (`Snd/sound_data.sdat`)** gestionadas por `SoundManager::LoadAndStartSeq`:
   - `SEQ[0]` = `SEQ_BTL_BGM` (`BNK_BGM_BATTLE` + `WARC_BTL_BGM`, minijuego/batalla corta).
   - `SEQ[1]` = `SEQ_BGM_TUTORIAL` (`BNK_BGM_TUTORIAL` + `WARC_BGM_TUTRIAL`, usada en `TutorialScene.cpp` y fases de tutorial de `BattlePlayerList.cpp` -> equivale a `B_TUTO.PAST` / `B_HIKAE.PAST`).

### 2.3. Mapa de correspondencia verificado DS -> PS3

| ID `StartChannel(0, id)` | Archivo DS | Duración / Bucle DS | Escena verificada en `bakubrawlers` | Archivo(s) PS3 destino (`.PAST`) |
|---:|---|---|---|---|
| `0x00` (`0`) | `cridata/bgm0000.adx` | `87.36 s` (`1.14..87.36 s`) | `sFrameTaskIds[1]` (Arena atributo 1) | `B_BN_FI.PAST` *(ver verificación de arenas en Hito 2)* |
| `0x01` (`1`) | `cridata/bgm0010.adx` | `85.22 s` (`1.73..85.22 s`) | `sFrameTaskIds[7]` (Arena atributo 7) | `B_BN_ST.PAST` / `B_BN_TOY.PAST` *(ver Hito 2)* |
| `0x02` (`2`) | `cridata/bgm0020.adx` | `81.47 s` (`1.46..81.47 s`) | `sFrameTaskIds[5]` (Arena atributo 5) | `B_BN_HI.PAST` *(ver Hito 2)* |
| `0x03` (`3`) | `cridata/bgm0030.adx` | `85.06 s` (`1.87..85.06 s`) | `BattlePlayerList` (`mLastBattle` — jefe final) | `B_BN_LA.PAST` |
| `0x04` (`4`) | `cridata/bgm0040.adx` | `89.00 s` (`1.00..89.00 s`) | `sFrameTaskIds[4]` (Arena atributo 4) | `B_BN_YA.PAST` *(ver Hito 2)* |
| `0x05` (`5`) | `cridata/bgm0050.adx` | `89.34 s` (`1.07..89.34 s`) | `BattlePlayerList` (Batalla torneo / rival) | `B_BN_TO.PAST` |
| `0x06` (`6`) | `cridata/bgm0060.adx` | `83.22 s` (`1.03..83.22 s`) | `sFrameTaskIds[0]` (Arena estándar / campo 0) | `B_BN_EA.PAST` / `B_BN_ST.PAST` *(ver Hito 2)* |
| `0x07` (`7`) | `cridata/bgm0070.adx` | `94.90 s` (`1.80..94.90 s`) | `BattlePlayerList` (`mUnk_42 == 9` — Marduk/Vladitor/Naga) | `B_BN_UT.PAST` |
| `0x08` (`8`) | `cridata/bgm0080.adx` | `81.25 s` (`1.25..81.25 s`) | `sFrameTaskIds[2]` (Arena atributo 2) | `B_BN_WA.PAST` *(ver Hito 2)* |
| `0x09` (`9`) | `cridata/bgm0090.adx` | `98.42 s` (`2.44..98.42 s`) | `sFrameTaskIds[3]` (Arena atributo 3) | `B_BN_WI.PAST` *(ver Hito 2)* |
| `0x0A` (`10`) | `cridata/bgm0100.adx` | `93.41 s` (`1.97..93.41 s`) | `sFrameTaskIds[6]` / `mUnk_8a_4` (Doom / especial) | `B_BN_TOY.PAST` / `B_B_BAKU.PAST` *(ver Hito 2)* |
| `0x0B..0x0E` | `cridata/bgm0110..0140.adx` | `13.2..39.9 s` (con bucle) | `ScriptPlayer` (`mChannel0FrameTaskId`: eventos/historia/sub-batallas) | `B_B_CON.PAST`, `B_BB_LAS.PAST`, `B_BB_END.PAST`, `B_BB_LAE.PAST` *(ver Hito 2)* |
| `0x0F` (`15`) | `cridata/bgm0150.adx` | `92.73 s` (`0.01..92.73 s`) | `CreditsScene.cpp` | `B_S_END.PAST` |
| `0x10` (`16`) | `cridata/bgm0160.adx` | `71.71 s` (`1.46..71.71 s`) | `TitleScene`, `OptionScene`, `ArenaWindowScene` | **`B_MENU.PAST` y `B_MENU_I.PAST`** |
| `0x11` (`17`) | `cridata/bgm0170.adx` | `15.79 s` (`1.59..15.79 s`) | `BattleResult.cpp` | `B_RESULT.PAST` |
| `0x12` (`18`) | `cridata/bgm0180.adx` | `82.62 s` (`1.98..82.62 s`) | `MapScene.cpp` | `B_S_MAP.PAST` |
| `0x13` (`19`) | `cridata/bgm0190.adx` | `67.70 s` (`0.92..67.70 s`) | `MyroomScene.cpp` | `B_MYROOM.PAST` |
| `0x14` (`20`) | `cridata/bgm0200.adx` | `55.74 s` (`1.19..55.74 s`) | `ParkScene.cpp` | `B_S_PARK.PAST` |
| `0x15` (`21`) | `cridata/bgm0210.adx` | `52.49 s` (`0.89..52.49 s`) | `TournamentScene.cpp` | `B_HIKAE.PAST` |
| `0x16` (`22`) | `cridata/bgm0220.adx` | `51.47 s` (`2.48..51.47 s`) | `StoreScene.cpp` | `B_S_SHOP.PAST` |
| `0x17` (`23`) | `cridata/bgm0230.adx` | `23.65 s` (`1.05..23.65 s`) | `TitleScene.cpp` (pantalla de título inicial) | `B_TITLE.PAST` |
| `0x18` (`24`) | `cridata/bgm0240.adx` | `2.72 s` (sin bucle) | Jingle corto (entrada batalla / sub-evento) | `J_B_ENT.PAST` *(ver Hito 2)* |
| `0x19` (`25`) | `cridata/bgm0250.adx` | `4.57 s` (sin bucle) | `BattleResult.cpp` (derrota; PS3 `J_LOSE` = `4.57 s` exactos) | `J_LOSE.PAST` |
| `0x1A` (`26`) | `cridata/bgm0260.adx` | `6.42 s` (sin bucle) | `BattleResult.cpp` (victoria; PS3 `J_WIN` = `6.42 s` exactos) | `J_WIN.PAST` |
| `SDAT SEQ[1]` | `SEQ_BGM_TUTORIAL` | Secuencia SSEQ | `TutorialScene.cpp`, `BattlePlayerList.cpp` | `B_TUTO.PAST` (opcional en el constructor del mod) |

*(Nota: la coincidencia al centésimo de segundo en `StoreScene` `51.47 s`, `J_LOSE` `4.57 s` y `J_WIN` `6.42 s` confirma que ambos juegos comparten másteres base, con bucles recortados o remezclados en DS).*

---

## 3. Estado final deseado y arquitectura del mod

1. **Herramienta offline `tools/build_ds_music_mod.py` (BYO-ROM, cero assets con copyright en el repo):**
   - Lee directamente la ROM `.nds` del usuario (por ejemplo desde `Ds-Mod/*.nds` o `--rom <ruta>`).
   - Extrae `cridata/bgm0000.adx` .. `cridata/bgm0260.adx` desde NitroFS (FNT/FAT) sin dependencias propietarias.
   - Decodifica CRI ADX v4 usando los coeficientes exactos del filtro IIR de 2.º orden de `libs/cri/src/cri_adx_dec.c` / `cri_adx_hdr.c` de `tylzars/bakubrawlers` (`cutoff = 500 Hz`, `24546 Hz`).
   - Remuestrea de `24546 Hz` a `44100 Hz` con interpolación sinc/polifásica limpia (evitando aliasing metálico) y normaliza ganancia/LUFS frente al `.PAST` original de PS3 para evitar el sonido "fino o bajo" mencionado por Mauryln en el Issue #12, ofreciendo `--profile clean` (por defecto: remuestreo sinc + suavizado suave de agudos de cuantización ADPCM + ajuste de nivel al `.PAST` original) y `--profile raw` (sonido retro DS directo).
   - Calcula `loop_start_bytes` y `loop_length_bytes` alineados a frame estéreo de 4 bytes (`round(sample * 44100 / 24546) * 4`) con micro-crossfade opcional de 32 muestras en la costura del bucle para garantizar clic cero, y escribe archivos `.PAST` (`SNDP`) válidos en `mods/ds_music/` más un `manifest.json`.
   - Opcionalmente sintetiza `SEQ_BGM_TUTORIAL` (`B_TUTO.PAST`) y `SEQ_BTL_BGM` (`B_POWBTL.PAST`) desde `Snd/sound_data.sdat` (intérprete SSEQ/SWAV ligero en Python).
2. **Redirección VFS limpia en runtime (`d00_fs_bridge.cpp`):**
   - Sin tocar `ps3recomp-src/` ni modificar `PS3_GAME/USRDIR/SOUND/`: cuando el mod está activo (`PS3_DS_MUSIC=1` / `[Audio] DsMusic=1`), el wrapper `cellFsOpen` y `cellFsStat` ya existente en `bakugan-recomp/d00_fs_bridge.cpp` intercepta rutas que apunten a `USRDIR/SOUND/<NOMBRE>.PAST` (case-insensitive, solo lectura) y, si `<ds_music_dir>/<NOMBRE>.PAST` existe, redirige la apertura al archivo del mod en disco antes de delegar en `cellFsOpen` upstream.
   - Si el juego también usa `sys_fs_open` (syscall lv2) para algún stream, verificarlo en el Hito 3; como el archivo redirigido es un `.PAST` real en el filesystem del host, `cellFsRead`, `cellFsLseek`, `cellFsFstat` y `cellFsAioRead` funcionan de forma nativa sin buffers virtuales en RAM ni sobrecoste en `frame_clock` o `audio_mix`.
3. **Integración en configuración y launchers (`player.ini`, `BakuganLauncher.exe`, `recomplauncher.json`):**
   - Ajuste `[Audio] DsMusic=0|1` en `player.ini` (`0` por defecto: música original de PS3; `1`: música de DS si `mods/ds_music/` está instalado, con fallback transparente al `.PAST` original pista por pista si falta algún archivo).
   - Resolución automática de carpeta siguiendo el estándar de `RECOMPLAUNCHER.md`:
     1. `PS3_DS_MUSIC_DIR` (override de diagnóstico).
     2. `{RECOMPLAUNCHER_DATA}/mods/ds_music` (bajo RecompLauncher).
     3. `%LOCALAPPDATA%\BakuganRecomp\mods\ds_music` y `<exe_dir>/mods/ds_music` (standalone).
   - Selector en `BakuganLauncher.exe` (ES: `Banda sonora: Original (PS3) / Nintendo DS` | EN: `Soundtrack: Original (PS3) / Nintendo DS`) + sincronización obligatoria en `recomplauncher.json`.

---

## 4. Alcance y Fuera de alcance (Non-goals)

### Alcance
- Extracción y conversión determinista de BGM/jingles desde una ROM `.nds` de *Bakugan: Battle Brawlers* (EU/US) a `.PAST` (`SNDP` 44.1 kHz PCM16 LE).
- Cobertura de pistas de menú (incluyendo la unificación `B_MENU_I.PAST` + `B_MENU.PAST` descrita en el Issue #12), mapa, tienda, parque, Mi Habitación, torneo, resultados, créditos, título, arenas de combate y jingles de victoria/derrota.
- Redirección VFS no destructiva por archivo `.PAST`, conmutador en `player.ini`, `BakuganLauncher.exe` y `recomplauncher.json`.
- Compatibilidad con PAL (`BLES00758`) y NTSC-U (`BLUS30356`).

### Fuera de alcance (Non-goals)
- **No** reemplazar voces dobladas (`SOUND/<LANG>/VCM*.PAST`, `VCP*.PAST`, `GV_*.PAS`), voces de cinemáticas (`VMC*.PAST`), sonidos ambientales (`AMB_*.PAST`) ni efectos SFX (`SEDATA.PAS`, `G_*.PAS`).
- **No** incluir la ROM `.nds` ni archivos `.adx`/`.PAST` generados dentro de Git ni en releases del repositorio del port.
- **No** comentar ni responder en el Issue #12 de GitHub (restricción explícita del usuario).
- **No** modificar `bakugan-recomp/recompiled/`, `bakugan-recomp/spu/` ni resetear/parchear `ps3recomp-src/`.

---

## 5. Restricciones y supuestos

- **Guardrails del proyecto (`AGENTS.md`):**
  - Mantener `player.ini` compatible con `KEYMAP_VERSION = 3` (sin alterar bindings existentes).
  - Mantener `recomplauncher.json` sincronizado con cualquier clave nueva de `player.ini` (`RECOMPLAUNCHER.md` regla #1) y respetar el aislamiento en `{data}/mods/ds_music` (`RECOMPLAUNCHER.md` reglas #2 y #6).
  - Al redirigir logs durante pruebas, fijar siempre `PS3_VERBOSE=0`.
  - **Prohibido ejecutar el juego en `WinSta0` o sesiones ocultas:** toda validación interactiva/audible del juego se realiza en el escritorio visible del usuario (`BakuganBrawlers.cmd` / `BakuganLauncher.exe`), cerrando siempre con `Alt+F4` o `CloseMainWindow()`.
- **Workspace objetivo:** la ROM se encuentra en `C:\Users\Varelis\Proyects\ps3recomp-performance\Ds-Mod\`; la implementación puede aplicarse en el árbol de trabajo que el usuario indique (`ps3recomp-performance` o `ps3recomp`, ambos comparten la misma arquitectura de `d00_fs_bridge.cpp`, `player_config.*`, `launcher.cpp` y `recomplauncher.json`).

---

## 6. Componentes afectados

- `docs/PLAN_DS_MUSIC_MOD.md` (este documento de plan)
- `tools/build_ds_music_mod.py` (nuevo constructor offline del mod desde ROM `.nds`)
- `tools/test_ds_music_mod.py` (nuevo test unitario ligero de parser NitroFS + decodificador ADX v4 + generador `SNDP` `.PAST`)
- `bakugan-recomp/ds_music_mod.h` (resolución de rutas `mods/ds_music`, estado `PS3_DS_MUSIC` y validación rápida de cabecera `SNDP`)
- `bakugan-recomp/d00_fs_bridge.cpp` (redirección read-only de `USRDIR/SOUND/<track>.PAST` en `cellFsOpen` / `cellFsStat`)
- `bakugan-recomp/player_config.h` y `bakugan-recomp/player_config.cpp` (`bool ds_music = false`, clave `[Audio] DsMusic=0|1`, variable `PS3_DS_MUSIC`)
- `bakugan-recomp/main.cpp` (propagación de `cfg.ds_music` -> `PS3_DS_MUSIC` e inicialización del bridge de sonido antes de `ppu_fs_register()`)
- `bakugan-recomp/launcher.cpp` (selector/checkbox bilingüe ES/EN para la banda sonora DS y aviso si falta `mods/ds_music`, análogo a `hd_textures`)
- `recomplauncher.json` (clave `Audio/DsMusic` en `config[0].new` y entrada `ds_music` en `settings`)
- `docs/LAUNCHER.md` y `docs/RECOMPLAUNCHER.md` (documentación de uso del mod y generación desde ROM)

---

## 7. Hitos de ejecución

### Hito 1: Documentación inicial y verificación 1:1 del mapa de pistas DS <-> PS3

**Objetivo:** Dejar cerrado el contrato del plan en el repositorio y confirmar por comparación acústica/espectral automática las correspondencias de las arenas (`bgm0000`..`bgm0140` y `bgm0240`) frente a los `.PAST` de PS3 (`B_BN_*.PAST`, `B_B_*.PAST`, `B_BB_*.PAST`, `J_*.PAST`).

**Archivos afectados:**
- `docs/PLAN_DS_MUSIC_MOD.md`
- Script de verificación puntual (sin escribir fuera del directorio temporal de diagnóstico) sobre `Ds-Mod/*.nds` y `game/PS3_GAME/USRDIR/SOUND/*.PAST`.

**Pasos concretos:**
1. Decodificar en memoria los primeros `30 s` de `bgm0000`..`bgm0260` de la ROM en `Ds-Mod/` y correlacionar sus perfiles de croma/tempo contra los `33` archivos `B_*.PAST` / `J_*.PAST` de PS3.
2. Confirmar el mapeo exacto de las 8 arenas (`sFrameTaskIds[8] = {6, 0, 8, 9, 4, 2, 10, 1}` en `BattlePlayerList.cpp`, donde los IDs de campo de DS corresponden a Standard, Pyrus, Aquos, Ventus, Darkus, Haos, Subterra/Doom, etc.) y de `bgm0110`..`bgm0140` (`ScriptPlayer` eventos/sub-batallas).
3. Actualizar la tabla de mapeo definitivo en `docs/PLAN_DS_MUSIC_MOD.md` sin dejar ninguna pista ambigua.

**Validación ligera:**
- Tabla completa `DS -> PS3` verificada con puntuación de similitud cromática (`chroma cosine similarity`) por par de pistas y revisión de puntos de bucle (`loop_start < loop_end <= total_samples`).

**Criterio de salida:**
- Mapa `DS -> PS3` 100 % cerrado y documentado en `docs/PLAN_DS_MUSIC_MOD.md`.

---

### Hito 2: Constructor offline del mod (`tools/build_ds_music_mod.py`) y pruebas de formato

**Objetivo:** Construir el generador Python autocontenido que convierte la ROM `.nds` del usuario en un directorio `mods/ds_music/` lleno de archivos `.PAST` (`SNDP` 44100 Hz, 16-bit LE, con bucles exactos y sonoridad equilibrada respecto a PS3).

**Archivos afectados:**
- `tools/build_ds_music_mod.py`
- `tools/test_ds_music_mod.py`

**Pasos concretos:**
1. Implementar en `tools/build_ds_music_mod.py`:
   - Lector NitroFS (cabecera `.nds` `0x40..0x4F`, tablas FNT/FAT, verificación de código de juego `B6R*` EU/US).
   - Parser `CriHdrParse` para CRI ADX v3/v4 fiel a `tylzars/bakubrawlers/libs/cri/src/cri_adx_hdrparse.c` y decodificador ADPCM fiel a `cri_adx_dec.c` (coeficientes de filtro high-pass calculados a partir de `hp_cutoff = 500` y `sample_rate = 24546`).
   - Etapa de remuestreo `24546 Hz -> 44100 Hz` y acondicionamiento de audio:
     - `--profile clean` (por defecto): interpolación sinc con ventana Kaiser + igualación RMS/pico con headroom de `-1.0 dBFS` tomando como referencia opcional `game/PS3_GAME/USRDIR/SOUND/` + crossfade de 32 muestras en el punto de bucle.
     - `--profile raw`: remuestreo directo sin ajuste tonal para quien prefiera el timbre crudo de DS.
   - Escritor `SNDP` (`.PAST`): cabecera big-endian de `0x30` bytes (`magic="SNDP"`, `codec=1`, `channels`, `bits=16`, `rate=44100`, `data_bytes`, `loop_start_bytes`, `loop_length_bytes` múltiplos exactos de `channels * 2`), payload PCM `int16` little-endian y duplicación de `bgm0160.adx` hacia `B_MENU.PAST` y `B_MENU_I.PAST`.
   - Soporte opcional (`--include-sdat-seq`, activado por defecto si `Snd/sound_data.sdat` está presente) para renderizar `SEQ_BGM_TUTORIAL` -> `B_TUTO.PAST`.
   - Emisión de `mods/ds_music/manifest.json` (hash SHA-256 de la ROM origen, perfil usado, lista de `.PAST` generados, duraciones y puntos de bucle).
2. Crear `tools/test_ds_music_mod.py` con fixtures sintéticos en memoria (bloque ADX v4 con bucle conocido -> verificación de decodificación PCM, invariante `loop_start_bytes + loop_length_bytes == data_bytes`, alineación a 4 bytes y cabecera `SNDP` idéntica byte a byte en estructura a los `.PAST` originales de PS3).
3. Ejecutar el constructor contra la ROM en `C:\Users\Varelis\Proyects\ps3recomp-performance\Ds-Mod\` generando el paquete local de prueba en `mods/ds_music/` (ignorado por Git).

**Validación ligera:**
- `python tools/test_ds_music_mod.py`
- `python -m compileall -q tools`
- Verificación automática sobre los `.PAST` generados en `mods/ds_music/`: `file_size - 48 == data_bytes`, sin clipping (`max |sample| <= 32767`), sin NaN/silencio total, y salto de amplitud en la frontera de bucle (`end -> loop_start`) dentro de umbral suave.

**Criterio de salida:**
- `mods/ds_music/` generado desde la ROM de `Ds-Mod/`, todos los invariantes `SNDP` validados y `test_ds_music_mod.py` en verde.

---

### Hito 3: Redirección VFS no destructiva en el runtime (`ds_music_mod.h` + `d00_fs_bridge.cpp`)

**Objetivo:** Permitir que el ejecutable del port cargue cualquier `.PAST` presente en `mods/ds_music/` en lugar del archivo original de `USRDIR/SOUND/` cuando el mod está habilitado, con coste cero por cuadro y fallback limpio pista por pista.

**Archivos afectados:**
- `bakugan-recomp/ds_music_mod.h`
- `bakugan-recomp/d00_fs_bridge.cpp`
- `bakugan-recomp/main.cpp`

**Pasos concretos:**
1. Crear `bakugan-recomp/ds_music_mod.h`:
   - `is_ds_music_enabled()`: lee `PS3_DS_MUSIC` (`0` por defecto; `1`/`on`/`true` activa el mod).
   - `resolve_ds_music_dir(vfs_root)`: busca en orden `PS3_DS_MUSIC_DIR`, `{RECOMPLAUNCHER_DATA}/mods/ds_music`, `%LOCALAPPDATA%\BakuganRecomp\mods\ds_music`, `<exe_dir>/mods/ds_music` y `<vfs_root>/../mods/ds_music`.
   - Tabla en memoria (`unordered_map<string, string>` inicializada una sola vez al arrancar) que indexa en mayúsculas los `.PAST` válidos encontrados en `ds_music_dir` (comprobando tamaño `>= 0x34` y magic `"SNDP"` para no romper el audio del juego si el usuario copia un archivo corrupto).
2. Integrar en `bakugan-recomp/d00_fs_bridge.cpp`:
   - Confirmar con una traza puntual (`PS3_VERBOSE=0`) si el motor de audio abre `USRDIR/SOUND/*.PAST` vía `cellFsOpen` (`ppu_fs.cpp`) o vía syscall `sys_fs_open`.
   - En `d00_cellFsOpen` y `d00_cellFsStat`: si `g_ds_music.active` y la ruta guest es de solo lectura bajo `SOUND/<archivo>.PAST` (sin subcarpeta de idioma `SOUND/ENGLISH/...`, protegiendo siempre las voces dobladas), resolver al path host de `mods/ds_music/<ARCHIVO>.PAST`, abrir/hacer `stat` directamente sobre ese `FILE*` real y registrar el `fd` en `g_files[fd]`.
   - Activar el registro de wrappers en `ppu_fs_register()` cuando `g_d00_overlay.active || g_portrait_fs.active || g_ds_music.active`.
   - *(Si y solo si el motor usa la syscall lv2 `sys_fs_open` además de `cellFsOpen`, registrar el hook equivalente sobre el handler de syscall 801/808 en `stubs.cpp` / `d00_fs_bridge.cpp` sin tocar `ps3recomp-src/`).*
3. En `bakugan-recomp/main.cpp`, inicializar `bakugan_install_ds_music_bridge(ppu_vfs_root)` junto a `bakugan_install_portrait_d00_bridge` e imprimir una única línea resumen en arranque: `[audio-mod] DS soundtrack active (%zu tracks from %s)`.

**Validación ligera:**
- Build incremental Release con `.\.venv\Scripts\ninja.exe -C bakugan-recomp\build`.
- Prueba unitaria C++ o verificación de resolución de rutas (`SOUND/b_menu.past` -> `mods/ds_music/B_MENU.PAST`, `SOUND/SPANISH/VCM0001.PAST` -> **no** interceptado, archivo ausente en mod -> fallback a `USRDIR/SOUND/`).

**Criterio de salida:**
- El runtime compila limpio en Release y redirige únicamente las pistas `.PAST` presentes en `mods/ds_music/` cuando `PS3_DS_MUSIC=1`.

---

### Hito 4: Configuración en `player.ini`, UI en `BakuganLauncher.exe`, `recomplauncher.json` y cierre documental

**Objetivo:** Exponer la opción al jugador en el launcher nativo y en RecompLauncher, validar todo el flujo sin regresiones y actualizar la documentación final.

**Archivos afectados:**
- `bakugan-recomp/player_config.h`
- `bakugan-recomp/player_config.cpp`
- `bakugan-recomp/main.cpp`
- `bakugan-recomp/launcher.cpp`
- `recomplauncher.json`
- `tools/tests/player_input_test.cpp`
- `docs/LAUNCHER.md`
- `docs/RECOMPLAUNCHER.md`

**Pasos concretos:**
1. **Persistencia en `player.ini` (`player_config.h/.cpp` y `main.cpp`):**
   - Añadir `bool ds_music = false;` en `player::Config` (manteniendo `KEYMAP_VERSION = 3`).
   - Leer y escribir `[Audio] DsMusic=0|1` en `player::load()` y `player::save()`.
   - En `player::apply_environment()` y `main.cpp`, exportar `PS3_DS_MUSIC=1` cuando `cfg.ds_music` sea `true` (respetando un `PS3_DS_MUSIC` explícito en entorno si `PS3_DEBUG=1`).
2. **Interfaz en `BakuganLauncher.exe` (`launcher.cpp`):**
   - Añadir el control bilingüe ES/EN (`Banda sonora Nintendo DS (mod)` / `Nintendo DS soundtrack (mod)`), siguiendo exactamente el patrón UX de `ID_HD_TEX`: si el usuario lo activa y la carpeta `mods/ds_music` no contiene pistas `.PAST`, mostrar aviso informativo indicando la ruta `mods\ds_music` y cómo generarlo desde su ROM con `tools/build_ds_music_mod.py`.
   - Conectarlo a `fill_controls()`, `read_controls()` e `ID_DEFAULTS`.
3. **Manifiesto `recomplauncher.json`:**
   - Añadir `"Audio/DsMusic": "0"` en `config[0].new`.
   - Añadir el setting `"id": "ds_music"` (`group: "Audio"`, choices `"Original (PS3)"` -> `"0"` y `"Nintendo DS (requires ds_music mod)"` -> `"1"`, `defaults: { "Audio/DsMusic": "0" }`).
4. **Documentación final y limpieza:**
   - Documentar `[Audio] DsMusic`, las rutas de `mods/ds_music` y el comando `python tools/build_ds_music_mod.py` en `docs/LAUNCHER.md` y `docs/RECOMPLAUNCHER.md`.
   - Reconciliar `docs/PLAN_DS_MUSIC_MOD.md` con el estado final implementado y verificar `git status` (asegurando que `Ds-Mod/`, `mods/ds_music/` y logs sigan fuera de Git).

**Validación ligera y aceptación final:**
- Compilar y ejecutar `PlayerInputTest.exe` (verificando `load`/`save` de `[Audio] DsMusic` sin resetear `keymap_version`).
- Validar `recomplauncher.json` contra `recomplauncher.schema.json`, y ejecutar `python -m compileall -q tools` y `python tools/test_repository_contract.py`.
- **Prueba interactiva en el escritorio físico del usuario** (pidiendo al usuario lanzar `BakuganBrawlers.cmd` o `BakuganLauncher.exe`, **nunca** en segundo plano/`WinSta0`):
  1. Con `DsMusic=0`: título, menú principal, cinemática y batalla suenan con la música original de PS3.
  2. Con `DsMusic=1`: pantalla de título (`bgm0230`), menú principal y submenús reproduciendo el loop completo de DS (`bgm0160` tanto en `B_MENU_I` como en `B_MENU`), tienda/Mi Habitación/mapa, combate en arena, jingles de victoria/derrota y voces/SFX intactos, sin clics al hacer loop ni caída de `187.5 bloques/s` en `cellAudio`.
  3. Cerrar normalmente con `Alt+F4` y confirmar que el proceso termina limpiamente.

**Criterio de salida:**
- Compilación Release limpia (`BakuganRecomp.exe` y `BakuganLauncher.exe`), tests de contrato/configuración pasando, documentación sincronizada y validación audible en escritorio confirmada.

---

## 8. Estrategia de validación resumida

| Capa | Prueba ligera | Qué demuestra |
|---|---|---|
| Conversión ROM -> `.PAST` | `python tools/test_ds_music_mod.py` | Decodificación ADX v4 exacta, cabecera `SNDP` válida y alineación de bucles a 4 B |
| Paquete generado real | Verificador integrado en `build_ds_music_mod.py --verify` | Sin clipping, sin silencio accidental y continuidad en la costura de loop |
| Configuración y manifiesto | `PlayerInputTest.exe` + `python tools/test_repository_contract.py` | `player.ini` v3 intacto y `recomplauncher.json` válido frente al esquema oficial |
| Juego en escritorio real | Prueba A/B (`DsMusic=0` vs `DsMusic=1`) desde `BakuganLauncher.exe` | Loops de menú corregidos (Issue #12), voces/SFX intactos, cierre limpio con `Alt+F4` |

---

## 9. Riesgos y preguntas abiertas

1. **Diferencia de timbre/volumen entre DS (`24546 Hz` ADPCM) y PS3 (`44100 Hz` PCM):**
   - *Riesgo:* tal como comentó Mauryln en el Issue #12, inyectar el ADX crudo sin acondicionar suena más apagado o con menor volumen frente a los SFX y voces de PS3.
   - *Mitigación:* el perfil por defecto `--profile clean` de `build_ds_music_mod.py` iguala la sonoridad integrada (RMS/LUFS con limitador de pico a `-1 dBFS`) contra cada `.PAST` homólogo de PS3 y usa interpolación sinc de alta calidad; además se conserva `--profile raw` para comparación A/B.
2. **Orden exacto de los 6 atributos en `sFrameTaskIds` (DS) frente a `B_BN_{FI,WI,WA,EA,YA,HI}.PAST` (PS3):**
   - *Riesgo:* los índices internos de atributo/escenario entre DS (`0..7`) y PS3 podrían permutar dos elementos (p. ej. Ventus/Subterra/Aquos).
   - *Mitigación:* el **Hito 1** cruza automáticamente por correlación cromática de audio cada `bgm0000..0100.adx` contra todos los `B_BN_*.PAST` de `game/PS3_GAME/USRDIR/SOUND/` antes de fijar la tabla definitiva, garantizando correspondencia musical 100 % exacta sin adivinar por nombre.
3. **Pistas exclusivas o compartidas (`B_TUTO.PAST`, `B_POWBTL.PAST`):**
   - *Riesgo:* en DS el tutorial usa `SEQ_BGM_TUTORIAL` dentro de `sound_data.sdat` en lugar de un `.adx`.
   - *Mitigación:* el redirigidor VFS hace fallback archivo por archivo al `.PAST` original si una pista no está en `mods/ds_music/`, por lo que el juego jamás queda mudo; y `build_ds_music_mod.py` puede exportar opcionalmente la secuencia `SDAT` o dejar el fallback limpio de PS3 si el usuario solo desea las pistas `ADX`.
