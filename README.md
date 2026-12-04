<div align="center">

# Bakugan: Battle Brawlers — Native PS3 Recompilation for Windows

<p><strong>The PlayStation 3 release (<code>BLES00758</code> PAL / <code>BLUS30356</code> NTSC-U), statically recompiled into a native Windows x64 executable — 100% native execution with zero emulators.</strong></p>

<p>
<a href="https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-recomp/releases/tag/v1.5.2"><img src="https://img.shields.io/badge/release-v1.5.2-blue.svg?style=flat-square" alt="Release: v1.5.2"></a>
<img src="https://img.shields.io/badge/platform-Windows%20x64-0078D6?style=flat-square" alt="Platform: Windows x64">
<img src="https://img.shields.io/badge/graphics-Direct3D%2012-107C10?style=flat-square" alt="Graphics: Direct3D 12">
<img src="https://img.shields.io/badge/title-BLES00758%20%2F%20BLUS30356-c0392b?style=flat-square" alt="Title: BLES00758 / BLUS30356">
<img src="https://img.shields.io/badge/license-MIT-2ea44f?style=flat-square" alt="License: MIT">
<img src="https://img.shields.io/badge/status-playable%20end%20to%20end-brightgreen?style=flat-square" alt="Playable end to end">
</p>

[![Verified developer on RecompStore](https://recompstore.com/assets/press/verified-dark.svg)](https://recompstore.com/dev/mauryln)
<a href="https://recomplauncher.com/game/bakugan-battle-brawlers-ps3-recomp"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

<p>
<a href="README.es.md"><strong>Versión en Español</strong></a> · 
<a href="#whats-new-and-fixes-v152">What's New (v1.5.2)</a> ·
<a href="#system-requirements">System Requirements</a> · 
<a href="#how-to-install-and-play">Installation Guide</a> · 
<a href="#controls-and-sixaxis">Controls & Sixaxis</a> · 
<a href="#credits-and-acknowledgments">Credits</a>
</p>

</div>

---

## Showcase

<div align="center">

### Title Screen
![Main Screen](docs/images/mainscreen.png)

### Battle Arena — Pyrus
![Battle Arena Pyrus](docs/images/arena-pyrus.png)

### Battle Arena — Ventus
![Battle Arena Ventus](docs/images/arena-ventus.png)

</div>

---

## Overview

[Bakugan: Battle Brawlers](https://en.wikipedia.org/wiki/Bakugan:_Battle_Brawlers) (2009) was originally released on consoles and never ported to PC. This project statically recompiles the PlayStation 3 version's **PPU (CPU)** and **SPU (DSP)** code directly into optimized 64-bit Windows C++ code using the **[PS3Recomp](https://github.com/sp00nznet/ps3recomp)** toolkit, linking against a lightweight High-Level Emulation (HLE) runtime that translates system calls to **Direct3D 12**, **WASAPI**, and **Windows threads**.

The game is **fully playable from start to finish**: story mode, tutorials, battle arenas, card minigames, cutscenes, FMVs, multiplayer (up to 7 ports), and saving/loading function natively.

---

## What's New and Fixes (v1.5.2)

[v1.5.2 release notes](docs/RELEASE_1.5.2.md) · [v1.5.1](docs/RELEASE_1.5.1.md) · [v1.5.1.1 hotfix](docs/RELEASE_1.5.1.1.md) · [v1.4.0](docs/RELEASE_1.4.0.md) · [v1.3.6](docs/RELEASE_1.3.6.md) · [v1.3.5](docs/RELEASE_1.3.5.md) · [v1.3.0](docs/RELEASE_1.3.0.md)

#### v1.5.2

- **NTSC-U `BLUS30356`.** The installer and launcher accept the American disc and start the matching executable; PAL `BLES00758` keeps working.
- **Graphics in the launcher.** Output mode, SMAA, anisotropy, texture LOD bias and colour grade persist in `player.ini` and appear in RecompLauncher. AA now runs after RCAS at output resolution, and the final pass removes banding with a half-LSB dither.
- **Controller profiles and launcher.** Per-device mappings and prompts for PlayStation, Xbox, Nintendo and generic pads, with keymap v3 and a refreshed launcher layout.
- **Pause menu.** `Start` opens and closes the menu while Sixaxis tilt is active.
- **Optional HD texture pack.** Scenery, HUD and effects are downloaded from the mods repository, checked by SHA-256 and stored in the game profile.
- **Recomp Store.** Easy Setup, Linux AppImage support and the same manifest inside the ZIP and the AppImage.

#### Hotfix v1.5.1.1

Recomp Store adds its keyboard and mouse setting and PS3 trophy support. The restored shop rows stay enabled to protect saves. The hotfix fixes keyboard navigation and prompts, migrates old keymaps once, restores 3D motion in Shake Battle, and refreshes the save selector.

#### v1.5.1

- **Native keyboard and mouse.** Enable **Use keyboard and mouse as a controller** in `BakuganLauncher.exe` for a full PC layout. The game's own Wii pointer path drives Player 1 on menus, prompts and battle minigames, and the Windows cursor returns outside the play area.
- **Restored Bakugan.** Manion, Ravenoid, Warius and Ventus Terrorclaw return to the shop with their original models, animations, audio and balanced prices. Existing saves keep working and the restored rows are always enabled.
- **DirectX 12 battle renderer.** Real indexed drawing with compact staging cuts vertex and index traffic by ~79% in four-player battles, pre-sized upload buffers remove mid-fight growth, and a persistent PSO library plus asynchronous presentation reduce shader-compile and VSync stalls.
- **Dynamic button prompts.** Auto mode follows the device of the player who receives the prompt: P1/P2 on Gate Cards, Ability Cards, the ready screen and timing duels.
- **Controller hotfix.** Sixaxis input and SDL3 rumble work again; rumble stays at the level the game requests on supported controllers.
- **Recomp Store and packaging.** Validated `recomplauncher.json`, hardened DLL search in the launcher, a junction-safe uninstaller and bilingual documentation with 17 WebP screenshots.

### Native keyboard and mouse

**Where:** `BakuganLauncher.exe` → **Use keyboard and mouse as a controller** (off by default; saved as `[Input] PcControls=1` in `player.ini`).

This is not a key-to-button remap. The port reuses the game's own Wii pointer path (`CHidManagerWii::SetPointerEnabled`, `CPointerDraw`, `GetPointerPixelXY`), so the mouse is published as the native J1 pointer: hovering selects the Bakugan under the cursor in lists and the 3D tray, clicking confirms, and arena highlighting and Shooting Battle behave like the Wii Remote. The Windows cursor hands over to the J1 sprite inside the play area and returns on dialogs, the save selector, the title bar and the screen edges. In battle, mouse motion also feeds the left stick and Sixaxis, so aiming, charging and rolling use the same input as a controller. The native layout is:

| Input | Action |
| --- | --- |
| Left click | Cross (confirm, choose, launch) |
| Right click / `Esc` | Circle (back) |
| Mouse motion | J1 pointer; left stick and Sixaxis in battle phases |
| Mouse shake | Sixaxis shake (throw and power minigames) |
| `WASD` / arrow keys | D-pad |
| `Space` | R2 (hold to charge, release to fire) |
| `Enter` / `Backspace` | Start / Select |
| `Q` / `E` | Square / Triangle |
| `1` / `2` / `3` | L1 (previous) / R1 (next) / L2 |
| Mouse wheel | L3 |

The editable map still works with **PcControls** off. See [PC controls and cursor behavior](docs/PC_CONTROLS.md).

### Restored Bakugan in the shop

The retail PS3 build ships complete Manion, Ravenoid, Warius and Terrorclaw data but leaves most variants disabled in the shop tables. v1.5.1 restores those store rows without touching save data:

| Bakugan | Elements | Price |
| --- | --- | --- |
| **Manion** | Subterra, Aquos, Darkus, Haos, Ventus | 5,000 P |
| **Ravenoid** | Ventus, Haos, Pyrus | 5,000 P |
| **Warius** | Pyrus, Aquos, Darkus | 5,000 P |
| **Terrorclaw** | Ventus | 12,000 P |

They keep their models, animations and audio; the element variants reuse the species model with recolored textures. Saves from previous versions work as-is. The restored rows are always enabled and no longer touch the save data.

| Subterra Manion | Ventus Ravenoid | Pyrus Warius |
| --- | --- | --- |
| ![Subterra Manion](docs/images/v1.5.1/shop-manion-subterra.webp) | ![Ventus Ravenoid](docs/images/v1.5.1/shop-ravenoid-ventus.webp) | ![Pyrus Warius](docs/images/v1.5.1/shop-warius-pyrus.webp) |

<details>
<summary>More shop variants and the Ventus-only Terrorclaw</summary>

| Aquos Manion | Darkus Manion | Haos Manion |
| --- | --- | --- |
| ![Aquos Manion](docs/images/v1.5.1/shop-manion-aquos.webp) | ![Darkus Manion](docs/images/v1.5.1/shop-manion-darkus.webp) | ![Haos Manion](docs/images/v1.5.1/shop-manion-haos.webp) |

| Ventus Manion | Haos Ravenoid | Pyrus Ravenoid |
| --- | --- | --- |
| ![Ventus Manion](docs/images/v1.5.1/shop-manion-ventus.webp) | ![Haos Ravenoid](docs/images/v1.5.1/shop-ravenoid-haos.webp) | ![Pyrus Ravenoid](docs/images/v1.5.1/shop-ravenoid-pyrus.webp) |

| Aquos Warius | Darkus Warius | Ventus Terrorclaw |
| --- | --- | --- |
| ![Aquos Warius](docs/images/v1.5.1/shop-warius-aquos.webp) | ![Darkus Warius](docs/images/v1.5.1/shop-warius-darkus.webp) | ![Ventus Terrorclaw](docs/images/v1.5.1/shop-terrorclaw-ventus.webp) |

</details>

### Naga — experimental preview

Naga is included as a separate preview, not as a finished roster addition. The retail disc contains Naga's real monster model, textures, audio and parameter row, and this build restores them in the shop, but the rest is still provisional:

- **No sphere model yet.** The ball form reuses Dragonoid's mesh with Naga textures, and the small shop portrait is a placeholder.
- **Reused combat clips.** Idle and stance read acceptably, but the attack animations are Dragonoid clips and do not match Naga's proportions.
- **Test balance.** 470 G, stats 4/4/4/3/4, Darkus, 500 P.
- **Optional overlay.** It only appears with the local `mods/naga/` overlay (`PS3_MOD_NAGA=1`); the overlay is not included in the installer or the release archive.

It is a preview of the next step: adding more special Bakugan as mods without touching the executable. The technical plan is in [Naga Phase 2](docs/NAGA_FASE2.md).

![Naga in the shop with the optional local overlay](docs/images/v1.5.1/shop-naga-optional.webp)

*Naga in the restored shop with the optional local overlay.*

### Dynamic button prompts

With **Button icons → Auto**, every prompt uses the device of the player who receives it. In the capture, P1 plays with a PlayStation pad and P2 with a Nintendo pad in the same timing duel. In menus the style follows J1. Plugging or unplugging a pad updates the prompts without restarting, and the manual styles cover PlayStation, Xbox, Nintendo and keyboard and mouse. Gate Cards, Ability Cards, the ready screen and local timing duels show each participant's icons, while the shared hint bar lists both devices in portrait order.

![PlayStation prompts for P1 and Nintendo prompts for P2 in a timing duel](docs/images/v1.5.1/prompts-battle-timing.webp)

*Each side of a timing duel uses its own controller: PlayStation for P1, Nintendo for P2.*

<details>
<summary>More prompt examples</summary>

| PlayStation and Nintendo prompts on a Gate Card | Ability Card and Battle Mode prompts | Ready screen with a prompt for each player |
| --- | --- | --- |
| ![PlayStation and Nintendo prompts on a Gate Card](docs/images/v1.5.1/prompts-gate-card.webp) | ![Ability Card and Battle Mode prompts](docs/images/v1.5.1/prompts-battle-cards.webp) | ![Ready screen with a prompt for each player](docs/images/v1.5.1/prompts-battle-ready.webp) |

</details>

### DirectX 12 performance in four-player battles

Measured with the 4P battle bench (`diagnostics/battle4p-bench`, same recorded route, Release build):

| Per frame, 4-player battle | Before (expanded strips) | Now (indexed + compact) |
| --- | --- | --- |
| Vertex stream | ~392k verts × 256 B ≈ 96 MiB | ~19.7 MiB |
| Index buffer | not used | ~0.7 MiB |
| **Total** | **≈ 96 MiB** | **≈ 20.4 MiB (−79 %)** |

- **Real indexed drawing.** `DrawIndexedInstanced` with per-parity index buffers and 16/32-bit strip-cut values; the old path expanded every strip into a 256-byte vertex list.
- **Pre-sized staging.** 48 MiB vertex and 8 MiB index upload buffers per parity (three parities) are reserved at start-up, so a battle no longer grows or copies the stream mid-fight. `RSX_VB_INITIAL_MIB` raises the vertex reserve; growth remains as a fallback.
- **Cheaper constants.** The VS constant block is reused while unchanged, and `NV4097_SET_TRANSFORM_CONSTANT` is consumed in bulk (up to 32 dwords per command) with an exact dirty range.
- **Persistent PSO library.** Pipelines are serialized to `shadercache/pso_v1_<adapter>.bin`; a second session loads ~717 KB and resolves ~133 pipelines from it, compiling only 2 new ones.
- **Asynchronous presentation.** A three-backbuffer swapchain, a dedicated present thread and a per-frame fence keep the game thread off the VSync wait (DXGI frame latency capped at 2). The cap stays at 30 native FPS: this removes stalls and improves frame-time consistency.

### Controller hotfix

- **Sixaxis restored.** The regression came from the launcher's authoritative input provider reporting the pad port as disconnected; the port now reports the connected pad and its sensors again.
- **Rumble always on.** The vibration-strength setting was removed; supported controllers receive 100% of the level the game requests.

### Recomp Store, security and documentation

- **Recomp Store.** A validated `recomplauncher.json` manifest lets RecompLauncher discover, install and update the port from the catalog. [Catalog listing](https://recomplauncher.com/game/bakugan-battle-brawlers-ps3-recomp).
- **Launcher hardening.** `SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_APPLICATION_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32)` blocks DLL planting from the working directory. The launcher now uses the static MSVC runtime (`/MT`, CFG, ASLR, DEP, high-entropy VA) and depends only on Windows DLLs, SDL3 and GDI+.
- **Installer hardening.** The uninstaller rejects install paths and children that resolve through reparse points or junctions before deleting anything.
- **Documentation.** Both READMEs include 17 WebP screenshots of the restored shop and the dynamic prompts.

### VirusTotal verification for v1.5.2

All seven artifacts report 0/73 detections on VirusTotal.

| File | SHA-256 | VirusTotal |
| --- | --- | --- |
| `BakuganRecomp.exe` | `ce231873d7544270bc9bb9f0a3ab3938c59efddd12fb2c79f81926d281135565` | [0/73](https://www.virustotal.com/gui/file/ce231873d7544270bc9bb9f0a3ab3938c59efddd12fb2c79f81926d281135565) |
| `BakuganRecomp-US.exe` | `0c56db8b7136fa0b1bfcc3653fa30a8b89ab7b30aad41e14ad87cb5c09e2f04b` | [0/73](https://www.virustotal.com/gui/file/0c56db8b7136fa0b1bfcc3653fa30a8b89ab7b30aad41e14ad87cb5c09e2f04b) |
| `BakuganLauncher.exe` | `79fc9e826bdec86c1e98439f79dc59aa521c9a0092fa7225a9658b19d9d26fe3` | [0/73](https://www.virustotal.com/gui/file/79fc9e826bdec86c1e98439f79dc59aa521c9a0092fa7225a9658b19d9d26fe3) |
| `BakuganSetup.exe` | `ada4e75f92e2e7d196f55d3d4e6164549ee068b812ebed6a44b9f49b95cdec6a` | [0/73](https://www.virustotal.com/gui/file/ada4e75f92e2e7d196f55d3d4e6164549ee068b812ebed6a44b9f49b95cdec6a) |
| `Uninstall.exe` | `24143035883ddce08530f3cc2751339d95e0501ff242c162ee49e7e4b7d343a9` | [0/73](https://www.virustotal.com/gui/file/24143035883ddce08530f3cc2751339d95e0501ff242c162ee49e7e4b7d343a9) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.2-win64.zip` | `cf42167e9a7b559428a7a656ff24be6dab44be7997db7f16afee29355282b1d8` | [0/73](https://www.virustotal.com/gui/file/cf42167e9a7b559428a7a656ff24be6dab44be7997db7f16afee29355282b1d8) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.2-x86_64.AppImage` | `44418e1cef5d514be3815679ffc5409e63c6b9f7540fd6cdbaed34cdfa3b2b71` | [0/73](https://www.virustotal.com/gui/file/44418e1cef5d514be3815679ffc5409e63c6b9f7540fd6cdbaed34cdfa3b2b71) |

### VirusTotal verification for v1.5.1.1

The v1.5.1.1 artifacts reported zero detections.

| File | SHA-256 | VirusTotal |
| --- | --- | --- |
| `BakuganRecomp.exe` | `0b8d381733cf2acb6220bf7123e90453ddf65f244d7a7e5d6d3f8ff80be0889e` | [0/68](https://www.virustotal.com/gui/file/0b8d381733cf2acb6220bf7123e90453ddf65f244d7a7e5d6d3f8ff80be0889e) |
| `BakuganLauncher.exe` | `5ed37776a723ef8710d6e885f2c3caadff251f90edd130a6757d9be6be085611` | [0/69](https://www.virustotal.com/gui/file/5ed37776a723ef8710d6e885f2c3caadff251f90edd130a6757d9be6be085611) |
| `BakuganSetup.exe` | `0eb26040d071fa02a764eac31762fbb1343e5424b50010f927275da1c6bdfc9b` | [0/69](https://www.virustotal.com/gui/file/0eb26040d071fa02a764eac31762fbb1343e5424b50010f927275da1c6bdfc9b) |
| `Uninstall.exe` | `d55960377cdd7f57ee6187f6c30ebb503ea1d4412b705e23d82812072d0070a0` | [0/69](https://www.virustotal.com/gui/file/d55960377cdd7f57ee6187f6c30ebb503ea1d4412b705e23d82812072d0070a0) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.1.1-win64.zip` | `1be8387531fa7bba8143ed42c68f8a0a2374ae43c3670b5bfe122162f7ae8321` | [0/67](https://www.virustotal.com/gui/file/1be8387531fa7bba8143ed42c68f8a0a2374ae43c3670b5bfe122162f7ae8321) |

The capabilities below ship from earlier releases and remain active in v1.5.2.

### D3D12 Performance & Graphics
- **AMD FSR 3.1 Frame Generation (Optical Flow)**: Interpolates 30 native FPS to ~60 presented FPS in compatible arenas with **HUD separation (`hudless`)** so menus, cards, and UI elements stay sharp without ghosting.
- **SMAA Antialiasing & FSR 1 Upscaling**: Full post-processing pipeline with **SMAA**, **AMD FSR 1.0 (EASU + configurable RCAS sharpness)** across 720p / 1080p / 1440p / 4K outputs, and **16x Anisotropic Filtering** (with a 2D mip-guard).
- **Unified Shader Disk Cache & Pipeline Optimizations**: Unified `fp_v4` / `vs_v1` shader disk cache in `%LOCALAPPDATA%\BakuganRecomp\shadercache`, hash-table lookups, **SRV dirty tracking** to skip redundant descriptor writes, and a **persistent font atlas** for overlays.
- **Display Modes & Diagnostics**: Native `windowed`, `borderless`, and DXGI `fullscreen` modes with exact **16:9 aspect ratio** preservation, instant window/borderless toggle via **`F11`**, and a real-time performance & settings diagnostics overlay via **`F12`**.

### Frame Pacing & 30 / 60 FPS Gameplay
- **144 Hz Frame-Pacing Fix**: Eliminated the 28.80 FPS quantization bug on 144 Hz displays, locking frame pacing to a steady **30.00 FPS**.
- **30 FPS Default & Optional 60 FPS Mode**: Runs at 30 native FPS by default (with optional FSR 3.1 interpolation up to ~60 presented FPS), while keeping optional native 60 FPS support (`PS3_FPS_CAP=60`) with the **battle pause / options menu** `Start`-button edge fix so pausing in combat works reliably.

### SPU Audio / MultiStream / WASAPI
- **SSSE3 SIMD Acceleration (~12x)**: Fast SSE float and SSSE3 local-store audio kernels for MultiStream DSP overlays.
- **Soft-Knee Peak Limiter & De-Click**: Dynamic peak limiting prevents audio clipping and distortion during intense multi-effect battles, paired with orphan slot cleanup and adaptive jitter cushioning.
- **SPU ACK Prioritization & Clean FMV Teardown**: Prioritized SPU mailbox ACKs avoid stalls during rapid attack bursts, and video/audio threads shut down cleanly during FMV cutscenes and window exit.

### Sixaxis, Launcher & Installer
- **Refined Sixaxis & Analog Controls**: FPS-independent **EMA smoothing**, 2D radial deadzones, calibrated physical gyroscope support without double-tilting, **Hybrid mode** (combining right stick corrections with physical gyro), **Standard** profile as default, and progressive left-stick aiming across diagonals.
- **Dark Pyrus Launcher**: Bilingual dark Pyrus-themed UI (`BakuganLauncher.exe`) with an interactive controller map (`assets/launcher/Control.png`), SDL3 controller rumble, a button-prompt style selector (`assets/button_prompts/`), the native **keyboard and mouse** option, faithful `player.ini` persistence, smart cursor visibility/capture management, and an **`Esc`** exit confirmation dialog (launcher only).
- **Self-Contained Native Runtime & Installer**: `BakuganRecomp.exe` uses the dynamic MSVC runtime (`/MD`) with official **Microsoft-signed** CRT DLLs bundled (no external Visual C++ Redistributable required); `BakuganLauncher.exe` is built with the static runtime (`/MT`) and has no VC++ dependency at all. FidelityFX FSR 3.1 ships in dedicated DLLs. `BakuganSetup.exe` uses native Win32 APIs (`virtdisk.dll` / `IShellLinkW`), supports both `.iso` images and extracted `PS3_GAME` folders, performs native C# `SelfExtract` extraction (with zero emulator binaries anywhere in the installer or installed directory and an optional `--eboot` CLI fallback), and protects saves and `player.ini`.

---

## System Requirements

| Component | Minimum Requirements | Recommended Specifications |
| :--- | :--- | :--- |
| **Operating System** | Windows 10 64-bit (Version 1909+) or Windows 11 | Windows 10/11 64-bit (latest update) |
| **Processor (CPU)** | **x86-64 with mandatory AVX2 and SSE4.1 support**<br>*(Intel Core 4th Gen Haswell / AMD Ryzen 1000 series or newer)* | 6-Core / 12-Thread CPU with AVX2<br>*(Intel Core i5-10400 / AMD Ryzen 5 3600 or newer)* |
| **Memory (RAM)** | 4 GB RAM | 8 GB RAM or more |
| **Graphics (GPU)** | Direct3D 12 Feature Level 11_0<br>*(NVIDIA GeForce GTX 960 / AMD Radeon RX 460 / Intel Iris Xe)* | Direct3D 12 Feature Level 12_0 (for FSR 3.1 Frame Generation)<br>*(NVIDIA GeForce RTX 2060/3050 / AMD Radeon RX 6600 or better)* |
| **Storage** | 6 GB available space (HDD supported) | 6 GB available space on SSD |
| **Audio** | Windows-compatible WASAPI audio device | Stereo / Multi-channel headphones or speakers |
| **Runtime Dependencies** | **None** (Microsoft-signed `/MD` CRT DLLs bundled; no VC++ Redistributable needed) | — |
| **Game Media** | Legally owned retail PS3 disc dump (PAL `BLES00758` or NTSC-U `BLUS30356`) | `.iso` image or extracted `PS3_GAME` folder |

> [!NOTE]
> Release binaries are compiled with **SSE4.1** and **AVX2** enabled for the SPU audio/compute paths. CPUs without AVX2 or SSE4.1 support are not supported by the prebuilt binaries.

---

## Game Requirements (PAL and NTSC-U Editions)

> [!IMPORTANT]
> This recompilation supports the **PAL retail disc (`BLES00758`)** and the **NTSC-U retail disc (`BLUS30356`)** of Bakugan: Battle Brawlers.
> Both discs are shipped from the same build; the installer detects the serial in `PARAM.SFO` and installs the matching executable. The NTSC-U disc only ships English and French audio/menu data.

You must provide your own legally dumped disc image as an **ISO file (`.iso`)** or an extracted folder structure containing `PS3_GAME/USRDIR/EBOOT.BIN`.

---

## How to Install and Play

### Fresh Installation
1. Download the complete release archive **`Bakugan-Battle-Brawlers-Recomp-1.5.2-win64.zip`** from the [GitHub release](https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-recomp/releases/tag/v1.5.2).
2. Extract the entire ZIP archive into a folder of your choice (keep `payload` beside `BakuganSetup.exe`).
3. Run **`BakuganSetup.exe`** from the extracted directory.
4. Select your **PAL Disc ISO (`BLES00758`)** or **NTSC-U Disc ISO (`BLUS30356`)**, or the extracted **`PS3_GAME`** folder (using **ISO...** or **Folder...**).
5. Choose your installation directory and shortcut preferences (Desktop / Start Menu), then click **Install / Update**. `BakuganSetup.exe` copies the game data and extracts `EBOOT.elf` natively via `SelfExtract` (zero emulator binaries).
6. Launch the game from the shortcut or **`BakuganLauncher.exe`**, adjust graphics/controls, and click **Play**.

### Updating from a Previous Version (v1.2.0 - v1.5.1)
1. Close the game and `BakuganLauncher.exe`.
2. Extract the ZIP archive and run **`BakuganSetup.exe`**.
3. Select your existing installation folder and **leave the ISO / folder field blank**. The installer updates the binaries and launcher assets while reusing your decrypted game data and preserving your saves and `player.ini`.

### Linux (AppImage)
- **System requirements**: `umu-launcher` (`umu-run`), `zenity`, `7zip` (`7z`), and a Vulkan 1.3-capable GPU (for `vkd3d-proton` / Direct3D 12).
- **Install and run**:
  ```bash
  chmod +x Bakugan-Battle-Brawlers-Recomp-1.5.2-x86_64.AppImage
  ./Bakugan-Battle-Brawlers-Recomp-1.5.2-x86_64.AppImage
  ```
- Set Up decrypts `EBOOT.BIN` with the same key material as the Windows installer; a pre-decrypted dump is not required.
- On first launch, it asks for your `.iso` or extracted `PS3_GAME` folder (`BLES00758` PAL or `BLUS30356` NTSC-U), lets you pick a Proton version (`GE-Proton` via `umu-run` by default, `UMU-Proton`, or any local Steam/custom Proton saved in `~/.local/share/BakuganRecomp/linux_proton.conf`), stores game data, prefix, and saves in `~/.local/share/BakuganRecomp/`, and creates Desktop and application menu shortcuts (automatically skipped when managed by Gear Lever or AppImageLauncher). Optional flags: `--play` (launch directly), `--proton` / **"Select Proton Version"** action (change Proton version; `PROTONPATH=...` overrides it), `--setup` (re-run installer) and `--check` (show paths and install state). Run it with `--help` for the full list.
- **SHA-256 (`Bakugan-Battle-Brawlers-Recomp-1.5.2-x86_64.AppImage`)**: `44418e1cef5d514be3815679ffc5409e63c6b9f7540fd6cdbaed34cdfa3b2b71`

---

## Controls and Sixaxis

The input bridge supports up to **7 simultaneous ports** across Keyboard, Mouse, and Gamepads (DualShock 4, DualSense, Nintendo Switch Pro, Xbox/XInput, and generic SDL3 controllers). The editable map can be reassigned in **`BakuganLauncher.exe`**; the native PC layout uses the fixed bindings listed in [Native keyboard and mouse](#native-keyboard-and-mouse).

### Keyboard and Mouse Layouts

- **Editable map** (`PcControls=0`, default): every binding can be reassigned in `BakuganLauncher.exe` → **Controls**. The defaults are below.
- **Native PC layout** (`PcControls=1`, enable **Use keyboard and mouse as a controller**): adds the J1 pointer, mouse steering and fixed battle bindings, described in [Native keyboard and mouse](#native-keyboard-and-mouse).
- **System shortcuts**: `F11` and `F12` work in both layouts; `Alt+F4` closes the game.

#### Editable map defaults

| PS3 Action / Function | Default Key / Input | Game Function |
| :--- | :--- | :--- |
| **Cross (✕)** | `X` *(or Left Mouse Click)* | Confirm / Jump / Action |
| **Circle (○)** | `C` | Cancel / Back |
| **Square (□)** | `Z` | Attack / Ability card |
| **Triangle (△)** | `T` | Special / Gate card |
| **D-Pad & Left Stick** | Arrow Keys (`↑`, `↓`, `←`, `→`) | Menu Navigation / Character Movement / Aiming |
| **Right Stick** | `I` (up), `J` (left), `K` (down), `L` (right) | Camera / Sixaxis Tilt |
| **Sixaxis Throw / Impulse** | `F` | Sixaxis Throw Impulse |
| **Start** | `P` | Pause / Options Menu |
| **Select** | `Tab` | Status / Map / Details |
| **L1 / R1** | `1` / `2` | Switch cards / Camera zoom |
| **L2 / R2** | `Q` / `E` | Secondary actions / Card preview |
| **L3 / R3** | `3` / `R` | Stick click actions |
| **Sixaxis Steering** | **Mouse Motion** / Right Stick / Physical Gyro | Steer Bakugan ball in battle arenas |
| **Display Toggle** | `F11` | Instant Windowed ↔ Borderless toggle |
| **Diagnostics Overlay** | `F12` | Toggle real-time FPS / frame-time / config overlay |

> `Esc` is not a game binding in the editable map. In the native PC layout it acts as Circle (Back); in the launcher it opens the exit confirmation.

### Sixaxis Motion Implementation

Three motion input methods work seamlessly and can be tuned in `BakuganLauncher.exe` (with the **Standard** profile active by default):

- **Mouse Steering**: Natural mouse tilt with FPS-independent EMA smoothing, radial deadzone, and automatic return-to-center physics. Cursor capture adapts cleanly to menus, overlays, and Alt-Tab.
- **Right Analog Stick**: Smooth 360° ball steering for standard controllers, plus progressive aiming response on the left stick.
- **Physical Gyroscope & Hybrid Mode**: Calibrated native motion sensor support via SDL3 on DualShock 4, DualSense, and Switch Pro controllers without double-tilting. In **Hybrid** mode, you can fine-tune or correct steering with the right stick even while tilting the controller.

---

## Technical Details

- **Ahead-of-Time Static Recompilation**: 15,682 PPU functions and 1,331 SPU functions compiled to native x64 code with LLVM `clang-cl` `/O2`; the game uses the dynamic CRT (`/MD`) with official Microsoft-signed CRT DLLs, and the launcher is self-contained (`/MT`). No PS3 emulator is bundled or executed at runtime.
- **SIMD-Accelerated SPU Paths**: SSE4.1 / AVX2 SPU helpers and SSSE3 / SSE-float MultiStream audio kernels.
- **Direct3D 12 HLE**: Custom RSX command buffer translator with parallel vertex upload workers, SRV dirty tracking, unified shader disk cache (`fp_v4`/`vs_v1`), SMAA, AMD FSR 1.0, and AMD FSR 3.1 Frame Generation with HUD separation.
- **Low-Latency WASAPI Audio**: Multi-stream mixing with soft-knee peak limiting, adaptive jitter buffering, and prioritized SPU ACKs.
- **Save Data & Config Location**: Saves live in `%LOCALAPPDATA%\BakuganRecomp\dev_hdd0\home\00000001\savedata`; player settings live in `%LOCALAPPDATA%\BakuganRecomp\player.ini`.

---

## Credits and Acknowledgments

This port would not exist without the open-source emulation and recompilation community:

- **PS3Recomp Team & Ned Heller ([sp00nznet](https://github.com/sp00nznet))**:\
  Heartfelt thanks to the creators of the **[PS3Recomp](https://github.com/sp00nznet/ps3recomp)** static recompilation framework. Their research into PPU/SPU translation and PS3 HLE runtime design made this native Windows port achievable.
- **RPCS3 Developers ([RPCS3](https://github.com/rpcs3/rpcs3) / [rpcs3.net](https://rpcs3.net))**:\
  For their PS3 emulator and reverse-engineering documentation of the Cell Broadband Engine, RSX, and PlayStation 3 system software.
- **libsdl-org ([SDL3](https://github.com/libsdl-org/SDL))**:  
  For cross-platform controller enumeration, actuator rumble, and physical motion sensor handling.
- **AMD FidelityFX**:  
  For official FSR 1.0 (EASU + RCAS) and FSR 3.1 Frame Generation (Optical Flow).

---

## Legal & Disclaimers

Bakugan: Battle Brawlers is © Activision, Nowpro, Nelvana, Spin Master, and Sega Sammy.  
This project is an independent open-source recreation and is **not affiliated with, endorsed by, or sponsored by Sony Interactive Entertainment, Activision, or copyright holders**.

**NO COPYRIGHTED ASSETS, CODE, CIPHER KEYS, DISC IMAGES, OR LIFTED GAME DATA ARE DISTRIBUTED HERE.**  
Users must legally acquire and provide their own retail PlayStation 3 disc (`BLES00758` PAL or `BLUS30356` NTSC-U).
