# Bakugan: Battle Brawlers — PS3 Recompilation for Windows, Linux & iOS

<p align="center">
  <img src="docs/images/mainscreen.png" alt="Main Screen" width="100%">
</p>
<p align="center">
  <img src="docs/images/arena-ventus.png" alt="Ventus Arena" width="49%">
  <img src="docs/images/arena-pyrus.png" alt="Pyrus Arena" width="49%">
</p>

A static recompilation of the PlayStation 3 game. It runs natively on **Windows x64** with Direct3D 12, on **Linux** via the AppImage and Proton, and on **iOS** (iOS/iPadOS 17+) with ARM64 and Metal.

Use your own PS3 disc dump. v1.5.3.5 supports **PAL (`BLES00758`)** and **NTSC-U (`BLUS30356`)** as an ISO or an extracted `PS3_GAME` folder.

[Download v1.5.3.5](https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-recomp/releases/tag/v1.5.3.5) · [iOS](README.md#ios-17-metal) · [RecompLauncher](https://recomplauncher.com/game/bakugan-battle-brawlers-ps3-recomp) · [Español](README.es.md) · [Português (BR)](README.pt-BR.md)

> [!TIP]
> **Now on iOS!** Bakugan: Battle Brawlers runs natively on iOS and iPadOS 17+ with ARM64 and Metal. Download the [iOS v1.0.18 IPA](https://github.com/Mauryln/Bakugan-Battle-Brawlers-iOS-recomp/releases/tag/v1.0.18) and build your own `romfs.img` with the [ROMFS Builder](https://mauryln.github.io/Bakugan-Battle-Brawlers-iOS-recomp/). See [iOS](#ios-17-metal).

[![Verified developer on RecompStore](https://recompstore.com/assets/press/verified-dark.svg)](https://recompstore.com/dev/mauryln)

[![Get it on RecompLauncher](https://recomplauncher.com/assets/press/launcher/badge-dark.svg)](https://recomplauncher.com/game/bakugan-battle-brawlers-ps3-recomp)

[What's New](docs/RELEASE_1.5.3.5.md) · [VirusTotal (0 detections)](README.md#sha-256--virustotal-v1535) · [System Requirements](README.md#system-requirements) · [Installation Guide](README.md#how-to-install-and-play) · [Controls & Sixaxis](README.md#controls-and-sixaxis) · [Modding Guide](docs/MODDING_GUIDE.md) · [Credits](README.md#credits-and-acknowledgments)

---

## Overview

[Bakugan: Battle Brawlers](https://en.wikipedia.org/wiki/Bakugan:_Battle_Brawlers) (2009) was originally released on consoles and never ported to PC. This project statically recompiles the PlayStation 3 version's **PPU (CPU)** and **SPU (DSP)** code directly into optimized 64-bit Windows C++ code using the **[PS3Recomp](https://github.com/sp00nznet/ps3recomp)** toolkit, linking against a lightweight High-Level Emulation (HLE) runtime that translates system calls to **Direct3D 12**, **WASAPI**, and **Windows threads**.

The game is **fully playable from start to finish**: story mode, tutorials, battle arenas, card minigames, cutscenes, FMVs, multiplayer (up to 7 ports), and saving/loading function natively.

---

## iOS (17+, Metal)

The same PS3 recompilation now runs natively on **iOS** (ARM64 + Metal) through [Bakugan-Battle-Brawlers-iOS-recomp](https://github.com/Mauryln/Bakugan-Battle-Brawlers-iOS-recomp). The first iOS release is **v1.0.18 (27)** and supports the European **BLES00758** disc.

> [!NOTE]
> **For detailed attention, signing, ROMFS Builder instructions, troubleshooting and source code, go to the dedicated iOS repository: [Bakugan-Battle-Brawlers-iOS-recomp](https://github.com/Mauryln/Bakugan-Battle-Brawlers-iOS-recomp).**

- **Download:** [`Bakugan-Battle-Brawlers-iOS-1.0.18.ipa`](https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-recomp/releases/download/v1.5.2.7/Bakugan-Battle-Brawlers-iOS-1.0.18.ipa) (also attached to the [iOS v1.0.18 release](https://github.com/Mauryln/Bakugan-Battle-Brawlers-iOS-recomp/releases/tag/v1.0.18)).
- **Requirements:** iOS or iPadOS 17 or later, your own legally dumped `BLES00758` disc, and a signing profile supporting the [required entitlements](https://github.com/Mauryln/Bakugan-Battle-Brawlers-iOS-recomp/blob/main/ios/native/Bakugan.entitlements) (extended virtual addressing and increased memory). The IPA is unsigned and contains no game data.
- **Build your `romfs.img`:** Open the [ROMFS Builder](https://mauryln.github.io/Bakugan-Battle-Brawlers-iOS-recomp/) in desktop Chrome or Edge, select your ISO or `PS3_GAME` folder, download `romfs.img` and copy it in Files into **On My iPhone / iPad → Bakugan Battle Brawlers**.
- **Features:** 720p/1080p/1440p rendering, optional MetalFX upscaling, 16× anisotropic filtering, touch controls or a controller, gyroscope/right-stick Sixaxis, and save backups from the Files app.

---

## What's New and Fixes (v1.5.3.5)

[v1.5.3.5 notes](docs/RELEASE_1.5.3.5.md) · [v1.5.3.4](docs/RELEASE_1.5.3.4.md) · [v1.5.3.3](docs/RELEASE_1.5.3.3.md) · [v1.5.3.2](docs/RELEASE_1.5.3.2.md) · [v1.5.3.1](docs/RELEASE_1.5.3.1.md) · [v1.5.3](docs/RELEASE_1.5.3.md) · [v1.5.2.9](docs/RELEASE_1.5.2.9.md) · [v1.5.2.7](docs/RELEASE_1.5.2.7.md) · [v1.5.2.5](docs/RELEASE_1.5.2.5.md) · [v1.5.2](docs/RELEASE_1.5.2.md) · [v1.5.1](docs/RELEASE_1.5.1.md) · [v1.5.1.1 hotfix](docs/RELEASE_1.5.1.1.md) · [v1.4.0](docs/RELEASE_1.4.0.md) · [v1.3.6](docs/RELEASE_1.3.6.md) · [v1.3.5](docs/RELEASE_1.3.5.md) · [v1.3.0](docs/RELEASE_1.3.0.md)

> [!NOTE]
> **Roadmap & Contact:** For now, upcoming improvements will be guided by what the community wants most.
>
> If you want to integrate your own mod or suggest an improvement for the game, feel free to contact me on **[Discord (`@maurylm`)](https://discord.com/users/291732408657510400)** or **[X (Twitter) @Maurylmn](https://x.com/Maurylmn)**.

### v1.5.3.5 Highlights (Mods Hotfix)

- **HD Character Selector in `bundled_mods\alice_hal_g\hd_textures` (`rsx_d3d12_backend.c`):** scans `%PS3_EXTRA_PLAYERS%\hd_textures` and `<exe_dir>\bundled_mods\*\hd_textures` so bundled mod HD deltas apply automatically.
- **Alice & Hal-G + Female MC Coexistence (`0x000576C0`):** chains `bakugan_extra_player_load` before `refresh_player_model_slots` (`extra_players_hooks.inc` + `mc_bridge.cpp`) so Alice and Hal-G load their own 3D models alongside Female MC.
- **Female MC 1.3.4 Compatibility on `>= 1.5.3.4` (`mod_catalog.h` + `player_config.cpp`):** updated `is_port_compatible()` and `pal_pack()` to accept `>= 1.5.3.4` and export `PS3_MOD_FEMALE_MC=1`.

### v1.5.3.4 Highlights

- **Major Performance Improvements & Quiet Release Logging:** fast-path `vm_write`, inline SPU coherency, async SPSC vertex-fetch worker, parallel cold-cache PSO/FP prewarm, and hot-path diagnostic logs (`[FRAME]` / `[flow]` stderr) disabled by default in Release.
- **Full EU (`BLES00758`) & US (`BLUS30356`) Mod Compatibility & Auto-Update:**
  - Removed the `pal &&` gate in `player_config.cpp` so **White Naga** and **Alice & Hal-G** work on both EU and US from the launcher.
  - `launcher.cpp` now respects `entry.pal_only` for downloads/auto-updates (`white_naga`, `alice_hal_g`, `anime_cards`, and `female_mc` v1.3.4+ on US) and resolves bundled packs via `player::pal_pack()` so `bundled_mods\` copies auto-update cleanly.
  - Enabled **Alpha Hydranoid** runtime hooks (`text_manager_get_text`, `func_0026D1B0`, `func_0026D3B4`) on both EU and US.
- **Keyboard & Mouse Fix (Game Options):** fixed clicking `<` and `>` arrows in the Game Options menu (`CRuleTask`) with mouse & keyboard active.
- **Female MC v1.3.4, Alpha Hydranoid & Arena Enhancement v1.5:**
  - **Female MC:** thanks to **`@nsyds0096`** (Discord) and **`lunaway024`** (thank you to `lunaway024` for noticing that the previous designs did not fit and contributing her own designs to the mod).
  - **Alpha Hydranoid** (separate pack): contributed by **`brotherjeppa2320`** (card artwork: [Pinterest](https://mx.pinterest.com/pin/61080138757559888/) · ball form: [Cults3D](https://cults3d.com/es/modelo-3d/juegos/anime-accurate-alpha-hydranoid)).
  - **Arena Enhancement v1.5:** updated bundled `BakuganArena.dll`.

| Alpha Hydranoid (Shop) | Female MC v1.3.4 Outfits |
| --- | --- |
| ![Alpha Hydranoid](docs/images/v1.5.3.4/alpha_hydranoid_shop.webp) | ![Female MC v1.3.4](docs/images/v1.5.3.4/female_mc_outfits_134.webp) |

### v1.5.3.3 Highlights

- **Silent Autosave & Crash Recovery:** event-driven background saving (cutscenes, battle wins, shop purchases, and deck edits) with atomic writes, backups, and localized crash-recovery notices.
- **Native In-Process Game Plugin ABI v1 (`BakuganArena.dll`):** loads natively inside the game with zero remote injection, bundled opt-in, and full coexistence with `female_mc`.
- **White Naga v1.3 & Female MC v1.1:** updated White Naga with fixed Phase 2 beam VFX and SFX, plus standalone updatable Female MC (native GLB outfits, hair, accessories, and 137 voices) — special thanks to **`@nsyds0096`** (Discord) for the White Naga model and Female MC outfit designs.
- **Brazilian Portuguese (`pt-br` v1.3) for PAL & NTSC-U:** full translation pack now supporting both `BLES00758` and `BLUS30356`, with subtitle UTF-8 fixes; thanks to **Placionda** ([YouTube](https://www.youtube.com/@placionda)).
- **GameBanana-Ready Remote Mod Catalog:** live Git-managed catalog retiring Backblaze B2, with automatic startup update checks and SHA-256 verification.
- **Stability, Linux & 21:9 Fixes:** increased memory headroom (254 MB) for long sessions, temporary 21:9 ultrawide letterboxing fix, automatic Linux `vkd3d` workaround and complete HD pack installer, plus `gamecontrollerdb.txt` controller support.

| White Naga v1.3 | Female MC v1.1 | Silent Autosave |
| --- | --- | --- |
| ![White Naga v1.3](docs/images/v1.5.3.3/white_naga_showcase.webp) | ![Female MC v1.1](docs/images/v1.5.3.3/female_mc_showcase.webp) | ![Silent Autosave](docs/images/v1.5.3.3/autosave_showcase.webp) |

### Full Mod Support & Modular Mods Manager

`BakuganLauncher.exe` now includes a full **Mods manager** connected to the live [GitHub Mods catalog](https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods). New mods can be added, discovered, installed, updated, toggled or removed directly from the launcher in one click — **without needing a new launcher update**. You can also drop custom replacement textures into `mods/custom_textures` (works even with HD Textures off).

![BakuganLauncher v1.5.3 Mods manager](docs/images/v1.5.3/launcher-mods.png)

| Playable White Naga | Hal-G in Battle Arena | Alice in Battle Arena |
| --- | --- | --- |
| ![Playable White Naga](docs/images/v1.5.3/white-naga.jpg) | ![Hal-G in Battle Arena](docs/images/v1.5.3/hal-g-arena.jpg) | ![Alice in Battle Arena](docs/images/v1.5.3/alice-arena.jpg) |

### Mods Included & Available in v1.5.3

- **Playable White Naga (PAL `BLES00758` & NTSC-U `BLUS30356`).** Included by default in the installer (`bundled_mods/`) and updatable from **Mods**. Adds White Naga (Darkus, species 66, shop slot 38, 500 BP, 470 G) with custom sphere, opening animation, portrait and 6-attribute roulette.
- **Playable Alice & Hal-G (PAL `BLES00758` & NTSC-U `BLUS30356`).** Included by default in the installer (`bundled_mods/`) and updatable from **Mods**. Adds Alice and Hal-G as selectable Battle Arena characters with voices.
- **Difficulty Modes (`Hard`, `Nuzlocke`, `Randomlock`).** Alternate challenge rules available from **Mods** and RecompStore, stored in a separate sidecar without touching your save file (switch back to **Normal** anytime). Also supports external `BakuganChallenge.dll` updates from the Mods catalog so community balance tweaks and fixes can ship independently.
- **Anime Cards & Custom Textures.** **Anime Cards** selector (**Original**, **Anime**, or **Anime HD**, both with the Gate Card front), offline copy plus catalog updates from **Mods**, and generic `mods/custom_textures` support.
- **HD Texture Pack 2.1 (~503 MB).** Updated 4K pack for 2D UI, fonts, portraits and backgrounds.
- **Nintendo DS Soundtrack (~265 MB) & Save Editor 1.1 (~11 MB).** Install, update or remove directly from **Mods**.
- **Online Multiplayer (Beta) — Coming Soon.** Visible in the Mods list as disabled until team testing is complete.

### Quality of Life & Updater Improvements

- **Preyas 6-Attribute Selector.** Replaces random Preyas Attribute Roulette rolls with a deterministic 2×3 picker across all six attributes, with every portrait slot preloaded.
- **Full In-Place Game Updater.** `BakuganLauncher.exe` checks GitHub Releases, downloads the update, verifies its SHA-256 and installs it automatically in one click (disabled when running under RecompLauncher).
- **Remember `EBOOT.elf` Path.** Pick your game dump once and the launcher remembers it (`Game/Path`).
- **Custom Data Folder.** Move saves, `player.ini`, mods and shader cache out of `C:\` using **Data folder…** in the launcher.
- **Skip Startup Videos.** Optional **Skip startup videos** (`SkipIntro`) toggle to boot straight to the title/save screen.

### SHA-256 · VirusTotal (v1.5.3.5)

All eight Windows release artifacts recorded **0 detections (`0/XX`)** in VirusTotal API v3. Each Windows result links to its public VirusTotal report.

| Artifact | Bytes | PE Checksum | SHA-256 | VirusTotal |
| --- | ---: | --- | --- | ---: |
| `Bakugan-Battle-Brawlers-Recomp-1.5.3.5-win64.zip` | 126,102,571 | — | `658fa63fab8c599a881c25a43e7281732f3af1a1c5ae109f9f5646caf3a58925` | [0/64](https://www.virustotal.com/gui/file/658fa63fab8c599a881c25a43e7281732f3af1a1c5ae109f9f5646caf3a58925) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.3.5-x86_64.AppImage` | 114,436,600 | — | `ccf1e9e4310a1a2d4b3c0da4e284149ff945dd58905ec667181c81b27c28fcc7` | Linux AppImage |
| `BakuganSetup.exe` *(reused from 1.5.3.4)* | 86,016 | `0x0001EDCA` | `593d469034f0353cb14857dfa623a80daebc2d2f95ff91f4a1d95a273321ee18` | [0/67](https://www.virustotal.com/gui/file/593d469034f0353cb14857dfa623a80daebc2d2f95ff91f4a1d95a273321ee18) |
| `BakuganLauncher.exe` | 956,928 | `0x000F3577` | `95fc6619d69f6018c3d1298d6e03f546cf3d64d724e97ec32a01f7e6adf90380` | [0/70](https://www.virustotal.com/gui/file/95fc6619d69f6018c3d1298d6e03f546cf3d64d724e97ec32a01f7e6adf90380) |
| `BakuganRecomp.exe` | 60,973,056 | `0x03A35F90` | `37c4299ec1ec621d483ce45d5e445c182dc7f3d550beb2dccc1967a2eb063444` | [0/60](https://www.virustotal.com/gui/file/37c4299ec1ec621d483ce45d5e445c182dc7f3d550beb2dccc1967a2eb063444) |
| `BakuganRecomp-US.exe` | 60,973,056 | `0x03A2F899` | `8f7f03c97541f20c69bcd98bc5af742a0edb6af1e2959a90e8a274b0c2e5c872` | [0/69](https://www.virustotal.com/gui/file/8f7f03c97541f20c69bcd98bc5af742a0edb6af1e2959a90e8a274b0c2e5c872) |
| `Uninstall.exe` *(reused from 1.5.3.4)* | 40,960 | `0x0000B6B7` | `d6b2c16a11fcb0f85898824f94896bcdc5a2260cef053436c893173120439e7b` | [0/70](https://www.virustotal.com/gui/file/d6b2c16a11fcb0f85898824f94896bcdc5a2260cef053436c893173120439e7b) |
| `BakuganArena.dll` *(reused from 1.5.3.4)* | 417,792 | `0x00069E7C` | `99591ae4cb7aba2d9f2c24cc6ca0ffcf55a039ef65840d6d9be6889b2b46cd85` | [0/70](https://www.virustotal.com/gui/file/99591ae4cb7aba2d9f2c24cc6ca0ffcf55a039ef65840d6d9be6889b2b46cd85) |
| `BakuganThemes.dll` *(reused from 1.5.3.4)* | 28,672 | `0x00010315` | `b29b2ade90802507f2eb3bbd1244e3dc787c130a1f9b4f027d62c802fef1d7f8` | [0/65](https://www.virustotal.com/gui/file/b29b2ade90802507f2eb3bbd1244e3dc787c130a1f9b4f027d62c802fef1d7f8) |

### Environmental effects and particles in all six arenas (v1.5.2.9)

Heat ripples across **Pyrus**, water splashes across the screen in **Aquos**, gusts sweep through **Ventus**, and dust rises in **Subterra**. In **Darkus**, a circular shadow slowly closes in around the action. In **Haos**, golden sparks light up the arena, and the original radial blur returns when a Bakugan roars. The aiming reticle stays sharp.

| Aquos · Water splashes | Subterra · Dust | Darkus · Circular shadow |
| --- | --- | --- |
| ![Water droplets over the Aquos arena](docs/images/v1.5.2.9/arena-aquos.webp) | ![Dust hanging in the air while aiming in Subterra](docs/images/v1.5.2.9/arena-subterra.webp) | ![Circular shadow around the aiming reticle in Darkus](docs/images/v1.5.2.9/arena-darkus.webp) |

### More changes in v1.5.2.9

- **Cutscenes and shadows.** Real-time cutscenes play at their native pace and stay in sync with the audio. The game uses DXC to compile shaders and falls back to FXC when needed. This update also closes gaps in character shadows and fixes small texture and HUD glitches.
- **Mods.** Open **Mods** in `BakuganLauncher.exe` to download, install or remove the **Nintendo DS soundtrack** (~265 MB) and **Save Editor 1.1** (~11 MB). The full theme plays on repeat as you move between menus. Missing tracks fall back to the PS3 originals. Voices and sound effects stay the same. Close the game before editing a save.
- **Rolling controls.** Press **Cross/A** to jump. Vertical gyro stabilization helps prevent accidental jumps. **Controls → Toggle R2** is off by default. Hold **R2/RT** to steer, or turn the option on to press once to steer and again to release.
- **Launcher and Recomp Store.** **Game language** is now under **Display and graphics**, between Frame generation and HD textures. The updated `recomplauncher.json` adds toggle steering and an option to open the launcher before playing. On Windows, you can also install both mods during setup.

**Upgrading from v1.5.2?** You also get 720p, 1080p (default), 1440p and 4K internal resolutions, a centered 16:9 picture over HDMI, SMAA, FSR 3.1 Frame Generation in compatible battles, and the optional HD Texture Pack 2.0. Earlier updates added six attribute variants, fixed Preyas’s Attribute Roulette and introduced update notices in the launcher.

#### v1.5.2.7

- **Cutscene audio stays in sync.** Long host stalls (shader/PSO compilation, FSR 3.1 context setup, frame generation toggles, swap-chain resize) now hold guest audio consumption and resume it on the same block, so 3D cutscenes no longer drift out of sync.
- **Shadow fixes.** Depth bias is clamped against the shadow map width so back-lit hair, collars and gills stop punching holes in character shadows; raw depth and shadow textures sample with point filtering and zero LOD bias. 720p, 1080p and 4K are included.
- **Every Bakugan in all six attributes.** All 38 shop slots accept Fi/Aquos/Subterra/Haos/Darkus/Ventus, with attribute portraits rewritten inside `D00.ARC` and complete geometry for every partner Bakugan. Preyas, Angelo and Diablo stay Aquos in the shop with their native battle attributes.
- **Minigame fixes.** Preyas's Attribute Roulette always receives three distinct valid attributes and every portrait slot is preloaded; pads without a gyro shake with the raw right stick without moving the mapped stick.
- **HD texture pack and prompts.** The `.hdp` pack respects the per-model budget and publishes size and SHA-256; the launcher, HUD and prompt atlases follow the selected device.
- **Launcher update notice.** `BakuganLauncher.exe` checks the latest GitHub release, compares it with its own version and offers the download page, without blocking the window and without running under RecompLauncher.

### Bakugan in all six attributes

Straight from the shop: the same species with its own attribute colouring, icon
and pricing, ready to fight in any deck.

| Aquos Dragonoid | Ventus Fortress | Darkus Gorem |
| --- | --- | --- |
| ![Aquos Dragonoid](docs/images/v1.5.2.7/dragonoid-aquos.webp) | ![Ventus Fortress](docs/images/v1.5.2.7/fortress-ventus.webp) | ![Darkus Gorem](docs/images/v1.5.2.7/gorem-darkus.webp) |

| Haos Hydranoid | Subterra Skyress | Pyrus Tigrerra |
| --- | --- | --- |
| ![Haos Hydranoid](docs/images/v1.5.2.7/hydranoid-haos.webp) | ![Subterra Skyress](docs/images/v1.5.2.7/skyress-subterra.webp) | ![Pyrus Tigrerra](docs/images/v1.5.2.7/tigrerra-pyrus.webp) |

| Darkus Tentaclear |
| --- |
| ![Darkus Tentaclear](docs/images/v1.5.2.7/tentaclear-darkus.webp) |

#### v1.5.2.5

- **Native internal resolution (720p / 1080p / 1440p / 4K).** Replaces FSR 1.0 upscaling with true internal D3D12 raster scaling (defaults to 1080p), with AMD FSR 3.1 Frame Generation (up to 60 FPS) unlocked across all resolutions and SMAA applied only to the 3D scene before HUD/text.
- **HD Texture Pack 2.0 (optional).** Rebuilt for 4K internal rendering: 76 BC7 DDS textures covering all main bitmap fonts, character portraits, menus, HUD frames and 2D backgrounds at 4K.
- **Display, audio & launcher fixes.** Fullscreen fits 16:9 cleanly without HDMI stretching, WASAPI automatically follows Windows audio output changes/unplugs, graphics filters (`Vivid`/`Anime`, LOD bias, anisotropy) apply reliably, and the launcher scales cleanly on 4K high-DPI displays.

#### v1.5.2

- **NTSC-U `BLUS30356`.** The installer and launcher accept the American disc and start the matching executable; PAL `BLES00758` keeps working.
- **Graphics in the launcher.** Output mode, SMAA, anisotropy, texture LOD bias and colour grade persist in `player.ini` and appear in RecompLauncher. AA now runs after RCAS at output resolution, and the final pass removes banding with a half-LSB dither.
- **Controller profiles and launcher.** Per-device mappings and prompts for PlayStation, Xbox, Nintendo and generic pads, with keymap v3 and a refreshed launcher layout.
- **Pause menu.** `Start` opens and closes the menu while Sixaxis tilt is active.
- **Optional HD texture pack.** Scenery, HUD and effects are downloaded from the mods repository, checked by SHA-256 and stored in the game profile.
- **Recomp Store.** Easy Setup, Linux AppImage support and the same manifest inside the ZIP and the AppImage.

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

See [PC controls and cursor behavior](docs/PC_CONTROLS.md).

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

### VirusTotal verification for v1.5.2.9

All seven files recorded **0 detections**. Compare the SHA-256 of your download with the table. Each result links to its report.

| File | Size | SHA-256 | VirusTotal |
| --- | ---: | --- | ---: |
| `Bakugan-Battle-Brawlers-Recomp-1.5.2.9-win64.zip` | 90,723,948 B | `e0357796a0ac72c978037d1462b14366cc2d1f4c0ef238baf6a2b272af1ae144` | [0/65](https://www.virustotal.com/gui/file/e0357796a0ac72c978037d1462b14366cc2d1f4c0ef238baf6a2b272af1ae144) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.2.9-x86_64.AppImage` | 82,430,456 B | `a5233346bf52b9acf4e838ccb4ad386bf322dc875132bc1b91aef1675b0dc77e` | [0/63](https://www.virustotal.com/gui/file/a5233346bf52b9acf4e838ccb4ad386bf322dc875132bc1b91aef1675b0dc77e) |
| `BakuganRecomp.exe` | 58,603,520 B | `aa817084c943634a5807bd8eb537db4e32aab4b3f84f2737cdacdc230566eceb` | [0/68](https://www.virustotal.com/gui/file/aa817084c943634a5807bd8eb537db4e32aab4b3f84f2737cdacdc230566eceb) |
| `BakuganRecomp-US.exe` | 58,601,472 B | `9c0ab76b58bfd859c8c7588df751d2b7952c78513011e661e87c92476072c6f4` | [0/68](https://www.virustotal.com/gui/file/9c0ab76b58bfd859c8c7588df751d2b7952c78513011e661e87c92476072c6f4) |
| `BakuganLauncher.exe` | 429,056 B | `7f75c7f839e5f6357a4af25fa22c9df789c718c31345a6be956773dd699b5e2b` | [0/66](https://www.virustotal.com/gui/file/7f75c7f839e5f6357a4af25fa22c9df789c718c31345a6be956773dd699b5e2b) |
| `BakuganSetup.exe` | 73,728 B | `e13cf3be145b2aace46a7476b7000fe800590ff4ffffff221fef162fe97d910d` | [0/69](https://www.virustotal.com/gui/file/e13cf3be145b2aace46a7476b7000fe800590ff4ffffff221fef162fe97d910d) |
| `Uninstall.exe` | 34,816 B | `bfdae82f67356e2f5e3cbbf40d280476dc0daccf3a95479398b721bd08a55837` | [0/69](https://www.virustotal.com/gui/file/bfdae82f67356e2f5e3cbbf40d280476dc0daccf3a95479398b721bd08a55837) |

<details>
<summary>Previous release (v1.5.2.7)</summary>

All seven artifacts returned **0 detections** on VirusTotal.

| File | SHA-256 | VirusTotal |
| --- | --- | --- |
| `BakuganRecomp.exe` | `b6f083ae18161d58e4beee2313965a903c0b4796ce03407672fe24c11dea6a99` | [0/67](https://www.virustotal.com/gui/file/b6f083ae18161d58e4beee2313965a903c0b4796ce03407672fe24c11dea6a99) |
| `BakuganRecomp-US.exe` | `7eabb0f703768b323c315369b6b3dd4715cd9ae119ef435c4346b4f3e234f146` | [0/68](https://www.virustotal.com/gui/file/7eabb0f703768b323c315369b6b3dd4715cd9ae119ef435c4346b4f3e234f146) |
| `BakuganLauncher.exe` | `bdcd70ce2f48e51ab71889542888ae9f99c16ab34fff403d76ff83c1221e59a3` | [0/69](https://www.virustotal.com/gui/file/bdcd70ce2f48e51ab71889542888ae9f99c16ab34fff403d76ff83c1221e59a3) |
| `BakuganSetup.exe` | `3df6d8ba7112da565d79523fea88a566d3a76e7a4c28d824dbd69182ff765d54` | [0/69](https://www.virustotal.com/gui/file/3df6d8ba7112da565d79523fea88a566d3a76e7a4c28d824dbd69182ff765d54) |
| `Uninstall.exe` | `b318f398c7945f825e54caac0208ab8f02e8f6690e9a258e4d94d01d41e210a7` | [0/69](https://www.virustotal.com/gui/file/b318f398c7945f825e54caac0208ab8f02e8f6690e9a258e4d94d01d41e210a7) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.2.7-x86_64.AppImage` | `02c7bbcbe47fba7a013798093811697b3d49fa206a7d96f4f4857252ad28a623` | [0/62](https://www.virustotal.com/gui/file/02c7bbcbe47fba7a013798093811697b3d49fa206a7d96f4f4857252ad28a623) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.2.7-win64.zip` | `6036fee2f1ff536da64d7d37dac059304779c777e7638e4e2992d43ff1712ffe` | [0/67](https://www.virustotal.com/gui/file/6036fee2f1ff536da64d7d37dac059304779c777e7638e4e2992d43ff1712ffe) |

</details>

<details>
<summary>Previous release (v1.5.2.5)</summary>

All seven artifacts returned **0 detections** on VirusTotal.

| File | SHA-256 | VirusTotal |
| --- | --- | --- |
| `BakuganRecomp.exe` | `f94e789653d2b4516803db2c57c3a4f44380ced0ec6582415131c6930d6e674f` | [0/68](https://www.virustotal.com/gui/file/f94e789653d2b4516803db2c57c3a4f44380ced0ec6582415131c6930d6e674f) |
| `BakuganRecomp-US.exe` | `8750d029e12c57fbae2d7c1815e84241e1c8e81d15c7aec4aac2587a1100122a` | [0/67](https://www.virustotal.com/gui/file/8750d029e12c57fbae2d7c1815e84241e1c8e81d15c7aec4aac2587a1100122a) |
| `BakuganLauncher.exe` | `3b63b24f7c5fb7bf794b65fb8f6265eadc2ac9ef756ffdbcc6daaee9bd214e51` | [0/69](https://www.virustotal.com/gui/file/3b63b24f7c5fb7bf794b65fb8f6265eadc2ac9ef756ffdbcc6daaee9bd214e51) |
| `BakuganSetup.exe` | `592255c2d765768240e58934fc6fa6c5019fe2fdc052afa76543c6d5291bf81f` | [0/69](https://www.virustotal.com/gui/file/592255c2d765768240e58934fc6fa6c5019fe2fdc052afa76543c6d5291bf81f) |
| `Uninstall.exe` | `897a61716d45c2522059c3017f33844fdcf0f15d703610b644691a83e02ea7cf` | [0/69](https://www.virustotal.com/gui/file/897a61716d45c2522059c3017f33844fdcf0f15d703610b644691a83e02ea7cf) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.2.5-x86_64.AppImage` | `86bc59f4d03a809ba777e8a5b8f7c870f06a89e3bdd4be874e2e0d1161c50bd2` | [0/62](https://www.virustotal.com/gui/file/86bc59f4d03a809ba777e8a5b8f7c870f06a89e3bdd4be874e2e0d1161c50bd2) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.2.5-win64.zip` | `990e2c6e760411f4b7b74cf5465168547a89d30f8fd3029f6232c8dc3fc7d170` | [0/65](https://www.virustotal.com/gui/file/990e2c6e760411f4b7b74cf5465168547a89d30f8fd3029f6232c8dc3fc7d170) |

</details>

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
1. Download the complete release archive **`Bakugan-Battle-Brawlers-Recomp-1.5.3.4-win64.zip`** from the [GitHub release](https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-recomp/releases/tag/v1.5.3.3).
2. Extract the entire ZIP archive into a folder of your choice (keep `payload` beside `BakuganSetup.exe`).
3. Run **`BakuganSetup.exe`** from the extracted directory.
4. Select your **PAL Disc ISO (`BLES00758`)** or **NTSC-U Disc ISO (`BLUS30356`)**, or the extracted **`PS3_GAME`** folder (using **ISO...** or **Folder...**).
5. Choose your installation directory and shortcut preferences (Desktop / Start Menu), then click **Install / Update**. `BakuganSetup.exe` copies the game data and extracts `EBOOT.elf` natively via `SelfExtract` (zero emulator binaries).
6. Launch the game from the shortcut or **`BakuganLauncher.exe`**, adjust graphics/controls, and click **Play**.

### Updating from a Previous Version
1. Close the game and `BakuganLauncher.exe`.
2. Extract the ZIP archive and run **`BakuganSetup.exe`**.
3. Select your existing installation folder and **leave the ISO / folder field blank**. The installer updates the binaries and launcher assets while reusing your decrypted game data and preserving your saves and `player.ini`.

### Linux (AppImage)
- **System requirements**: `umu-launcher` (`umu-run`), `zenity`, `7zip` (`7z`), and a Vulkan 1.3-capable GPU (for `vkd3d-proton` / Direct3D 12).
- **Install and run**:
  ```bash
  chmod +x Bakugan-Battle-Brawlers-Recomp-1.5.3.4-x86_64.AppImage
  ./Bakugan-Battle-Brawlers-Recomp-1.5.3.4-x86_64.AppImage
  ```
- Set Up decrypts `EBOOT.BIN` with the same key material as the Windows installer; a pre-decrypted dump is not required.
- On first launch, it asks for your `.iso` or extracted `PS3_GAME` folder (`BLES00758` PAL or `BLUS30356` NTSC-U), lets you pick a Proton version (`GE-Proton` via `umu-run` by default, `UMU-Proton`, or any local Steam/custom Proton saved in `~/.local/share/BakuganRecomp/linux_proton.conf`), stores game data, prefix, and saves in `~/.local/share/BakuganRecomp/`, and creates Desktop and application menu shortcuts (automatically skipped when managed by Gear Lever or AppImageLauncher). Optional flags: `--play` (launch directly), `--proton` / **"Select Proton Version"** action (change Proton version; `PROTONPATH=...` overrides it), `--setup` (re-run installer) and `--check` (show paths and install state). Run it with `--help` for the full list.
- **SHA-256 (`Bakugan-Battle-Brawlers-Recomp-1.5.3.4-x86_64.AppImage`)**: `e7eee05eb51082f51951b8353d2d9260523305373efebc246d8e370bd6a09eb2`

---

## Controls and Sixaxis

The input bridge supports up to **7 simultaneous ports** across Keyboard, Mouse, and Gamepads (DualShock 4, DualSense, Nintendo Switch Pro, Xbox/XInput, and generic SDL3 controllers). The editable map can be reassigned in **`BakuganLauncher.exe`**; the native PC layout uses the fixed bindings listed in [Native keyboard and mouse](#native-keyboard-and-mouse).

### Keyboard and Mouse

Turn on **Use keyboard and mouse as a controller** to use keyboard and mouse in the game and the save picker. With the option off, gameplay uses physical controllers. F11, F12 and Alt+F4 remain available.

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
