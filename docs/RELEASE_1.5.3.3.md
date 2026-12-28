# Bakugan: Battle Brawlers Recomp — v1.5.3.3

## English

A stability, compatibility, and modding update bringing silent background autosave, controller detection and IMU recovery improvements, NTSC-U support for the Brazilian Portuguese (`pt-br`) translation, native modular character rendering for `female_mc`, Linux vkd3d fixes (Issue #27), and hardened Git/GameBanana mod downloads.

### What's New
- **Silent Background Autosave & Crash Recovery:**
  - Automatically saves progress in the background without fades or popups on cutscenes, battle wins (BP change), shop transactions, and debounced deck edits.
  - Uses atomic writes (`MoveFileExW`) with prior `.bak` protection and records crash flow diagnostics (`last_crash_flow.log`) with localized recovery notices.
- **Controller & Save Selection Fixes:**
  - Improved SDL3 gamepad discovery (`gamecontrollerdb.txt`, unmapped USB/DirectInput fallback) and automatic IMU quarantine/recovery on noisy sensors.
  - Fixed save-slot selection without a Story character so players can enter Battle Arena normally while keeping strict validation for Battle Arena character imports.
- **Linux (Issue #27):**
  - Default `VKD3D_CONFIG=no_descriptor_heap` with one-time stale pipeline cache cleanup and letterboxed 21:9 output shader fix.
- **Mods & Launcher Improvements:**
  - **PT-BR Translation v1.3 (`pt_br`):** Now supports both PAL (`BLES00758`) and NTSC-U (`BLUS30356`).
  - **Female Protagonist (`female_mc` v1.1):** Decoupled native GLB character pipeline; preserves installed voice streams on updates and coexists cleanly with `Arena Enhancement` (`PS3_MOD_ARENA_DIR`).
  - **Launcher:** Fixed visual overlap between `Hard Difficulty` and the Update button across languages/themes, added non-blocking mandatory auto-updates for installed mods (preserving `player.ini` and `savedata`), and hardened GameBanana/Git downloads (`fallback_urls`, HTTPS-only redirects, `text/html` rejection, SHA-256 verification).

### Verification & VirusTotal (`0` detections on all 8 Windows artifacts)

| Artifact | Size (bytes) | PE Checksum | SHA-256 | VirusTotal |
|---|---:|---:|---|---|
| `BakuganRecomp.exe` | 60,882,944 | `0x3A11EC1` | `05e8d8761f735c28a0a78c9e5d79792f3879e9ecfd7debf8c32f705b077085ed` | [0/69](https://www.virustotal.com/gui/file/05e8d8761f735c28a0a78c9e5d79792f3879e9ecfd7debf8c32f705b077085ed) |
| `BakuganRecomp-US.exe` | 60,878,848 | `0x3A1352B` | `2d832365d9c8c8847d862c45b48e043a1dd17d6f9222a438901b136d9b96ee89` | [0/70](https://www.virustotal.com/gui/file/2d832365d9c8c8847d862c45b48e043a1dd17d6f9222a438901b136d9b96ee89) |
| `BakuganLauncher.exe` | 1,230,336 | `0x134514` | `46532f695cf756a64bb66504149fe33e9c532a65e494e7f4a6c36bc10542bbe7` | [0/70](https://www.virustotal.com/gui/file/46532f695cf756a64bb66504149fe33e9c532a65e494e7f4a6c36bc10542bbe7) |
| `BakuganArena.dll` | 581,632 | `0x8F032` | `76cddca0e7ece420bcbd0e83cd3910b2facb015a045b79d896fa79386cc17e01` | [0/69](https://www.virustotal.com/gui/file/76cddca0e7ece420bcbd0e83cd3910b2facb015a045b79d896fa79386cc17e01) |
| `BakuganThemes.dll` | 104,448 | `0x1DE64` | `f803c78ae3102ee73d41fa636f3c2a6b6f12d65ade8cb8ff18bc1667ab835c9f` | [0/70](https://www.virustotal.com/gui/file/f803c78ae3102ee73d41fa636f3c2a6b6f12d65ade8cb8ff18bc1667ab835c9f) |
| `BakuganSetup.exe` | 86,016 | `0x17086` | `39daefeb46ffb6f96b0459820a74d869ea2848dca2824e81f9835ef4050deadd` | [0/63](https://www.virustotal.com/gui/file/39daefeb46ffb6f96b0459820a74d869ea2848dca2824e81f9835ef4050deadd) |
| `Uninstall.exe` | 34,816 | `0x8E24` | `a106ae2c71e0732e1b8a764abb0765fa52165ca4539c919cee86aa7b2d7f91a5` | [0/70](https://www.virustotal.com/gui/file/a106ae2c71e0732e1b8a764abb0765fa52165ca4539c919cee86aa7b2d7f91a5) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.3.3-win64.zip` | 124,994,016 | N/A | `db3e0bb13f673ecb89c5389730f17ce6a592c5897fed3ee5fd8346278da86351` | [0/63](https://www.virustotal.com/gui/file/db3e0bb13f673ecb89c5389730f17ce6a592c5897fed3ee5fd8346278da86351) |

---

## Español

Actualización centrada en estabilidad, compatibilidad y mods: autoguardado silencioso en segundo plano, mejoras de detección de mandos y recuperación de IMU, soporte NTSC-U para la traducción al portugués brasileño (`pt-br`), renderizado modular nativo para `female_mc`, correcciones de Linux/vkd3d (Issue #27) y descargas endurecidas desde Git/GameBanana.

### Novedades
- **Autoguardado silencioso y recuperación ante cierres inesperados:**
  - Guarda el progreso en segundo plano sin fundidos ni ventanas emergentes en cinemáticas, victorias de combate (BP), compras en tienda y cambios de mazo.
  - Escritura atómica (`MoveFileExW`) con respaldo `.bak` previo, registro de fallos (`last_crash_flow.log`) y aviso localizado en el siguiente arranque.
- **Correcciones de mandos y selección de partidas:**
  - Mejor detección de mandos en SDL3 (`gamecontrollerdb.txt`, respaldo para joysticks USB/DirectInput sin mapa) y cuarentena/recuperación automática del IMU.
  - Corregida la selección de partidas sin personaje de Historia para entrar a la Arena de batalla manteniendo la validación al importar personaje.
- **Linux (Issue #27):**
  - `VKD3D_CONFIG=no_descriptor_heap` por defecto con limpieza única de caché obsoleta y corrección del shader letterbox 21:9.
- **Mejoras en Mods y Launcher:**
  - **Traducción PT-BR v1.3 (`pt_br`):** Compatible con PAL (`BLES00758`) y NTSC-U (`BLUS30356`).
  - **Protagonista femenina (`female_mc` v1.1):** Pipeline nativo GLB desacoplado; conserva las voces instaladas al actualizar y coexiste con `Arena Enhancement` (`PS3_MOD_ARENA_DIR`).
  - **Launcher:** Corregido el solape visual de `Hard Difficulty` con el botón Actualizar en todos los idiomas y temas, actualización automática no bloqueante de mods instalados (preservando `player.ini` y `savedata`) y endurecimiento de descargas desde GameBanana/Git (`fallback_urls`, redirecciones HTTPS estrictas, rechazo de `text/html` y verificación SHA-256).

### Verificación y VirusTotal (`0` detecciones en los 8 artefactos de Windows)

| Artefacto | Tamaño (bytes) | Checksum PE | SHA-256 | VirusTotal |
|---|---:|---:|---|---|
| `BakuganRecomp.exe` | 60 882 944 | `0x3A11EC1` | `05e8d8761f735c28a0a78c9e5d79792f3879e9ecfd7debf8c32f705b077085ed` | [0/69](https://www.virustotal.com/gui/file/05e8d8761f735c28a0a78c9e5d79792f3879e9ecfd7debf8c32f705b077085ed) |
| `BakuganRecomp-US.exe` | 60 878 848 | `0x3A1352B` | `2d832365d9c8c8847d862c45b48e043a1dd17d6f9222a438901b136d9b96ee89` | [0/70](https://www.virustotal.com/gui/file/2d832365d9c8c8847d862c45b48e043a1dd17d6f9222a438901b136d9b96ee89) |
| `BakuganLauncher.exe` | 1 230 336 | `0x134514` | `46532f695cf756a64bb66504149fe33e9c532a65e494e7f4a6c36bc10542bbe7` | [0/70](https://www.virustotal.com/gui/file/46532f695cf756a64bb66504149fe33e9c532a65e494e7f4a6c36bc10542bbe7) |
| `BakuganArena.dll` | 581 632 | `0x8F032` | `76cddca0e7ece420bcbd0e83cd3910b2facb015a045b79d896fa79386cc17e01` | [0/69](https://www.virustotal.com/gui/file/76cddca0e7ece420bcbd0e83cd3910b2facb015a045b79d896fa79386cc17e01) |
| `BakuganThemes.dll` | 104 448 | `0x1DE64` | `f803c78ae3102ee73d41fa636f3c2a6b6f12d65ade8cb8ff18bc1667ab835c9f` | [0/70](https://www.virustotal.com/gui/file/f803c78ae3102ee73d41fa636f3c2a6b6f12d65ade8cb8ff18bc1667ab835c9f) |
| `BakuganSetup.exe` | 86 016 | `0x17086` | `39daefeb46ffb6f96b0459820a74d869ea2848dca2824e81f9835ef4050deadd` | [0/63](https://www.virustotal.com/gui/file/39daefeb46ffb6f96b0459820a74d869ea2848dca2824e81f9835ef4050deadd) |
| `Uninstall.exe` | 34 816 | `0x8E24` | `a106ae2c71e0732e1b8a764abb0765fa52165ca4539c919cee86aa7b2d7f91a5` | [0/70](https://www.virustotal.com/gui/file/a106ae2c71e0732e1b8a764abb0765fa52165ca4539c919cee86aa7b2d7f91a5) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.3.3-win64.zip` | 124 994 016 | N/A | `db3e0bb13f673ecb89c5389730f17ce6a592c5897fed3ee5fd8346278da86351` | [0/63](https://www.virustotal.com/gui/file/db3e0bb13f673ecb89c5389730f17ce6a592c5897fed3ee5fd8346278da86351) |
