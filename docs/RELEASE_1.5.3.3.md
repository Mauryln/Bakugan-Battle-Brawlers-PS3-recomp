# Bakugan: Battle Brawlers Recomp — v1.5.3.3

> Jump to: [English](#english) · [Español](#español)

---

## English

A major stability, modding, and architecture update. **v1.5.3.3** introduces a native **in-process game plugin ABI** (`BakuganArena.dll` bundled inside the main package with zero remote injection), **silent event-driven autosaving with crash recovery notices**, full **Brazilian Portuguese (`pt-br`) support for both PAL and NTSC-U**, a refreshed **White Naga v1.3** mod with working Phase 2 attack VFX and SFX, a **decoupled native Female MC v1.1** mod, **GameBanana-ready remote mod catalog** management from Git (retiring Backblaze B2), and multiple controller, launcher, audio, and performance fixes.

### Showcase

**White Naga v1.3**
![White Naga v1.3](images/v1.5.3.3/white_naga_showcase.webp)
*Updated White Naga model with Phase 2 beam VFX timing fixed, matching SFX, and cleaned texture references.*

**Female MC v1.1**
![Female MC v1.1](images/v1.5.3.3/female_mc_showcase.webp)
*Standalone native GLB protagonist mod featuring customizable hair, headbands, outfits, makeup, and 137 voices.*

**Silent Autosave & Crash Recovery**
![Silent Autosave](images/v1.5.3.3/autosave_showcase.webp)
*Background saving triggered on key gameplay events with atomic writes, backups, and crash-recovery messaging.*

### What's New & Fixed

#### Mods, Plugin Architecture & Bundled Support
- **Native In-Process Game Plugin ABI v1 (`BakuganArena.dll`):**
  - Added `BAKUGAN_GAME_PLUGIN_API_VERSION 1u` (`bakugan_game_plugin_v1` / `BakuganGameHostApi`) loaded natively inside `BakuganRecomp.exe` and `BakuganRecomp-US.exe` via `LoadLibraryExW` + `GetProcAddress` prior to `ppu_fs_register()`.
  - Keeps launcher plugin ABI v1 (`bakugan_launcher_plugin_v1`) fully intact, so `BakuganThemes.dll` continues working without changes.
  - **Removed all remote process injection and IAT hooking** from `BakuganArena.dll` (`VirtualAllocEx`, `WriteProcessMemory`, `CreateRemoteThread`, `CreateProcessW` hook, and `VirtualQuery` VM scan). It now imports only standard `KERNEL32.dll`.
  - Bundled in the main ZIP at `payload/bundled_mods/arena_continua/` (opt-in: disabled by default unless installed or `ArenaContinua=1`, respecting `[Plugins] Disabled`). Updates installed under `%LOCALAPPDATA%\BakuganRecomp\mods\<id>\` automatically take priority over bundled copies.
  - Full coexistence with `female_mc`: `PS3_MOD_ARENA_DIR` mounts Arena overlays independently while `PS3_MOD_FEMALE_MC_DIR` remains scoped to `voices_only`.
- **Brazilian Portuguese (`pt_br` v1.3) — PAL + NTSC-U:**
  - Self-contained translation pack (`pal_only: false`, `min_port_version: "1.5.3.3"`) supporting both **PAL (`BLES00758`)** and **NTSC-U (`BLUS30356`)**.
  - Covers 211 banks / 242 PAA ranges, 19 UI banks, 191 cards, 26 scenes / 355 subtitle cues, original Font B (190 glyphs), and 803 voices / 908 dynamic voice cues.
  - Fixed the UTF-8 ASCII decoder bug in `pt_br_captions.h` that rendered normal ASCII characters as `?` in subtitles (`missing_glyphs == 0`).
  - Fixed NTSC-U linking in `native_char/mc_bridge.cpp` by guarding the 4 PAL-only symbols under `#if !BAKUGAN_REGION_IS_NTSCU`.
  - Credits and thanks to **placionda** (`https://www.youtube.com/@placionda`) for the `Bakugan_PTBR_RC2_Dev` translation project.
- **White Naga v1.3 (Phase 2 Attack VFX & SFX):**
  - Special thanks and full credit to **`@nsyds0096`** (Discord) for providing the White Naga model — without her, this mod would not have been possible.
  - Repackaged cleanly with `mod.json` and `.mod_version = 1.3` for reliable launcher installation and updates.
  - Fixed `tools/white_naga_vfx.py` to generate the beam clip from attack slot 6 (`4.0 s`, 121 frames) instead of slot 2 (`2.87 s`), ensuring the energy beam fires at `2.95 s` and the orb extinguishes cleanly (`orb_peak=1.24`, `beam_peak=1.30`), bundled with SFX (`5491.bin` + `5537.bin`).
  - Removed leftover Dragonoid texture names (only structural donor skeleton, shader, and sound-bank references remain).
- **Decoupled Native Female MC v1.1:**
  - Special thanks and full credit to **`@nsyds0096`** (Discord) for providing the outfit designs for the Female MC mod — without her, this mod would not have been possible.
  - Separated from the main installer ZIP (reducing the Windows archive by ~33 MB) and published as an updatable standalone mod (`female-mc-1.1`, 260 files: `character.json`, `body/base.glb`, 8 hairstyles, 5 headbands/caps, 6 tops/bottoms/shoes, textures, `ui_icons/`, and all 137 voices — 7 `gv_hero.pas` + 130 `VCM*.PAST`).
  - `pack_present()` now accepts native `mod.json` + `character.json` packages without requiring legacy `manifest.json` or `d00/2577.bin`.
  - `install_pack()` preserves existing files under `voices/` during updates when a newer pack omits them.
  - Main Release builds no longer copy `assets/female_mc/` alongside `BakuganRecomp.exe`.
  - Compatible with `arena_continua` (`enhanced`) enabled at the same time. (`pal_only: true`, requires `v1.5.3.3+`.)
- **Themes v1.1:**
  - Updated `BakuganThemes.dll` compiled with `/guard:cf`, `/utf-8`, and without `/CETCOMPAT`.

#### Silent Autosave & Crash Recovery
- **Event-Driven Background Autosaving (`autosave_flow.h`):**
  - Saves silently to the active profile with no screen fade, flicker, transition, or popup.
  - Uses a unified single-pending queue with 5 event triggers: `cutscene_enter`, `cutscene_exit` (`CCutSceneTask`, excluding pre-rendered video), `battle_win_bp` (real BP reward only), `shop_spend_bp` (completed purchases only), and `deck_changed` (real deck edits only).
  - Atomic writes (`MoveFileExW`) with prior good backup (`.bak`), `[flow]` diagnostics logging, `last_crash_flow.log`, and localized crash-recovery notices in 8 languages.

#### Remote Mod Catalog & GameBanana Transition
- **Git-Editable Catalog as Source of Truth:**
  - `BakuganLauncher.exe` fetches `catalog.json` from `Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/main/catalog.json`, accepts new remote mod entries dynamically, and keeps `builtin_catalog()` as an offline fallback.
  - **GameBanana Ready:** Supports `gamebanana_url` → `url` (GitHub Releases) → `fallback_urls`, allowing future migration to GameBanana directly from Git without recompiling the launcher.
  - WinHTTP follows up to 8 manual HTTPS redirects (`301`/`302`/`303`/`307`/`308`), blocks `http://` downgrades, rejects accidental `Content-Type: text/html` responses (such as queued moderation pages), validates final **SHA-256**, and falls back cleanly to the next mirror.
  - **Backblaze B2 retired:** `b2_url` is ignored and removed from catalog/packaging workflows.
  - Checks for updates to installed mods automatically on startup without blocking offline play, keeping `player.ini` and `savedata` intact.
  - Synchronized `builtin_catalog()` entries for `challenge_mode` (`v1.1`) and `alice_hal_g` (`size_mb: 21`).

#### Bug Fixes, Performance & Security
- **Controller Detection (`gamepad_devices.cpp`):** Added `gamecontrollerdb.txt` support, unmapped gamepad fallback, and IMU repeated-sample / pickup-recovery quarantine.
- **Saves Without Character Data:** Fixed selection handling when a save slot has no valid character (`savedata_validation.h`, `CBACharacterLoadTask`, `savedata_overlay.cpp`).
- **Linux Fix (Issue #27):** Integrated `AppRun` `no_descriptor_heap` and `output_upscale.hlsl` fixes from `test`.
- **Launcher UI:** Fixed layout overlap between the `Hard Difficulty` section and its Update button across English/Spanish and themes.
- **DS Music (`ds_music_mod.h`):** Fixed `player.ini` persistence upon installation, added `PS3_GAMEDATA_ROOT/mods/ds_music` lookup for portable/`--data` installs, cleared FD state on interception (`d00_fs_bridge.cpp`), enforced case-insensitive matching, and excluded `SOUND/<LANG>/VCM*`. All 24 `.PAST` tracks verified for loop integrity and zero clipping.
- **Performance & Rendering:** Improvements in `sys_timer.c` (QPC `wait_usleep_qpc`), `cellGcmSys.c` (`gcm_fifo_bulk` / `ps3_gp_*`), `rsx_d3d12_backend.c` (`native_packets`, optional DXC, 16x anisotropic filtering), and `frame_generation.cpp` (FSR 3.1 + `cellAudioHostStall`).
- **PE Security & Hygiene:** Removed `/CETCOMPAT` from `BakuganLauncher.exe`, `BakuganArena.dll`, and `BakuganThemes.dll`; added `/guard:cf` compile + link flags to both plugin DLLs and `/utf-8` to `BakuganThemes.dll`; added `VERSIONINFO 1.5.3.3` to `BakuganArena.dll`; aligned `BakuganSetup.exe` with `/filealign:4096` and `/baseaddress:0x140000000`; valid PE checksums and zero `RSDS/PDB` debug paths across binaries.

#### Updated Mods (v1.5.3.3 Catalog)

| Mod ID | Version | Tag | Size (bytes) | Notes | SHA-256 |
|---|---|---|---:|---|---|
| `pt_br` | `1.3` | `ptbr-1.3` | 33,590,324 | PAL + NTSC-U (`min: 1.5.3.3`), by placionda | `a65c3ff6f1cf25cf5ff7a6e4b3c0b01a8a31f86231eea8d50056fe64e14aa979` |
| `arena_continua` | `1.4` | `arena-enhancement-1.4` | 279,666 | In-process `targets: ["game"]` (`min: 1.5.3.3`), also bundled | `35e313d0e4c90f4ecade40306f961481efceca6dd8903dc3d27d0681780773dd` |
| `white_naga` | `1.3` | `white-naga-1.3` | 4,902,716 | Phase 2 beam VFX + SFX (`min: 1.5.3`), model by `@nsyds0096` (Discord) | `f2eac74f9914706ba64adb4b90f3df70f66b38f8b57ebb2386325ae661dcd6f7` |
| `female_mc` | `1.1` | `female-mc-1.1` | 51,556,624 | Standalone native GLB + 137 voices (`pal_only: true`, `min: 1.5.3.3`), outfits by `@nsyds0096` (Discord) | `29ed96c551aa4e1036537c18886846608b4ac55a0495707eebf99b686db7b5a3` |
| `themes` | `1.1` | `themes-1.1` | 54,462 | Rebuilt `BakuganThemes.dll` (`min: 1.5.3.2`) | `6536edc310185b3accf95701fb62922432545edf7d7136700f1413e61990d8af` |

> **Note for users upgrading from `v1.5.3.2` with `arena_continua` v1.3 installed:** Remove the old copy in `%LOCALAPPDATA%\BakuganRecomp\mods\arena_continua\` or update it to `v1.4` from the Mods tab so the launcher does not keep loading the legacy `targets: ["launcher"]` plugin instead of the new bundled in-process `BakuganArena.dll`.

### Verification & VirusTotal (`0/XX` on all 8 Windows artifacts)

| Artifact | Size (bytes) | PE Checksum | SHA-256 | VirusTotal |
|---|---:|---:|---|---|
| `BakuganRecomp.exe` | 60,882,944 | `0x3A11EC1` | `05e8d8761f735c28a0a78c9e5d79792f3879e9ecfd7debf8c32f705b077085ed` | [0/69](https://www.virustotal.com/gui/file/05e8d8761f735c28a0a78c9e5d79792f3879e9ecfd7debf8c32f705b077085ed) |
| `BakuganRecomp-US.exe` | 60,878,848 | `0x3A1352B` | `2d832365d9c8c8847d862c45b48e043a1dd17d6f9222a438901b136d9b96ee89` | [0/70](https://www.virustotal.com/gui/file/2d832365d9c8c8847d862c45b48e043a1dd17d6f9222a438901b136d9b96ee89) |
| `BakuganLauncher.exe` | 1,230,336 | `0x134514` | `46532f695cf756a64bb66504149fe33e9c532a65e494e7f4a6c36bc10542bbe7` | [0/70](https://www.virustotal.com/gui/file/46532f695cf756a64bb66504149fe33e9c532a65e494e7f4a6c36bc10542bbe7) |
| `BakuganArena.dll` *(in ZIP)* | 581,632 | `0x8F032` | `76cddca0e7ece420bcbd0e83cd3910b2facb015a045b79d896fa79386cc17e01` | [0/69](https://www.virustotal.com/gui/file/76cddca0e7ece420bcbd0e83cd3910b2facb015a045b79d896fa79386cc17e01) |
| `BakuganThemes.dll` | 104,448 | `0x1DE64` | `f803c78ae3102ee73d41fa636f3c2a6b6f12d65ade8cb8ff18bc1667ab835c9f` | [0/70](https://www.virustotal.com/gui/file/f803c78ae3102ee73d41fa636f3c2a6b6f12d65ade8cb8ff18bc1667ab835c9f) |
| `BakuganSetup.exe` | 86,016 | `0x17086` | `39daefeb46ffb6f96b0459820a74d869ea2848dca2824e81f9835ef4050deadd` | [0/63](https://www.virustotal.com/gui/file/39daefeb46ffb6f96b0459820a74d869ea2848dca2824e81f9835ef4050deadd) |
| `Uninstall.exe` | 34,816 | `0x8E24` | `a106ae2c71e0732e1b8a764abb0765fa52165ca4539c919cee86aa7b2d7f91a5` | [0/70](https://www.virustotal.com/gui/file/a106ae2c71e0732e1b8a764abb0765fa52165ca4539c919cee86aa7b2d7f91a5) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.3.3-win64.zip` | 124,994,016 | N/A | `db3e0bb13f673ecb89c5389730f17ce6a592c5897fed3ee5fd8346278da86351` | [0/63](https://www.virustotal.com/gui/file/db3e0bb13f673ecb89c5389730f17ce6a592c5897fed3ee5fd8346278da86351) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.3.3-x86_64.AppImage` | 114,600,440 | N/A | `74c9cb6c8220406cef6c7ba83be62ed6ab0412094807568140e771f52d094d89` | Linux AppImage |

---

## Español

Una actualización importante de estabilidad, arquitectura y mods. **v1.5.3.3** introduce un **ABI nativo de plugins en proceso** dentro del juego (`BakuganArena.dll` integrado en el paquete principal sin inyección remota), **autoguardado silencioso por eventos con aviso tras cierres inesperados**, soporte completo de **portugués brasileño (`pt-br`) para PAL y NTSC-U**, el nuevo mod **White Naga v1.3** con VFX y SFX de Fase 2 corregidos, **Female MC v1.1** desacoplado en su propio paquete actualizable, un **catálogo remoto editable desde Git preparado para GameBanana** (retirando Backblaze B2) y múltiples correcciones de mando, launcher, audio y rendimiento.

### Galería

**White Naga v1.3**
![White Naga v1.3](images/v1.5.3.3/white_naga_showcase.webp)
*Modelo actualizado de White Naga con el timing del rayo de Fase 2 corregido, SFX incluidos y nombres de texturas limpiados.*

**Female MC v1.1**
![Female MC v1.1](images/v1.5.3.3/female_mc_showcase.webp)
*Mod nativo GLB independiente con peinados, diademas, conjuntos, maquillaje personalizables y 137 voces.*

**Autoguardado silencioso y recuperación**
![Autoguardado silencioso](images/v1.5.3.3/autosave_showcase.webp)
*Guardado en segundo plano activado en eventos clave con escritura atómica, respaldo previo y aviso tras crash.*

### Novedades y correcciones

#### Mods, arquitectura de plugins y soporte integrado
- **ABI nativo de plugins en proceso v1 (`BakuganArena.dll`):**
  - Añadido `BAKUGAN_GAME_PLUGIN_API_VERSION 1u` (`bakugan_game_plugin_v1` / `BakuganGameHostApi`), cargado directamente dentro de `BakuganRecomp.exe` y `BakuganRecomp-US.exe` con `LoadLibraryExW` + `GetProcAddress` antes de `ppu_fs_register()`.
  - Conserva intacto el ABI v1 de plugins del launcher (`bakugan_launcher_plugin_v1`), manteniendo funcionando `BakuganThemes.dll` sin cambios.
  - **Eliminada por completo la inyección remota y los hooks IAT** en `BakuganArena.dll` (`VirtualAllocEx`, `WriteProcessMemory`, `CreateRemoteThread`, hook de `CreateProcessW` y escaneo `VirtualQuery`). Ahora solo importa `KERNEL32.dll` estándar.
  - Incluida en el ZIP principal en `payload/bundled_mods/arena_continua/` (activación opcional: desactivada por defecto salvo si se instaló o se usa `ArenaContinua=1`, respetando `[Plugins] Disabled`). Las actualizaciones en `%LOCALAPPDATA%\BakuganRecomp\mods\<id>\` tienen prioridad automática sobre la copia integrada.
  - Coexistencia total con `female_mc`: `PS3_MOD_ARENA_DIR` monta los overlays de Arena por separado mientras `PS3_MOD_FEMALE_MC_DIR` permanece limitado a `voices_only`.
- **Portugués brasileño (`pt_br` v1.3) — PAL + NTSC-U:**
  - Paquete de traducción autosuficiente (`pal_only: false`, `min_port_version: "1.5.3.3"`) compatible tanto con **PAL (`BLES00758`)** como con **NTSC-U (`BLUS30356`)**.
  - Incluye 211 bancos / 242 rangos PAA, 19 bancos de UI, 191 cartas, 26 escenas / 355 cues de subtítulos, Fuente B original (190 glifos) y 803 voces / 908 cues dinámicos.
  - Corregido el decodificador UTF-8 en `pt_br_captions.h` que mostraba caracteres ASCII como `?` en los subtítulos (`missing_glyphs == 0`).
  - Corregido el enlazado NTSC-U en `native_char/mc_bridge.cpp` protegiendo los 4 símbolos exclusivos de PAL bajo `#if !BAKUGAN_REGION_IS_NTSCU`.
  - Créditos y agradecimiento a **placionda** (`https://www.youtube.com/@placionda`) por el proyecto de traducción `Bakugan_PTBR_RC2_Dev`.
- **White Naga v1.3 (VFX y SFX de ataque Fase 2):**
  - Agradecimiento especial y créditos completos a **`@nsyds0096`** (Discord) por aportar el modelo de White Naga — sin ella esto no habría sido posible.
  - Reempaquetado limpio con `mod.json` y `.mod_version = 1.3` para instalación y actualización fiables desde el launcher.
  - Corregido `tools/white_naga_vfx.py` para tomar el slot 6 (`4.0 s`, 121 frames) en vez del slot 2 (`2.87 s`), logrando que el rayo dispare en `2.95 s` y el orbe se apague correctamente (`orb_peak=1.24`, `beam_peak=1.30`), junto con sus SFX (`5491.bin` + `5537.bin`).
  - Limpiados los nombres residuales de texturas de Dragonoid (solo quedan referencias estructurales del esqueleto donante, shader y banco de audio).
- **Female MC v1.1 desacoplado:**
  - Agradecimiento especial y créditos completos a **`@nsyds0096`** (Discord) por aportar los diseños de ropa del mod Female MC — sin ella esto no habría sido posible.
  - Separado del instalador principal (reduciendo el ZIP de Windows en ~33 MB) y publicado como mod independiente actualizable (`female-mc-1.1`, 260 archivos: `character.json`, `body/base.glb`, 8 peinados, 5 diademas/gorras, 6 tops/pantalones/zapatos, texturas, `ui_icons/` y las 137 voces — 7 `gv_hero.pas` + 130 `VCM*.PAST`).
  - `pack_present()` acepta paquetes nativos (`mod.json` + `character.json`) sin exigir `manifest.json` ni `d00/2577.bin`.
  - `install_pack()` conserva los archivos existentes de `voices/` en futuras actualizaciones si un paquete nuevo no los incluye.
  - Las compilaciones Release ya no copian `assets/female_mc/` junto a `BakuganRecomp.exe`.
  - Compatible con `arena_continua` (`enhanced`) activo simultáneamente. (`pal_only: true`, requiere `v1.5.3.3+`.)
- **Themes v1.1:**
  - `BakuganThemes.dll` recompilado con `/guard:cf`, `/utf-8` y sin `/CETCOMPAT`.

#### Autoguardado silencioso y recuperación ante crashes
- **Autoguardado por eventos en segundo plano (`autosave_flow.h`):**
  - Guarda de forma silenciosa en el perfil activo sin cambio de pantalla, fade, parpadeo ni ventanas emergentes.
  - Cola única con 5 disparadores: `cutscene_enter`, `cutscene_exit` (`CCutSceneTask`, excluyendo vídeo pre-renderizado), `battle_win_bp` (solo victorias con incremento real de BP), `shop_spend_bp` (solo compras completadas) y `deck_changed` (solo cambios reales de mazo).
  - Escritura atómica (`MoveFileExW`) con copia previa segura (`.bak`), registro `[flow]`, `last_crash_flow.log` y aviso localizado de recuperación en 8 idiomas.

#### Catálogo remoto y preparación para GameBanana
- **Catálogo editable desde Git como fuente principal:**
  - `BakuganLauncher.exe` lee `catalog.json` desde `Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/main/catalog.json`, acepta entradas nuevas añadidas en remoto y usa `builtin_catalog()` solo como respaldo offline.
  - **Listo para GameBanana:** Prioriza `gamebanana_url` → `url` (GitHub Releases) → `fallback_urls`, permitiendo migrar cada mod a GameBanana editando únicamente el JSON en Git sin recompilar el launcher.
  - WinHTTP sigue manualmente hasta 8 redirecciones HTTPS (`301`/`302`/`303`/`307`/`308`), bloquea downgrades a `http://`, descarta respuestas `Content-Type: text/html` (por ejemplo enlaces aún en moderación), verifica el **SHA-256** final y salta automáticamente al siguiente mirror.
  - **Backblaze B2 retirado:** `b2_url` se ignora y se eliminó del flujo de catálogo y empaquetado.
  - Comprobación automática de actualizaciones de mods instalados al iniciar, sin bloquear el arranque offline y preservando `player.ini` y `savedata`.
  - Sincronizado `builtin_catalog()` para `challenge_mode` (`v1.1`) y `alice_hal_g` (`size_mb: 21`).

#### Corrección de errores, rendimiento y seguridad
- **Detección de mando (`gamepad_devices.cpp`):** Añadido soporte `gamecontrollerdb.txt`, respaldo para mandos sin mapear y cuarentena IMU de muestras repetidas / recuperación al levantar el mando.
- **Guardados sin personaje:** Corregido el manejo al seleccionar un slot sin personaje válido (`savedata_validation.h`, `CBACharacterLoadTask`, `savedata_overlay.cpp`).
- **Fix de Linux (Issue #27):** Integrados los ajustes `no_descriptor_heap` en `AppRun` y `output_upscale.hlsl` desde `test`.
- **Interfaz del launcher:** Corregido el solape entre `Hard Difficulty` y su botón de actualizar en español, inglés y temas.
- **Música de DS (`ds_music_mod.h`):** Guardado automático en `player.ini` al instalar, búsqueda en `PS3_GAMEDATA_ROOT/mods/ds_music` para instalaciones portables/`--data`, limpieza del estado FD al interceptar (`d00_fs_bridge.cpp`), rutas sin distinción de mayúsculas y exclusión de `SOUND/<LANG>/VCM*`. Los 24 archivos `.PAST` verificados sin clipping y con loops correctos.
- **Rendimiento y renderizado:** Mejoras en `sys_timer.c` (QPC `wait_usleep_qpc`), `cellGcmSys.c` (`gcm_fifo_bulk` / `ps3_gp_*`), `rsx_d3d12_backend.c` (`native_packets`, DXC opcional y anisotrópico 16x) y `frame_generation.cpp` (FSR 3.1 + `cellAudioHostStall`).
- **Seguridad e higiene PE:** Retirado `/CETCOMPAT` de `BakuganLauncher.exe`, `BakuganArena.dll` y `BakuganThemes.dll`; añadido `/guard:cf` en compilación y enlace para ambas DLLs y `/utf-8` en `BakuganThemes.dll`; añadido `VERSIONINFO 1.5.3.3` en `BakuganArena.dll`; `BakuganSetup.exe` compilado con `/filealign:4096` y `/baseaddress:0x140000000`; checksums PE válidos y cero símbolos `RSDS/PDB`.

#### Mods actualizados (Catálogo v1.5.3.3)

| ID del mod | Versión | Tag | Tamaño (bytes) | Notas | SHA-256 |
|---|---|---|---:|---|---|
| `pt_br` | `1.3` | `ptbr-1.3` | 33,590,324 | PAL + NTSC-U (`min: 1.5.3.3`), por placionda | `a65c3ff6f1cf25cf5ff7a6e4b3c0b01a8a31f86231eea8d50056fe64e14aa979` |
| `arena_continua` | `1.4` | `arena-enhancement-1.4` | 279,666 | In-process `targets: ["game"]` (`min: 1.5.3.3`), también incluido en el ZIP | `35e313d0e4c90f4ecade40306f961481efceca6dd8903dc3d27d0681780773dd` |
| `white_naga` | `1.3` | `white-naga-1.3` | 4,902,716 | VFX de rayo Fase 2 + SFX (`min: 1.5.3`), modelo por `@nsyds0096` (Discord) | `f2eac74f9914706ba64adb4b90f3df70f66b38f8b57ebb2386325ae661dcd6f7` |
| `female_mc` | `1.1` | `female-mc-1.1` | 51,556,624 | GLB nativo independiente + 137 voces (`pal_only: true`, `min: 1.5.3.3`), ropa por `@nsyds0096` (Discord) | `29ed96c551aa4e1036537c18886846608b4ac55a0495707eebf99b686db7b5a3` |
| `themes` | `1.1` | `themes-1.1` | 54,462 | `BakuganThemes.dll` recompilado (`min: 1.5.3.2`) | `6536edc310185b3accf95701fb62922432545edf7d7136700f1413e61990d8af` |

> **Nota para usuarios que actualicen desde `v1.5.3.2` con `arena_continua` v1.3 instalado:** Elimina la copia anterior en `%LOCALAPPDATA%\BakuganRecomp\mods\arena_continua\` o actualízala a `v1.4` desde la pestaña Mods para evitar que el launcher siga cargando el plugin antiguo (`targets: ["launcher"]`) en lugar de la nueva `BakuganArena.dll` integrada en proceso.

### Verificación y VirusTotal (`0/XX` en los 8 artefactos de Windows)

| Artefacto | Tamaño (bytes) | Checksum PE | SHA-256 | VirusTotal |
|---|---:|---:|---|---|
| `BakuganRecomp.exe` | 60,882,944 | `0x3A11EC1` | `05e8d8761f735c28a0a78c9e5d79792f3879e9ecfd7debf8c32f705b077085ed` | [0/69](https://www.virustotal.com/gui/file/05e8d8761f735c28a0a78c9e5d79792f3879e9ecfd7debf8c32f705b077085ed) |
| `BakuganRecomp-US.exe` | 60,878,848 | `0x3A1352B` | `2d832365d9c8c8847d862c45b48e043a1dd17d6f9222a438901b136d9b96ee89` | [0/70](https://www.virustotal.com/gui/file/2d832365d9c8c8847d862c45b48e043a1dd17d6f9222a438901b136d9b96ee89) |
| `BakuganLauncher.exe` | 1,230,336 | `0x134514` | `46532f695cf756a64bb66504149fe33e9c532a65e494e7f4a6c36bc10542bbe7` | [0/70](https://www.virustotal.com/gui/file/46532f695cf756a64bb66504149fe33e9c532a65e494e7f4a6c36bc10542bbe7) |
| `BakuganArena.dll` *(en el ZIP)* | 581,632 | `0x8F032` | `76cddca0e7ece420bcbd0e83cd3910b2facb015a045b79d896fa79386cc17e01` | [0/69](https://www.virustotal.com/gui/file/76cddca0e7ece420bcbd0e83cd3910b2facb015a045b79d896fa79386cc17e01) |
| `BakuganThemes.dll` | 104,448 | `0x1DE64` | `f803c78ae3102ee73d41fa636f3c2a6b6f12d65ade8cb8ff18bc1667ab835c9f` | [0/70](https://www.virustotal.com/gui/file/f803c78ae3102ee73d41fa636f3c2a6b6f12d65ade8cb8ff18bc1667ab835c9f) |
| `BakuganSetup.exe` | 86,016 | `0x17086` | `39daefeb46ffb6f96b0459820a74d869ea2848dca2824e81f9835ef4050deadd` | [0/63](https://www.virustotal.com/gui/file/39daefeb46ffb6f96b0459820a74d869ea2848dca2824e81f9835ef4050deadd) |
| `Uninstall.exe` | 34,816 | `0x8E24` | `a106ae2c71e0732e1b8a764abb0765fa52165ca4539c919cee86aa7b2d7f91a5` | [0/70](https://www.virustotal.com/gui/file/a106ae2c71e0732e1b8a764abb0765fa52165ca4539c919cee86aa7b2d7f91a5) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.3.3-win64.zip` | 124,994,016 | N/A | `db3e0bb13f673ecb89c5389730f17ce6a592c5897fed3ee5fd8346278da86351` | [0/63](https://www.virustotal.com/gui/file/db3e0bb13f673ecb89c5389730f17ce6a592c5897fed3ee5fd8346278da86351) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.3.3-x86_64.AppImage` | 114,600,440 | N/A | `74c9cb6c8220406cef6c7ba83be62ed6ab0412094807568140e771f52d094d89` | AppImage Linux |
