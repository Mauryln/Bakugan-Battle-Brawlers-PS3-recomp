# Bakugan: Battle Brawlers Recomp — v1.5.3.2

> [!WARNING]
> If you downloaded v1.5.3.2 earlier and see broken characters (like EspaÃ±ol), that was an issue in the initial upload. The download link has already been updated with the fixed build—just re-download and reinstall v1.5.3.2 from GitHub Releases (your saves are safe). Sorry for the inconvenience!

> [!WARNING]
> Si descargaste la v1.5.3.2 hace un momento y ves caracteres raros (como EspaÃ±ol), fue un error de empaquetado inicial. Ya lo corregimos y actualizamos el mismo enlace de descarga: solo vuelve a descargar y reinstalar la v1.5.3.2 desde GitHub Releases (tus partidas no se pierden). ¡Disculpa las molestias!

## English

A focused update that fixes several Bakugan model/texture issues, introduces a modular native plugin ABI for the launcher, upgrades Anime Cards to v1.1 as a standalone updatable mod, adds Brazilian Portuguese (`pt-br`) translation support via the Mods catalog, and migrates mod downloads to Backblaze B2 with automatic GitHub fallback.

### What's New
- **Model & Texture Fixes:**
  - **Manion (Aquos / Darkus):** Fixed model, opening animation, recolor, and restricted gold accents to the wings (with violet accents on Darkus).
  - **Fortress (Darkus):** Changed gold accents to purple.
  - **Naga:** Removed leftover Dragonoid texture names.
- **Modular Launcher & Plugin ABI v1:**
  - Added native plugin ABI v1 (`plugin_abi.h` and `launcher_plugins.{h,cpp}`) supporting dynamic plugins from `mods/<id>/mod.json` + DLL.
  - Plugins can dynamically register launcher **themes**, launcher **locales**, and **game languages** (`PS3_LANG`) without recompiling the launcher.
  - Added runtime theming (`launcher_theme.cpp`, Bakugan theme remains default) and `player.ini` support for `[Launcher] Theme`, `[Plugins] Disabled`, and arbitrary locale codes (e.g., `es-419`).
  - Added `kind: "plugin"` support in the Mods catalog (install/update/enable/disable; DLLs load from cache so mod folders remain unlocked).
  - **New Themes Mod (`themes` v1.0):** Native plugin `BakuganThemes.dll` adding **Tokyo Night** and **Tokyo Night Storm**.
- **Anime Cards v1.1 (Updatable Mod):**
  - Now includes the HD Gate Card front (`0ef18737970963bd.png`).
  - Resolved as an updatable mod (`mods/anime_cards` → offline `bundled_mods/anime_cards` → legacy `assets/launcher/cards`).
  - Removed `assets/launcher/cards` from the installer payload in favor of `payload/bundled_mods/anime_cards`.
  - Automatic migration cleans up legacy `.packs/fix_hd_anime_cards.meta` files and `anime_cards_reference`.
- **Brazilian Portuguese (`pt-br`) Translation Mod:**
  - Available to download directly from the launcher's **Mods** tab (v1.1).
  - Credit and thanks to **Placionda** (`https://www.youtube.com/@placionda`) for the `Bakugan_PTBR_RC2_Dev` translation project.
- **Backblaze B2 Mod Storage:**
  - All 10 current mods (`hd_textures` 2.1, `ds_music` 1.0, `save_editor` 1.1, `white_naga` 1.0, `alice_hal_g` 1.0, `female_mc` 1.0, `anime_cards` 1.1, `challenge_mode` 1.1, `themes` 1.0, and `pt_br` 1.1) are now hosted on Backblaze B2 for fast direct downloads.
  - `BakuganLauncher.exe` tries `b2_url` first and automatically falls back to GitHub (`url`) if any network, HTTP, or SHA-256 verification error occurs.

### Verification & VirusTotal (`0/74` on all Windows artifacts)

