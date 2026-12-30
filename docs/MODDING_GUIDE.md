# Modding & AI Agent Guide — Bakugan: Battle Brawlers Recomp

> Jump to: [English](#english) · [Español](#español)
> Related docs: [MODS_DEV.md](MODS_DEV.md) · [MODS_CATALOG_GIT.md](MODS_CATALOG_GIT.md) · [FEMC_SHADER.md](FEMC_SHADER.md) · [HD_PACK.md](HD_PACK.md)

---

## English

This guide explains how to create, adapt, package, and test mods for **Bakugan: Battle Brawlers Recomp (`v1.5.3.4+`)** after cloning `main` — either manually or with an AI coding agent.

### 1. Environment & Key Repository Files

Clone `main` and use your own PS3 disc dump (**PAL `BLES00758`** or **NTSC-U `BLUS30356`**). Every extension point and reference implementation is already in this repository:

| Area | Files in `main` |
| --- | --- |
| **In-Process Game Plugin ABI v1** (`targets: ["game"]`) | `bakugan-recomp/game_plugins.h`, `bakugan-recomp/game_plugins.cpp`, reference: `bakugan-recomp/plugins/arena_continua/` + `tools/package_arena.py` |
| **Launcher Plugin ABI v1** (`targets: ["launcher"]`) | `bakugan-recomp/plugin_abi.h`, `bakugan-recomp/launcher_plugins.h`, reference: `bakugan-recomp/plugins/themes/` + `tools/package_themes.py` |
| **Native Character / Shader ABI v1** (`femc_native`) | `bakugan-recomp/native_char/femc_abi.h`, `bakugan-recomp/femc_shader.h`, `bakugan-recomp/plugins/female_mc/` (`runtime.cpp`, `character.hlsl`, `femc.rc`), `tools/package_femc_runtime.py`, `tools/package_femc_shader.py` |
| **Non-Destructive D00 Overlays** | `bakugan-recomp/d00_overlay.h`, `bakugan-recomp/d00_fs_bridge.cpp`, `bakugan-recomp/store_patch.h` |
| **EU (`BLES00758`) / US (`BLUS30356`) Address Map** | `bakugan-recomp/port_region.h` (`bakugan::port_va(eu_va)`) |
| **Mod Catalog, Verification & Auto-Update** | `bakugan-recomp/mod_catalog.h`, `bakugan-recomp/bundled_mods.h`, `tools/mods_catalog.json` |
| **Reference Mod Builders** | `tools/build_white_naga_v7.py`, `tools/build_alpha_hydranoid.py`, `tools/build_alpha_hydranoid_sphere.py`, `tools/alpha_hydranoid_motion.py`, `tools/build_extra_players.py`, `tools/build_ds_music_mod.py`, `tools/build_anime_cards.py` |

### 2. Choose the Smallest Mod Type That Fits

1. **Custom 2D Textures (`custom_textures`) — no code:**
   - Drop replacement PNGs named by RSX texture hash into `%LOCALAPPDATA%\BakuganRecomp\mods\custom_textures\` (works even with HD Textures disabled).
2. **D00 Data Overlay (new Bakugan, voices, cards, audio) — Python + `mod.json`:**
   - Never edit `D00.BIN`/`D00.ARC` directly. Ship only your mod files under `<install_dir>/d00/<index>.bin` + `mod.json` + `checksums.sha256`.
   - Any data derived from the user's disc must be generated locally at runtime into `%LOCALAPPDATA%\BakuganRecomp\mods\<id>\`.
3. **In-Process Game Plugin (`kind: "plugin"`, `targets: ["game"]`, `api_version: 1`):**
   - C++20 DLL loaded natively inside `BakuganRecomp.exe` / `BakuganRecomp-US.exe` via `LoadLibraryExW` before `ppu_fs_register()`.
   - Zero remote process injection or IAT hooking. Import only standard OS/CRT DLLs.
4. **Launcher Plugin (`kind: "plugin"`, `targets: ["launcher"]`, `api_version: 1`):**
   - C++20 DLL loaded by `BakuganLauncher.exe` at startup (e.g. themes).
5. **Native Character / Shader Mod (`femc_native`):**
   - GLB meshes + `character.json` + optional `BakuganFemC.dll` (`character.hlsl` embedded via `femc.rc`). See [FEMC_SHADER.md](FEMC_SHADER.md).

### 3. EU (`BLES00758`) & US (`BLUS30356`) Compatibility Rules

- Always translate guest addresses with `bakugan::port_va(eu_va)` (`bakugan-recomp/port_region.h`):
  - `< 0x2B412C` and `>= 0x680000`: **identical** on EU and US.
  - `0x2B47E0..0x64C400`: shifts by `-0x70` on US.
  - `0x64C400..0x67A3C0`: shifts by `-0x80` on US.
- In `catalog.json`, set `"pal_only": false` once verified on both regions (and `"region_us": "BLUS30356"` inside `mod.json` for `femc_native` packs).

### 4. Packaging, PE Hygiene & Validation

- **ZIP layout:** All files under `<zip_prefix>` (e.g. `my_mod/mod.json`, `my_mod/...`), matching `install_dir` in `catalog.json`. Never bundle proprietary game dumps, keys, or build logs.
- **Native DLL PE hygiene (keeps VirusTotal at `0/XX`):**
  - Compile with `clang-cl`, `/utf-8`, `/guard:cf`, dynamic CRT `/MD` (`MultiThreadedDLL`).
  - Link with `/RELEASE /OPT:REF /OPT:ICF /FILEALIGN:4096 /DYNAMICBASE /HIGHENTROPYVA /NXCOMPAT /GUARD:CF /VERSION:1.5` (no `/CETCOMPAT`, no local RSDS/PDB paths).
  - Include a complete `VERSIONINFO` `.rc` resource (see `bakugan-recomp/plugins/arena_continua/arena.rc` or `bakugan-recomp/plugins/themes/themes.rc`).
- **Validation commands before publishing:**
  ```powershell
  python -m compileall -q tools
  python tools/test_repository_contract.py
  ```
  Plus native unit tests when touching plugins or catalog (`ModCatalogTest`, `D00CoexistenceTest`, `ArenaMotionTest`, `LauncherPluginsTest`).
- **Publishing:** Upload the ZIP as a GitHub Release in `Mauryln/Bakugan-Battle-Brawlers-PS3-Mods`, add/update its entry (with exact `sha256`, `min_port_version`, and creator credits) in `catalog.json` (see [MODS_CATALOG_GIT.md](MODS_CATALOG_GIT.md)). The launcher picks it up automatically with no launcher rebuild.

- **Submitting your mod for publication:** Send your mod ZIP, its SHA-256, creator credits/links, and whether it was tested on EU (BLES00758) and US (BLUS30356) via **[Discord (@maurylm)](https://discord.com/users/291732408657510400)** or **[X (@Maurylmn)](https://x.com/Maurylmn)** so it can be published in Mauryln/Bakugan-Battle-Brawlers-PS3-Mods and appear directly in the launcher.

### 5. Prompt Template for AI Coding Agents

After cloning `main`, paste this into your coding agent:

```text
Read docs/MODDING_GUIDE.md, docs/MODS_DEV.md, and bakugan-recomp/port_region.h first.
I want to create/adapt a mod for Bakugan: Battle Brawlers Recomp (v1.5.3.4+) that works on both EU (BLES00758) and US (BLUS30356):
- Goal: <describe your mod>
- Mod type: <custom_textures | d00_overlay | game plugin ABI v1 | launcher plugin ABI v1 | femc_native>
Rules: never modify D00.BIN/D00.ARC, never bundle proprietary game files, use bakugan::port_va() for guest addresses, keep PE hygiene (/MD, /guard:cf, /FILEALIGN:4096, /OPT:ICF, VERSIONINFO) for any DLL, and validate with python tools/test_repository_contract.py and the relevant unit tests.
```

---

## Español

Esta guía explica cómo crear, adaptar, empaquetar y probar mods para **Bakugan: Battle Brawlers Recomp (`v1.5.3.4+`)** tras clonar `main`, tanto a mano como con un agente de programación con IA.

### 1. Entorno y archivos clave en `main`

Clona `main` y usa tu propio volcado del disco de PS3 (**PAL `BLES00758`** o **NTSC-U `BLUS30356`**). Todos los puntos de extensión y mods de referencia ya están incluidos en el repositorio:

- **Plugins en proceso del juego (ABI v1, `targets: ["game"]`):** `bakugan-recomp/game_plugins.h` y referencia `bakugan-recomp/plugins/arena_continua/` + `tools/package_arena.py`.
- **Plugins del launcher (ABI v1, `targets: ["launcher"]`):** `bakugan-recomp/plugin_abi.h` y referencia `bakugan-recomp/plugins/themes/` + `tools/package_themes.py`.
- **Personaje nativo / Shaders (`femc_native`, ABI v1):** `bakugan-recomp/native_char/femc_abi.h`, `bakugan-recomp/femc_shader.h`, `bakugan-recomp/plugins/female_mc/` (`runtime.cpp`, `character.hlsl`, `femc.rc`), `tools/package_femc_runtime.py` y [FEMC_SHADER.md](FEMC_SHADER.md).
- **Overlays D00 no destructivos y tienda:** `bakugan-recomp/d00_overlay.h`, `bakugan-recomp/d00_fs_bridge.cpp`, `bakugan-recomp/store_patch.h`.
- **Compatibilidad EU (`BLES00758`) y US (`BLUS30356`):** `bakugan-recomp/port_region.h` (`bakugan::port_va(eu_va)`).
- **Catálogo, verificación y auto-update:** `bakugan-recomp/mod_catalog.h`, `bakugan-recomp/bundled_mods.h`, `tools/mods_catalog.json` y [MODS_CATALOG_GIT.md](MODS_CATALOG_GIT.md).
- **Scripts de referencia:** `tools/build_white_naga_v7.py`, `tools/build_alpha_hydranoid.py`, `tools/build_alpha_hydranoid_sphere.py`, `tools/alpha_hydranoid_motion.py`, `tools/build_extra_players.py`, `tools/build_ds_music_mod.py`, `tools/build_anime_cards.py`.

### 2. Tipos de mod soportados (elige el más simple que resuelva tu idea)

1. **Texturas 2D (`custom_textures`) — sin código:** coloca PNGs por hash RSX en `%LOCALAPPDATA%\BakuganRecomp\mods\custom_textures\`.
2. **Overlay D00 (nuevos Bakugan, voces, cartas, música):** nunca edites `D00.BIN`/`D00.ARC`. Empaqueta solo tus archivos en `<install_dir>/d00/<indice>.bin` + `mod.json` + `checksums.sha256`. Cualquier recurso derivado del disco debe generarse localmente en `%LOCALAPPDATA%\BakuganRecomp\mods\<id>\`.
3. **Plugin en proceso del juego (`kind: "plugin"`, `targets: ["game"]`, `api_version: 1`):** DLL C++20 cargada por `BakuganRecomp.exe` / `BakuganRecomp-US.exe` con `LoadLibraryExW` antes de `ppu_fs_register()`, sin inyección remota ni hooks IAT.
4. **Plugin del launcher (`kind: "plugin"`, `targets: ["launcher"]`, `api_version: 1`):** DLL C++20 cargada al abrir `BakuganLauncher.exe` (por ejemplo, temas).
5. **Personaje nativo / Shader (`femc_native`):** mallas GLB + `character.json` + `BakuganFemC.dll` opcional (`character.hlsl` embebido con `femc.rc`).

### 3. Reglas obligatorias para EU + US y publicación

- Usa siempre `bakugan::port_va(eu_va)` para direcciones de invitado (`< 0x2B412C` y `>= 0x680000` son idénticas en EU y US; `0x2B47E0..0x64C400` resta `0x70` en US).
- Si compilas una DLL nativa, usa CRT dinámico (`/MD`), `/utf-8`, `/guard:cf`, `/RELEASE /OPT:REF /OPT:ICF /FILEALIGN:4096 /DYNAMICBASE /HIGHENTROPYVA /NXCOMPAT /GUARD:CF`, `VERSIONINFO` completo, sin `/CETCOMPAT` y sin rutas RSDS/PDB para mantener `0/XX` en VirusTotal.
- Valida antes de publicar con `python -m compileall -q tools`, `python tools/test_repository_contract.py` y los tests aplicables (`ModCatalogTest`, `D00CoexistenceTest`, `ArenaMotionTest`, `LauncherPluginsTest`).
- Publica el ZIP como GitHub Release en `Mauryln/Bakugan-Battle-Brawlers-PS3-Mods` y añade su entrada en `catalog.json` con `sha256`, `pal_only: false`, `min_port_version` y créditos del autor.

- **Cómo enviar tu mod para publicarlo:** Pasa el ZIP del mod, su SHA-256, los créditos/enlaces del autor y si está probado en EU (BLES00758) y US (BLUS30356) por **[Discord (@maurylm)](https://discord.com/users/291732408657510400)** o **[X (@Maurylmn)](https://x.com/Maurylmn)** para publicarlo en Mauryln/Bakugan-Battle-Brawlers-PS3-Mods y que aparezca directamente en el launcher.

### 4. Prompt listo para darle a tu agente de IA

Tras hacer `git clone`, pega esto en tu agente:

```text
Lee primero docs/MODDING_GUIDE.md, docs/MODS_DEV.md y bakugan-recomp/port_region.h.
Quiero crear/adaptar un mod para Bakugan: Battle Brawlers Recomp (v1.5.3.4+) compatible con EU (BLES00758) y US (BLUS30356):
- Objetivo: <describe tu mod>
- Tipo de mod: <custom_textures | d00_overlay | plugin de juego ABI v1 | plugin de launcher ABI v1 | femc_native>
Reglas: no modifiques D00.BIN/D00.ARC, no incluyas archivos propietarios del disco, usa bakugan::port_va() para direcciones de invitado, mantén la higiene PE (/MD, /guard:cf, /FILEALIGN:4096, /OPT:ICF, VERSIONINFO) en cualquier DLL y valida con python tools/test_repository_contract.py y los tests unitarios correspondientes.
```
