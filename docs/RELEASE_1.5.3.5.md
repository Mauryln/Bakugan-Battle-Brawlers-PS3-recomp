# Bakugan: Battle Brawlers Recomp — v1.5.3.5 (Mods Hotfix)

> Jump to: [English](#english) · [Español](#español) · [Português (BR)](#português-br)

---

## English

Emergency mod-compatibility hotfix on top of **v1.5.3.4** for **PAL (`BLES00758`)** and **NTSC-U (`BLUS30356`)**.

### What's Fixed

1. **HD Character Selector Textures in `bundled_mods\alice_hal_g\hd_textures` (`rsx_d3d12_backend.c`):** Added `%PS3_EXTRA_PLAYERS%\hd_textures` and `<exe_dir>\bundled_mods\*\hd_textures` to `hd_tex_collect_roots()` so bundled mod HD deltas (including Alice & Hal-G's 7 localized 4K selector `.hdp` files) are discovered and applied automatically.
2. **Alice & Hal-G Coexistence with Female MC (`0x000576C0`, `extra_players_hooks.inc` + `mc_bridge.cpp`):** Chained `bakugan_extra_player_load()` from `hook_cplayermodel_load_000576C0()` before `refresh_player_model_slots()`, fixing the hook collision that caused Alice and Hal-G to fall back to Masquerade and Marduk in battle whenever Female MC was active.
3. **Female MC 1.3.4 Catalog Compatibility (`mod_catalog.h`):** Updated `is_port_compatible()` to accept `>= 1.5.3.4` instead of exact equality with `1.5.3.4`.
4. **`PS3_MOD_FEMALE_MC` Export on `>= 1.5.3.4` (`player_config.cpp`):** Removed the second exact-equality check (`BAKUGAN_VERSION != female_mc_port`) in `pal_pack()` so `BakuganLauncher.exe` v1.5.3.5 exports `PS3_MOD_FEMALE_MC=1` cleanly.

### SHA-256 & VirusTotal Verification (v1.5.3.5)

All 8 Windows release artifacts recorded **0 detections (`0/XX`)** on VirusTotal API v3 (4 clean binaries reused byte-for-byte from `v1.5.3.4`; 4 new artifacts scanned directly on VirusTotal API v3):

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

---

## Español

Hotfix de emergencia de compatibilidad de mods sobre **v1.5.3.4** para **PAL (`BLES00758`)** y **NTSC-U (`BLUS30356`)**.

### Correcciones incluidas

1. **Selector HD de `bundled_mods\alice_hal_g\hd_textures` (`rsx_d3d12_backend.c`):** añadido el escaneo de `%PS3_EXTRA_PLAYERS%\hd_textures` y `<exe_dir>\bundled_mods\*\hd_textures` en `hd_tex_collect_roots()` para que los 7 `.hdp` 4K del selector modificado por Alice y Hal-G se apliquen automáticamente.
2. **Alice y Hal-G con Female MC (`0x000576C0`, `extra_players_hooks.inc` + `mc_bridge.cpp`):** encadenado `bakugan_extra_player_load()` antes de `refresh_player_model_slots()` dentro de `hook_cplayermodel_load_000576C0()`, corrigiendo la colisión de hooks que hacía que Alice y Hal-G cargaran a Masquerade y Marduk en combate al tener Female MC activo.
3. **Compatibilidad de Female MC 1.3.4 (`mod_catalog.h`):** `is_port_compatible()` ahora acepta `>= 1.5.3.4` en lugar de igualdad exacta con `1.5.3.4`.
4. **Exportación de `PS3_MOD_FEMALE_MC` (`player_config.cpp`):** eliminada la segunda igualdad exacta (`BAKUGAN_VERSION != female_mc_port`) en `pal_pack()` para aceptar `>= 1.5.3.4` desde `BakuganLauncher.exe`.

### Verificación SHA-256 y VirusTotal (v1.5.3.5)

Los 8 artefactos de Windows registraron **0 detecciones (`0/XX`)** en VirusTotal API v3 (4 binarios limpios reutilizados byte a byte de `v1.5.3.4` y 4 artefactos nuevos escaneados en VirusTotal API v3):

| Artefacto | Bytes | Checksum PE | SHA-256 | VirusTotal |
| --- | ---: | --- | --- | ---: |
| `Bakugan-Battle-Brawlers-Recomp-1.5.3.5-win64.zip` | 126,102,571 | — | `658fa63fab8c599a881c25a43e7281732f3af1a1c5ae109f9f5646caf3a58925` | [0/64](https://www.virustotal.com/gui/file/658fa63fab8c599a881c25a43e7281732f3af1a1c5ae109f9f5646caf3a58925) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.3.5-x86_64.AppImage` | 114,436,600 | — | `ccf1e9e4310a1a2d4b3c0da4e284149ff945dd58905ec667181c81b27c28fcc7` | Linux AppImage |
| `BakuganSetup.exe` *(reutilizado de 1.5.3.4)* | 86,016 | `0x0001EDCA` | `593d469034f0353cb14857dfa623a80daebc2d2f95ff91f4a1d95a273321ee18` | [0/67](https://www.virustotal.com/gui/file/593d469034f0353cb14857dfa623a80daebc2d2f95ff91f4a1d95a273321ee18) |
| `BakuganLauncher.exe` | 956,928 | `0x000F3577` | `95fc6619d69f6018c3d1298d6e03f546cf3d64d724e97ec32a01f7e6adf90380` | [0/70](https://www.virustotal.com/gui/file/95fc6619d69f6018c3d1298d6e03f546cf3d64d724e97ec32a01f7e6adf90380) |
| `BakuganRecomp.exe` | 60,973,056 | `0x03A35F90` | `37c4299ec1ec621d483ce45d5e445c182dc7f3d550beb2dccc1967a2eb063444` | [0/60](https://www.virustotal.com/gui/file/37c4299ec1ec621d483ce45d5e445c182dc7f3d550beb2dccc1967a2eb063444) |
| `BakuganRecomp-US.exe` | 60,973,056 | `0x03A2F899` | `8f7f03c97541f20c69bcd98bc5af742a0edb6af1e2959a90e8a274b0c2e5c872` | [0/69](https://www.virustotal.com/gui/file/8f7f03c97541f20c69bcd98bc5af742a0edb6af1e2959a90e8a274b0c2e5c872) |
| `Uninstall.exe` *(reutilizado de 1.5.3.4)* | 40,960 | `0x0000B6B7` | `d6b2c16a11fcb0f85898824f94896bcdc5a2260cef053436c893173120439e7b` | [0/70](https://www.virustotal.com/gui/file/d6b2c16a11fcb0f85898824f94896bcdc5a2260cef053436c893173120439e7b) |
| `BakuganArena.dll` *(reutilizado de 1.5.3.4)* | 417,792 | `0x00069E7C` | `99591ae4cb7aba2d9f2c24cc6ca0ffcf55a039ef65840d6d9be6889b2b46cd85` | [0/70](https://www.virustotal.com/gui/file/99591ae4cb7aba2d9f2c24cc6ca0ffcf55a039ef65840d6d9be6889b2b46cd85) |
| `BakuganThemes.dll` *(reutilizado de 1.5.3.4)* | 28,672 | `0x00010315` | `b29b2ade90802507f2eb3bbd1244e3dc787c130a1f9b4f027d62c802fef1d7f8` | [0/65](https://www.virustotal.com/gui/file/b29b2ade90802507f2eb3bbd1244e3dc787c130a1f9b4f027d62c802fef1d7f8) |

---

## Português (BR)

Hotfix de emergência de compatibilidade de mods sobre a **v1.5.3.4** para **PAL (`BLES00758`)** e **NTSC-U (`BLUS30356`)**.

### Correções incluídas

1. **Seletor HD em `bundled_mods\alice_hal_g\hd_textures` (`rsx_d3d12_backend.c`):** adicionada a varredura de `%PS3_EXTRA_PLAYERS%\hd_textures` e `<exe_dir>\bundled_mods\*\hd_textures` em `hd_tex_collect_roots()` para aplicar automaticamente os 7 arquivos `.hdp` 4K do seletor de personagens de Alice e Hal-G.
2. **Alice e Hal-G com Female MC (`0x000576C0`, `extra_players_hooks.inc` + `mc_bridge.cpp`):** encadeado `bakugan_extra_player_load()` antes de `refresh_player_model_slots()`, corrigindo a colisão de hooks que fazia Alice e Hal-G carregarem Masquerade e Marduk em batalha com a Female MC ativa.
3. **Compatibilidade da Female MC 1.3.4 (`mod_catalog.h`):** `is_port_compatible()` agora aceita `>= 1.5.3.4`.
4. **Exportação de `PS3_MOD_FEMALE_MC` (`player_config.cpp`):** removida a segunda verificação de igualdade exata (`BAKUGAN_VERSION != female_mc_port`) para aceitar `>= 1.5.3.4`.

### Verificação SHA-256 e VirusTotal (v1.5.3.5)

Todos os 8 artefatos de Windows registraram **0 detecções (`0/XX`)** no VirusTotal API v3:

| Arquivo | Bytes | Checksum PE | SHA-256 | VirusTotal |
| --- | ---: | --- | --- | ---: |
| `Bakugan-Battle-Brawlers-Recomp-1.5.3.5-win64.zip` | 126,102,571 | — | `658fa63fab8c599a881c25a43e7281732f3af1a1c5ae109f9f5646caf3a58925` | [0/64](https://www.virustotal.com/gui/file/658fa63fab8c599a881c25a43e7281732f3af1a1c5ae109f9f5646caf3a58925) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.3.5-x86_64.AppImage` | 114,436,600 | — | `ccf1e9e4310a1a2d4b3c0da4e284149ff945dd58905ec667181c81b27c28fcc7` | Linux AppImage |
| `BakuganSetup.exe` *(reutilizado da 1.5.3.4)* | 86,016 | `0x0001EDCA` | `593d469034f0353cb14857dfa623a80daebc2d2f95ff91f4a1d95a273321ee18` | [0/67](https://www.virustotal.com/gui/file/593d469034f0353cb14857dfa623a80daebc2d2f95ff91f4a1d95a273321ee18) |
| `BakuganLauncher.exe` | 956,928 | `0x000F3577` | `95fc6619d69f6018c3d1298d6e03f546cf3d64d724e97ec32a01f7e6adf90380` | [0/70](https://www.virustotal.com/gui/file/95fc6619d69f6018c3d1298d6e03f546cf3d64d724e97ec32a01f7e6adf90380) |
| `BakuganRecomp.exe` | 60,973,056 | `0x03A35F90` | `37c4299ec1ec621d483ce45d5e445c182dc7f3d550beb2dccc1967a2eb063444` | [0/60](https://www.virustotal.com/gui/file/37c4299ec1ec621d483ce45d5e445c182dc7f3d550beb2dccc1967a2eb063444) |
| `BakuganRecomp-US.exe` | 60,973,056 | `0x03A2F899` | `8f7f03c97541f20c69bcd98bc5af742a0edb6af1e2959a90e8a274b0c2e5c872` | [0/69](https://www.virustotal.com/gui/file/8f7f03c97541f20c69bcd98bc5af742a0edb6af1e2959a90e8a274b0c2e5c872) |
| `Uninstall.exe` *(reutilizado da 1.5.3.4)* | 40,960 | `0x0000B6B7` | `d6b2c16a11fcb0f85898824f94896bcdc5a2260cef053436c893173120439e7b` | [0/70](https://www.virustotal.com/gui/file/d6b2c16a11fcb0f85898824f94896bcdc5a2260cef053436c893173120439e7b) |
| `BakuganArena.dll` *(reutilizado da 1.5.3.4)* | 417,792 | `0x00069E7C` | `99591ae4cb7aba2d9f2c24cc6ca0ffcf55a039ef65840d6d9be6889b2b46cd85` | [0/70](https://www.virustotal.com/gui/file/99591ae4cb7aba2d9f2c24cc6ca0ffcf55a039ef65840d6d9be6889b2b46cd85) |
| `BakuganThemes.dll` *(reutilizado da 1.5.3.4)* | 28,672 | `0x00010315` | `b29b2ade90802507f2eb3bbd1244e3dc787c130a1f9b4f027d62c802fef1d7f8` | [0/65](https://www.virustotal.com/gui/file/b29b2ade90802507f2eb3bbd1244e3dc787c130a1f9b4f027d62c802fef1d7f8) |
