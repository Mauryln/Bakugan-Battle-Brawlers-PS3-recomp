# Bakugan: Battle Brawlers Recomp — v1.5.3.4

> Jump to: [English](#english) · [Español](#español) · [Português (BR)](#português-br)

---

## English

A major performance, EU/US mod compatibility, input, and release-hygiene update for **PAL (`BLES00758`)** and **NTSC-U (`BLUS30356`)**.

### Showcase

| Alpha Hydranoid (Shop, 480 G · 500 P) | Female MC v1.3.4 (Updated Outfits) |
| --- | --- |
| ![Alpha Hydranoid in shop](images/v1.5.3.4/alpha_hydranoid_shop.webp) | ![Female MC v1.3.4 outfits](images/v1.5.3.4/female_mc_outfits_134.webp) |

<!-- SCREENSHOTS_PLACEHOLDER: add additional v1.5.3.4 captures here before publishing -->

### What's New & Fixed

#### EU (`BLES00758`) & US (`BLUS30356`) Mod Compatibility & Auto-Update
1. **White Naga & Alice & Hal-G on US (`BLUS30356`):** Removed the stale `pal &&` restriction in `bakugan-recomp/player_config.cpp` so both mods launch cleanly on both EU and US from `BakuganLauncher.exe`.
2. **Bundled Mod Downloads & Auto-Update on US:** Updated `bakugan-recomp/launcher.cpp` (`start_mod_download`) to respect `entry.pal_only`, enabling direct downloads and automatic updates for `white_naga`, `alice_hal_g`, `anime_cards`, and `female_mc` v1.3.4+ on US.
3. **Update Detection for `bundled_mods\`:** Updated `inspect_mod_state()` / `collect_installed_mod_updates()` in `bakugan-recomp/launcher.cpp` to resolve bundled copies via `player::pal_pack()`, so bundled `white_naga`, `alice_hal_g`, and `anime_cards` automatically detect newer catalog releases.
4. **Alpha Hydranoid on US (`BLUS30356`):** Enabled `text_manager_get_text`, `func_0026D1B0`, and `func_0026D3B4` on both EU and US (`bakugan-recomp/CMakeLists.txt` and `bakugan-recomp/stubs.cpp`), adding full US runtime compatibility for species 67 / store slot 39 alongside EU.

#### Performance, Input & Mods
- **Major Performance Improvements:** Fast-path `vm_write`, inline SPU coherency, async SPSC vertex-fetch worker, cold-cache parallel PSO/FP prewarm, write-combined vertex staging, and blit fast paths.
- **Zero-Overhead Release Logging:** Gated hot-path `[FRAME]` per-loop QPC/stderr telemetry (`PS3_FRAME_LOG=1` / `PERF=1`) and `[flow]` `stderr` flushes (`PS3_FLOW_LOG=1` / `PS3_VERBOSE=1`) off by default in Release while keeping in-memory crash recovery (`last_crash_flow.log`) intact.
- **Keyboard & Mouse Fix (Game Options):** Fixed left-clicking `<` and `>` arrows in the Game Options menu (`CRuleTask`) with mouse & keyboard active, preserving difficulty presets, disabled arrow limits, native sounds, OK button, and controller/keyboard navigation.
- **Female MC v1.3.4:** Native shader/runtime ABI (`BakuganFemC.dll`) and US (`BLUS30356`) compatibility detection.
  - Special thanks to **`@nsyds0096`** (Discord) and **`lunaway024`** — thank you to **`lunaway024`** for pointing out that the previous version's designs did not fit and contributing her own outfit designs to the mod.
- **Alpha Hydranoid Mod (Separate Pack):** Full runtime compatibility (species 67, store slot 39, 500 BP, 480 G, all 6 attributes) with dynamic `CTextManager::GetText` ID offset compensation so shop names, decks, copyright, and UI text stay intact.
  - Contributed by **`brotherjeppa2320`**. Additional online resources used for the mod:
    - Card artwork: https://mx.pinterest.com/pin/61080138757559888/
    - Ball form 3D model: https://cults3d.com/es/modelo-3d/juegos/anime-accurate-alpha-hydranoid
- **Arena Enhancement v1.5:** Updated bundled in-process `BakuganArena.dll` (`v1.5`) and catalog metadata.
- **PE Security & Hygiene:** Dynamic CRT (`/MD`) across `BakuganLauncher.exe`, `BakuganArena.dll`, and `BakuganThemes.dll`; `/FILEALIGN:4096`, `/OPT:REF`, `/OPT:ICF`, `/GUARD:CF`, `/DEBUG:NONE` (zero RSDS/PDB paths on `BakuganRecomp-US.exe`), `/baseaddress:0x140000000` on `Uninstall.exe`, `VERSIONINFO 1.5.3.4` (`themes.rc` added for `BakuganThemes.dll`), and valid PE checksums.

### SHA-256 & VirusTotal Verification (v1.5.3.4)

All 8 Windows release artifacts recorded **0 detections (`0/XX`)** on VirusTotal API v3:

| Artifact | Bytes | PE Checksum | SHA-256 | VirusTotal |
| --- | ---: | --- | --- | ---: |
| `BakuganSetup.exe` | 86,016 | `0x0001EDCA` | `593d469034f0353cb14857dfa623a80daebc2d2f95ff91f4a1d95a273321ee18` | [0/67](https://www.virustotal.com/gui/file/593d469034f0353cb14857dfa623a80daebc2d2f95ff91f4a1d95a273321ee18) |
| `BakuganLauncher.exe` | 950,272 | `0x000E9BCF` | `9f99e69a72eca708bc871591f304e548a1d804cf11be7358ffe0e415d292e3be` | [0/63](https://www.virustotal.com/gui/file/9f99e69a72eca708bc871591f304e548a1d804cf11be7358ffe0e415d292e3be) |
| `BakuganRecomp.exe` | 60,973,056 | `0x03A266D2` | `40359c0d2d982726762f29b0df1bcc21c7eae9d97a44e2e6f91d73627cca0184` | [0/69](https://www.virustotal.com/gui/file/40359c0d2d982726762f29b0df1bcc21c7eae9d97a44e2e6f91d73627cca0184) |
| `BakuganRecomp-US.exe` | 60,252,160 | `0x0397A13E` | `53e3b74d76f0b93d6d01ed65e8ed3edaf2036739226c691436740d30e41abc0f` | [0/68](https://www.virustotal.com/gui/file/53e3b74d76f0b93d6d01ed65e8ed3edaf2036739226c691436740d30e41abc0f) |
| `Uninstall.exe` | 40,960 | `0x0000B6B7` | `d6b2c16a11fcb0f85898824f94896bcdc5a2260cef053436c893173120439e7b` | [0/70](https://www.virustotal.com/gui/file/d6b2c16a11fcb0f85898824f94896bcdc5a2260cef053436c893173120439e7b) |
| `BakuganArena.dll` | 417,792 | `0x00069E7C` | `99591ae4cb7aba2d9f2c24cc6ca0ffcf55a039ef65840d6d9be6889b2b46cd85` | [0/70](https://www.virustotal.com/gui/file/99591ae4cb7aba2d9f2c24cc6ca0ffcf55a039ef65840d6d9be6889b2b46cd85) |
| `BakuganThemes.dll` | 28,672 | `0x00010315` | `b29b2ade90802507f2eb3bbd1244e3dc787c130a1f9b4f027d62c802fef1d7f8` | [0/65](https://www.virustotal.com/gui/file/b29b2ade90802507f2eb3bbd1244e3dc787c130a1f9b4f027d62c802fef1d7f8) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.3.4-win64.zip` | 124,646,589 | — | `b3f5b7b8c313adb43f7b7acc1fc5890d97ba71ba15554c796cba6e99cad89326` | [0/62](https://www.virustotal.com/gui/file/b3f5b7b8c313adb43f7b7acc1fc5890d97ba71ba15554c796cba6e99cad89326) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.3.4-x86_64.AppImage` | 114,309,624 | — | `e7eee05eb51082f51951b8353d2d9260523305373efebc246d8e370bd6a09eb2` | Linux AppImage |

---

## Español

Actualización mayor centrada en rendimiento, compatibilidad completa de mods entre **PAL (`BLES00758`)** y **NTSC-U (`BLUS30356`)**, corrección de ratón/teclado e higiene de binarios.

### Capturas

| Alpha Hydranoid (Tienda, 480 G · 500 P) | Female MC v1.3.4 (Diseños actualizados) |
| --- | --- |
| ![Alpha Hydranoid en la tienda](images/v1.5.3.4/alpha_hydranoid_shop.webp) | ![Trajes de Female MC v1.3.4](images/v1.5.3.4/female_mc_outfits_134.webp) |

<!-- SCREENSHOTS_PLACEHOLDER: añadir aquí capturas adicionales de v1.5.3.4 si se desea -->

### Novedades y correcciones

#### Compatibilidad EU (`BLES00758`) / US (`BLUS30356`) y auto-update de mods
1. **White Naga y Alice & Hal-G en US (`BLUS30356`):** eliminada la restricción `pal &&` en `bakugan-recomp/player_config.cpp` para que ambos funcionen igual en EU y US desde el launcher.
2. **Descarga y auto-update de mods bundled en US:** `bakugan-recomp/launcher.cpp` ahora respeta `entry.pal_only` (permite `white_naga`, `alice_hal_g`, `anime_cards` y `female_mc` v1.3.4+ en US).
3. **Detección de actualizaciones en `bundled_mods\`:** `collect_installed_mod_updates()` usa `player::pal_pack()` para detectar automáticamente nuevas versiones de las copias incluidas en el ZIP (`white_naga`, `alice_hal_g`, `anime_cards`).
4. **Alpha Hydranoid en US (`BLUS30356`):** habilitados `text_manager_get_text`, `func_0026D1B0` y `func_0026D3B4` también en US (`bakugan-recomp/CMakeLists.txt` y `bakugan-recomp/stubs.cpp`).

#### Rendimiento, controles y mods
- **Mejora importante de rendimiento:** fast-path en `vm_write`, coherencia SPU inline, worker SPSC asíncrono de vertex-fetch, precalentado paralelo de caché fría PSO/FP, staging WC de vértices y rutas rápidas de blit.
- **Logs complejos desactivados en Release:** los contadores `[FRAME]` por iteración (`PS3_FRAME_LOG=1` / `PERF=1`) y el volcado a `stderr` de `[flow]` (`PS3_FLOW_LOG=1` / `PS3_VERBOSE=1`) quedan apagados por defecto para no afectar el rendimiento, conservando el registro de recuperación tras cierres inesperados (`last_crash_flow.log`).
- **Corrección de ratón y teclado (Game Options):** corregido el clic izquierdo sobre las flechas `<` y `>` del menú de opciones de partida (`CRuleTask`) con ratón y teclado activos, manteniendo intactos presets de dificultad, límites, sonidos, botón OK y navegación por mando/teclado.
- **Female MC v1.3.4:** soporte nativo de shader/runtime ABI (`BakuganFemC.dll`) y detección de compatibilidad con US (`BLUS30356`).
  - Agradecimientos especiales a **`@nsyds0096`** (Discord) y a **`lunaway024`** — gracias a la usuaria **`lunaway024`** por hacerme notar que los diseños de la versión anterior no encajaban y mandarme sus propios diseños como aporte para el mod.
- **Mod Alpha Hydranoid (paquete aparte):** compatibilidad completa en ejecución (especie 67, ranura 39 de tienda, 500 BP, 480 G, 6 atributos) con compensación dinámica de índices en `CTextManager::GetText` para mantener intactos textos de menús, mazos y tienda.
  - Aporte de **`brotherjeppa2320`**. Recursos externos utilizados para la forma de esfera y la carta:
    - Carta: https://mx.pinterest.com/pin/61080138757559888/
    - Modelo 3D en forma de esfera: https://cults3d.com/es/modelo-3d/juegos/anime-accurate-alpha-hydranoid
- **Arena Enhancement v1.5:** actualizado `BakuganArena.dll` (`v1.5`) incluido en el paquete y su entrada en el catálogo.
- **Higiene y seguridad PE:** CRT dinámico (`/MD`) en `BakuganLauncher.exe`, `BakuganArena.dll` y `BakuganThemes.dll`; `/FILEALIGN:4096`, `/OPT:REF`, `/OPT:ICF`, `/GUARD:CF`, `/DEBUG:NONE` (sin rutas RSDS/PDB en `BakuganRecomp-US.exe`), `/baseaddress:0x140000000` en `Uninstall.exe`, `VERSIONINFO 1.5.3.4` (`themes.rc`) y checksums PE válidos.

### Verificación SHA-256 y VirusTotal (v1.5.3.4)

Los 8 artefactos de Windows registraron **0 detecciones (`0/XX`)** en VirusTotal API v3:

| Artefacto | Bytes | Checksum PE | SHA-256 | VirusTotal |
| --- | ---: | --- | --- | ---: |
| `BakuganSetup.exe` | 86,016 | `0x0001EDCA` | `593d469034f0353cb14857dfa623a80daebc2d2f95ff91f4a1d95a273321ee18` | [0/67](https://www.virustotal.com/gui/file/593d469034f0353cb14857dfa623a80daebc2d2f95ff91f4a1d95a273321ee18) |
| `BakuganLauncher.exe` | 950,272 | `0x000E9BCF` | `9f99e69a72eca708bc871591f304e548a1d804cf11be7358ffe0e415d292e3be` | [0/63](https://www.virustotal.com/gui/file/9f99e69a72eca708bc871591f304e548a1d804cf11be7358ffe0e415d292e3be) |
| `BakuganRecomp.exe` | 60,973,056 | `0x03A266D2` | `40359c0d2d982726762f29b0df1bcc21c7eae9d97a44e2e6f91d73627cca0184` | [0/69](https://www.virustotal.com/gui/file/40359c0d2d982726762f29b0df1bcc21c7eae9d97a44e2e6f91d73627cca0184) |
| `BakuganRecomp-US.exe` | 60,252,160 | `0x0397A13E` | `53e3b74d76f0b93d6d01ed65e8ed3edaf2036739226c691436740d30e41abc0f` | [0/68](https://www.virustotal.com/gui/file/53e3b74d76f0b93d6d01ed65e8ed3edaf2036739226c691436740d30e41abc0f) |
| `Uninstall.exe` | 40,960 | `0x0000B6B7` | `d6b2c16a11fcb0f85898824f94896bcdc5a2260cef053436c893173120439e7b` | [0/70](https://www.virustotal.com/gui/file/d6b2c16a11fcb0f85898824f94896bcdc5a2260cef053436c893173120439e7b) |
| `BakuganArena.dll` | 417,792 | `0x00069E7C` | `99591ae4cb7aba2d9f2c24cc6ca0ffcf55a039ef65840d6d9be6889b2b46cd85` | [0/70](https://www.virustotal.com/gui/file/99591ae4cb7aba2d9f2c24cc6ca0ffcf55a039ef65840d6d9be6889b2b46cd85) |
| `BakuganThemes.dll` | 28,672 | `0x00010315` | `b29b2ade90802507f2eb3bbd1244e3dc787c130a1f9b4f027d62c802fef1d7f8` | [0/65](https://www.virustotal.com/gui/file/b29b2ade90802507f2eb3bbd1244e3dc787c130a1f9b4f027d62c802fef1d7f8) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.3.4-win64.zip` | 124,646,589 | — | `b3f5b7b8c313adb43f7b7acc1fc5890d97ba71ba15554c796cba6e99cad89326` | [0/62](https://www.virustotal.com/gui/file/b3f5b7b8c313adb43f7b7acc1fc5890d97ba71ba15554c796cba6e99cad89326) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.3.4-x86_64.AppImage` | 114,309,624 | — | `e7eee05eb51082f51951b8353d2d9260523305373efebc246d8e370bd6a09eb2` | Linux AppImage |

---

## Português (BR)

Atualização focada em desempenho, compatibilidade total de mods entre **PAL (`BLES00758`)** e **NTSC-U (`BLUS30356`)**, correção de mouse/teclado e higiene de binários.

### Novidades e correções

1. **White Naga e Alice & Hal-G no US (`BLUS30356`):** removida a restrição `pal &&` em `player_config.cpp` para que ambos funcionem em EU e US pelo launcher.
2. **Download e auto-update de mods incluídos no US:** `launcher.cpp` agora respeita `entry.pal_only`, liberando `white_naga`, `alice_hal_g`, `anime_cards` e `female_mc` v1.3.4+ no US.
3. **Detecção de atualizações em `bundled_mods\`:** `collect_installed_mod_updates()` usa `player::pal_pack()` para detectar automaticamente novas versões dos pacotes incluídos no ZIP.
4. **Alpha Hydranoid no US (`BLUS30356`):** `text_manager_get_text`, `func_0026D1B0` e `func_0026D3B4` habilitados também no US (`CMakeLists.txt` e `stubs.cpp`).
- **Grande melhoria de desempenho e logs otimizados:** fast-path em `vm_write`, coerência SPU inline, worker SPSC assíncrono de vertex-fetch, pré-aquecimento paralelo de cache frio PSO/FP e logs pesados desativados por padrão no Release.
- **Correção de mouse e teclado (Game Options):** corrigido o clique esquerdo nas setas `<` e `>` no menu de opções de partida (`CRuleTask`).
- **Mods & Créditos:**
  - **Female MC v1.3.4:** agradecimentos especiais a **`@nsyds0096`** (Discord) e **`lunaway024`** (obrigado a `lunaway024` por apontar que os designs anteriores não encaixavam e enviar seus próprios designs para o mod).
  - **Alpha Hydranoid (pacote separado):** contribuição de **`brotherjeppa2320`** (carta: https://mx.pinterest.com/pin/61080138757559888/ · modelo 3D da esfera: https://cults3d.com/es/modelo-3d/juegos/anime-accurate-alpha-hydranoid).
  - **Arena Enhancement v1.5:** `BakuganArena.dll` atualizado para `v1.5`.
- **VirusTotal (`0/XX`):** todos os 8 artefatos Windows verificados com **0 detecções** (veja a tabela acima; AppImage Linux: `e7eee05eb51082f51951b8353d2d9260523305373efebc246d8e370bd6a09eb2`).