| Artifact | Size (bytes) | PE Checksum | SHA-256 | VirusTotal |
|---|---:|---:|---|---|
| `BakuganRecomp.exe` | 60,092,416 | `0x395A4CD` | `782cfaffcc9fa0194ab4bcd4a1aefb2dca31e14f4a3ca70745114de6cdb79929` | [0/74](https://www.virustotal.com/gui/file/782cfaffcc9fa0194ab4bcd4a1aefb2dca31e14f4a3ca70745114de6cdb79929) |
| `BakuganRecomp-US.exe` | 60,075,008 | `0x39517E6` | `6a7269a00a4b9fe7cbc0396e250fb208df66cba7bd63563667db18fcdf538ee7` | [0/74](https://www.virustotal.com/gui/file/6a7269a00a4b9fe7cbc0396e250fb208df66cba7bd63563667db18fcdf538ee7) |
| `BakuganLauncher.exe` | 876,544 | `0xE173A` | `82a5aac42a21d85935d90d40c93d772ec578fc61879967f4197b14a498402216` | [0/74](https://www.virustotal.com/gui/file/82a5aac42a21d85935d90d40c93d772ec578fc61879967f4197b14a498402216) |
| `BakuganThemes.dll` | 104,448 | `0x23DBE` | `4688a911646546a50ed81cf07c1eccd1f7ddadadd9ab5dad46f6cb8a218b80c7` | [0/74](https://www.virustotal.com/gui/file/4688a911646546a50ed81cf07c1eccd1f7ddadadd9ab5dad46f6cb8a218b80c7) |
| `BakuganSetup.exe` | 78,848 | `0x22666` | `79415d902f287396b1fd9cc6496d433383755bb19f0c3b3d40becf5984a3f16e` | [0/74](https://www.virustotal.com/gui/file/79415d902f287396b1fd9cc6496d433383755bb19f0c3b3d40becf5984a3f16e) |
| `Uninstall.exe` | 34,816 | `0x166C6` | `614d1522413fff8ed2cc2c4d960c01c0a9d4ee3de5c56fabc830900ef75df78b` | [0/74](https://www.virustotal.com/gui/file/614d1522413fff8ed2cc2c4d960c01c0a9d4ee3de5c56fabc830900ef75df78b) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.3.2-win64.zip` | 158,617,786 | N/A | `0b3dd0a693a3b9516aa65b419da1b4beb50cf10113f0873fc6e3410665b63137` | [0/74](https://www.virustotal.com/gui/file/0b3dd0a693a3b9516aa65b419da1b4beb50cf10113f0873fc6e3410665b63137) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.3.2-x86_64.AppImage` | 128,297,464 | N/A | `b90758bdf7ced350bc7586225f79372fe712c63a1f29fd3f4b03a87594495fd9` | Linux AppImage |

---

## Español

Una actualización enfocada que corrige varios problemas de modelos y texturas de Bakugan, introduce un ABI nativo de plugins para el launcher, actualiza Anime Cards a v1.1 como mod independiente actualizable, añade soporte para la traducción al portugués brasileño (`pt-br`) desde el catálogo de Mods y migra las descargas de mods a Backblaze B2 con respaldo automático en GitHub.

### Novedades
- **Correcciones de modelos y texturas:**
  - **Manion (Aquos / Darkus):** Corregidos el modelo, la apertura, el recolor y el dorado restringido solo a las alas (con detalles violeta en Darkus).
  - **Fortress (Darkus):** Cambiados los acentos dorados a morado.
  - **Naga:** Eliminados nombres residuales de texturas de Dragonoid.
- **Launcher modular y ABI de plugins v1:**
  - Nuevo ABI nativo v1 (`plugin_abi.h` y `launcher_plugins.{h,cpp}`) que carga plugins dinámicos desde `mods/<id>/mod.json` + DLL.
  - Los plugins pueden registrar dinámicamente **temas**, **idiomas del launcher** e **idiomas del juego** (`PS3_LANG`) sin recompilar el launcher.
  - Temas y paleta ahora en tiempo de ejecución (`launcher_theme.cpp`, tema Bakugan por defecto) y soporte en `player.ini` para `[Launcher] Theme`, `[Plugins] Disabled` y códigos de idioma arbitrarios (ej. `es-419`).
  - Catálogo de Mods con soporte `kind: "plugin"` (instalar/actualizar/activar/quitar; la DLL se carga desde caché para no bloquear la carpeta del mod).
  - **Nuevo mod Themes (`themes` v1.0):** Plugin nativo `BakuganThemes.dll` con **Tokyo Night** y **Tokyo Night Storm**.
- **Anime Cards v1.1 (mod actualizable):**
  - Incluye el frente HD de la carta Gate (`0ef18737970963bd.png`).
  - Se resuelve como mod actualizable (`mods/anime_cards` → `bundled_mods/anime_cards` offline → legado `assets/launcher/cards`).
  - Retirado `assets/launcher/cards` del payload del instalador en favor de `payload/bundled_mods/anime_cards`.
  - Migración automática que limpia `.packs/fix_hd_anime_cards.meta` y `anime_cards_reference`.
- **Traducción al portugués brasileño (`pt-br`):**
  - Disponible para descargar directamente desde la pestaña **Mods** del launcher (v1.1).
  - Créditos y agradecimiento a **Placionda** (`https://www.youtube.com/@placionda`) por el proyecto de traducción `Bakugan_PTBR_RC2_Dev`.
- **Almacenamiento de mods en Backblaze B2:**
  - Los 10 mods actuales (`hd_textures` 2.1, `ds_music` 1.0, `save_editor` 1.1, `white_naga` 1.0, `alice_hal_g` 1.0, `female_mc` 1.0, `anime_cards` 1.1, `challenge_mode` 1.1, `themes` 1.0 y `pt_br` 1.1) ya están alojados en Backblaze B2 para descargas directas y rápidas.
  - `BakuganLauncher.exe` intenta primero `b2_url` y recurre automáticamente a GitHub (`url`) si falla la red, HTTP o la verificación SHA-256.
