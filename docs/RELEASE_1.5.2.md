# Bakugan Battle Brawlers Recomp v1.5.2

[English](#english) · [Español](#español) · [GitHub Release](https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-recomp/releases/tag/v1.5.2)

## English

Windows x64 build `1.5.2.0` and Linux AppImage. First release with the NTSC-U disc (`BLUS30356`) and with RecompLauncher support on both systems.

### Highlights

- **NTSC-U support (`BLUS30356`).** The installer accepts a PAL `BLES00758` or an American `BLUS30356` ISO/folder, extracts the matching `EBOOT.elf`, and the launcher starts `BakuganRecomp-US.exe` or `BakuganRecomp.exe` from `region.ini`/`PARAM.SFO`. A build refuses the other region's ELF instead of dispatching wrong addresses. NTSC-U offers English and French only; saves and trophies follow the detected title.
- **Graphics settings in the launcher.** Output resolution, display mode, SMAA, anisotropy, **texture LOD bias** (`0` to `-1`) and **colour grade** (`off`/`vivid`/`anime`) are saved in `player.ini` and exposed in RecompLauncher.
- **Cleaner image.** Morphological AA now detects chroma-only edges and runs after RCAS at output resolution without the post-upscale viewport offset. The final pass optionally adds a half-LSB dither to remove banding (`PS3_DEBAND=0` restores the old colour). Native video frames are scaled on the GPU.
- **Pause menu fix.** `Start` opens and closes the pause menu even while Sixaxis tilt is moving the right stick; the pending edge is written as exactly `0x800` only when the pause task polls it.
- **Controller profiles and keymap v3.** Each pad resolves to a PlayStation, Xbox, Nintendo or Generic profile; face buttons, prompts and per-profile bindings follow the device. `player.ini` migrates once to keymap v3, with the new profile sections and binding layout.
- **Launcher refresh.** New layout and visual pass, per-profile mapping editor, connected device name, HD install button and Sixaxis/mouse sliders.
- **HD texture pack (optional).** Upscaled scenery, HUD and effects, downloaded from the separate mods repository, verified by SHA-256 and stored in the game profile (`{data}/mods/hd_textures`). The launcher has a checkbox and an Install/Remove button; RecompLauncher offers it as an optional Set Up tick. Characters, clothes and cards stay on the original textures.
- **Linux decryption parity.** The AppImage carries the same SELF key material as the Windows installer and decrypts `EBOOT.BIN` during Set Up, so a pre-decrypted dump is not required.
- **Recomp Store / RecompLauncher.** `recomplauncher.json` ships in the Windows ZIP and inside the AppImage, with Easy Setup (`game` input and `prepare`), Windows and Linux start programs, Linux system requirements, saves, cache, mods actions and the graphics settings above.

### Install / Upgrade

- **Fresh install:** extract the complete ZIP (`BakuganSetup.exe` needs `payload/` beside it), run `BakuganSetup.exe`, select your own `.iso` or extracted `PS3_GAME` folder (`BLES00758` or `BLUS30356`), and click **Install / Update**.
- **Upgrade from v1.2.0 – v1.5.1.1:** close the game and launcher, extract the ZIP, run `BakuganSetup.exe`, select your existing install folder and leave the ISO/folder field blank. Saves, `player.ini`, trophies and mods are preserved.

### Linux (AppImage)

`Bakugan-Battle-Brawlers-Recomp-1.5.2-x86_64.AppImage` wraps the same `payload/` as the Windows ZIP and runs it through `umu-run`/Proton.

- **Requirements:** `umu-launcher` (`umu-run`), `zenity`, `7zip` (`7z`), and a Vulkan 1.3-capable GPU for `vkd3d-proton` / Direct3D 12.
- **Install and run:**
  ```bash
  chmod +x Bakugan-Battle-Brawlers-Recomp-1.5.2-x86_64.AppImage
  ./Bakugan-Battle-Brawlers-Recomp-1.5.2-x86_64.AppImage
  ```
- The AppImage also implements the RecompLauncher contract: `--prepare --game=… --data=…` prepares the game data without a window, `--play --game … --data …` starts the regional executable, and the optional HD pack is downloaded with SHA-256 verification. Standalone use keeps the ISO/folder wizard and `~/.local/share/BakuganRecomp`.

### Verification

Builds: clang-cl and Ninja, Release `/O2`, CFG/ASLR/DEP/high-entropy VA; the launcher is built with MSVC `/MT` using the v1.5.1 recipe. `BakuganSetup.exe` and `Uninstall.exe` are rebuilt for `1.5.2.0`.

| File | SHA-256 | VirusTotal |
| --- | --- | --- |
| `BakuganRecomp.exe` | `ce231873d7544270bc9bb9f0a3ab3938c59efddd12fb2c79f81926d281135565` | [0/73](https://www.virustotal.com/gui/file/ce231873d7544270bc9bb9f0a3ab3938c59efddd12fb2c79f81926d281135565) |
| `BakuganRecomp-US.exe` | `0c56db8b7136fa0b1bfcc3653fa30a8b89ab7b30aad41e14ad87cb5c09e2f04b` | [0/73](https://www.virustotal.com/gui/file/0c56db8b7136fa0b1bfcc3653fa30a8b89ab7b30aad41e14ad87cb5c09e2f04b) |
| `BakuganLauncher.exe` | `79fc9e826bdec86c1e98439f79dc59aa521c9a0092fa7225a9658b19d9d26fe3` | [0/73](https://www.virustotal.com/gui/file/79fc9e826bdec86c1e98439f79dc59aa521c9a0092fa7225a9658b19d9d26fe3) |
| `BakuganSetup.exe` | `ada4e75f92e2e7d196f55d3d4e6164549ee068b812ebed6a44b9f49b95cdec6a` | [0/73](https://www.virustotal.com/gui/file/ada4e75f92e2e7d196f55d3d4e6164549ee068b812ebed6a44b9f49b95cdec6a) |
| `Uninstall.exe` | `24143035883ddce08530f3cc2751339d95e0501ff242c162ee49e7e4b7d343a9` | [0/73](https://www.virustotal.com/gui/file/24143035883ddce08530f3cc2751339d95e0501ff242c162ee49e7e4b7d343a9) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.2-x86_64.AppImage` | `44418e1cef5d514be3815679ffc5409e63c6b9f7540fd6cdbaed34cdfa3b2b71` | [0/73](https://www.virustotal.com/gui/file/44418e1cef5d514be3815679ffc5409e63c6b9f7540fd6cdbaed34cdfa3b2b71) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.2-win64.zip` | `cf42167e9a7b559428a7a656ff24be6dab44be7997db7f16afee29355282b1d8` | [0/73](https://www.virustotal.com/gui/file/cf42167e9a7b559428a7a656ff24be6dab44be7997db7f16afee29355282b1d8) |

`Bakugan-Battle-Brawlers-Recomp-1.5.2-win64.zip` SHA-256: `cf42167e9a7b559428a7a656ff24be6dab44be7997db7f16afee29355282b1d8`






## Español

Compilación `1.5.2.0` para Windows x64 y AppImage de Linux. Primera versión con el disco NTSC-U (`BLUS30356`) y con soporte de RecompLauncher en ambos sistemas.

### Novedades

- **Soporte NTSC-U (`BLUS30356`).** El instalador acepta una ISO o carpeta PAL `BLES00758` o americana `BLUS30356`, extrae el `EBOOT.elf` correspondiente y el launcher arranca `BakuganRecomp-US.exe` o `BakuganRecomp.exe` según `region.ini`/`PARAM.SFO`. Un ejecutable rechaza el ELF de la otra región en vez de ejecutar direcciones equivocadas. NTSC-U solo ofrece inglés y francés; partidas y trofeos usan el título detectado.
- **Ajustes gráficos en el launcher.** Resolución de salida, modo de ventana, SMAA, anisotropía, **sesgo LOD** (`0` a `-1`) y **color** (`off`/`vivid`/`anime`) se guardan en `player.ini` y se exponen en RecompLauncher.
- **Imagen más limpia.** El AA morfológico detecta bordes solo de croma y corre después de RCAS a la resolución de salida, sin el desplazamiento del viewport tras el upscale. La pasada final añade un dither de medio LSB para quitar bandas (`PS3_DEBAND=0` recupera el color anterior). El vídeo nativo se escala en la GPU.
- **Arreglo del menú de pausa.** `Start` abre y cierra la pausa aunque la inclinación Sixaxis mueva el stick derecho; el flanco pendiente se escribe como `0x800` exacto solo cuando la tarea de pausa lo consulta.
- **Perfiles de mando y keymap v3.** Cada mando se resuelve como perfil PlayStation, Xbox, Nintendo o genérico; los botones, los iconos y los bindeos por perfil siguen al dispositivo. `player.ini` migra una vez a keymap v3, con las nuevas secciones de perfil y el nuevo formato de asignaciones.
- **Renovación del launcher.** Nueva disposición y pasada visual, editor de mapeo por perfil, nombre del mando conectado, botón de instalación HD y sliders de Sixaxis/ratón.
- **Pack HD opcional.** Escenarios, HUD y efectos ampliados, descargados del repositorio de mods, verificados por SHA-256 y guardados en el perfil (`{data}/mods/hd_textures`). El launcher tiene casilla y botón Instalar/Quitar; RecompLauncher lo ofrece como tick opcional del Set Up. Personajes, ropa y cartas mantienen las texturas originales.
- **Descifrado en Linux.** El AppImage lleva el mismo material de claves SELF que el instalador de Windows y descifra `EBOOT.BIN` durante el Set Up, así que no hace falta un dump previamente descifrado.
- **Recomp Store / RecompLauncher.** `recomplauncher.json` viaja en el ZIP de Windows y dentro del AppImage, con Easy Setup (input `game` y `prepare`), programas de arranque para Windows y Linux, requisitos de Linux, partidas, caché, acciones de mods y los ajustes gráficos anteriores.

### Instalar / Actualizar

- **Instalación nueva:** extrae el ZIP completo (`BakuganSetup.exe` necesita `payload/` al lado), ejecuta `BakuganSetup.exe`, selecciona tu `.iso` o carpeta `PS3_GAME` (`BLES00758` o `BLUS30356`) y pulsa **Instalar / Actualizar**.
- **Actualizar desde v1.2.0 – v1.5.1.1:** cierra el juego y el launcher, extrae el ZIP, ejecuta `BakuganSetup.exe`, selecciona tu carpeta instalada y deja vacío el campo ISO/carpeta. Se conservan partidas, `player.ini`, trofeos y mods.

### Linux (AppImage)

`Bakugan-Battle-Brawlers-Recomp-1.5.2-x86_64.AppImage` envuelve el mismo `payload/` que el ZIP de Windows y lo ejecuta con `umu-run`/Proton.

- **Requisitos:** `umu-launcher` (`umu-run`), `zenity`, `7zip` (`7z`) y GPU compatible con Vulkan 1.3 para `vkd3d-proton` / Direct3D 12.
- **Instalar y ejecutar:**
  ```bash
  chmod +x Bakugan-Battle-Brawlers-Recomp-1.5.2-x86_64.AppImage
  ./Bakugan-Battle-Brawlers-Recomp-1.5.2-x86_64.AppImage
  ```
- El AppImage también implementa el contrato de RecompLauncher: `--prepare --game=… --data=…` prepara los datos sin ventana, `--play --game … --data …` arranca el ejecutable regional y el pack HD opcional se descarga con verificación SHA-256. El uso standalone conserva el asistente de ISO/carpeta y `~/.local/share/BakuganRecomp`.

### Verificación

Compilación: clang-cl y Ninja, Release `/O2`, CFG/ASLR/DEP/high-entropy VA; el launcher se compila con MSVC `/MT` usando la receta de la v1.5.1. `BakuganSetup.exe` y `Uninstall.exe` se reconstruyen para `1.5.2.0`.

| Archivo | SHA-256 | VirusTotal |
| --- | --- | --- |
| `BakuganRecomp.exe` | `ce231873d7544270bc9bb9f0a3ab3938c59efddd12fb2c79f81926d281135565` | [0/73](https://www.virustotal.com/gui/file/ce231873d7544270bc9bb9f0a3ab3938c59efddd12fb2c79f81926d281135565) |
| `BakuganRecomp-US.exe` | `0c56db8b7136fa0b1bfcc3653fa30a8b89ab7b30aad41e14ad87cb5c09e2f04b` | [0/73](https://www.virustotal.com/gui/file/0c56db8b7136fa0b1bfcc3653fa30a8b89ab7b30aad41e14ad87cb5c09e2f04b) |
| `BakuganLauncher.exe` | `79fc9e826bdec86c1e98439f79dc59aa521c9a0092fa7225a9658b19d9d26fe3` | [0/73](https://www.virustotal.com/gui/file/79fc9e826bdec86c1e98439f79dc59aa521c9a0092fa7225a9658b19d9d26fe3) |
| `BakuganSetup.exe` | `ada4e75f92e2e7d196f55d3d4e6164549ee068b812ebed6a44b9f49b95cdec6a` | [0/73](https://www.virustotal.com/gui/file/ada4e75f92e2e7d196f55d3d4e6164549ee068b812ebed6a44b9f49b95cdec6a) |
| `Uninstall.exe` | `24143035883ddce08530f3cc2751339d95e0501ff242c162ee49e7e4b7d343a9` | [0/73](https://www.virustotal.com/gui/file/24143035883ddce08530f3cc2751339d95e0501ff242c162ee49e7e4b7d343a9) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.2-x86_64.AppImage` | `44418e1cef5d514be3815679ffc5409e63c6b9f7540fd6cdbaed34cdfa3b2b71` | [0/73](https://www.virustotal.com/gui/file/44418e1cef5d514be3815679ffc5409e63c6b9f7540fd6cdbaed34cdfa3b2b71) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.2-win64.zip` | `cf42167e9a7b559428a7a656ff24be6dab44be7997db7f16afee29355282b1d8` | [0/73](https://www.virustotal.com/gui/file/cf42167e9a7b559428a7a656ff24be6dab44be7997db7f16afee29355282b1d8) |

`Bakugan-Battle-Brawlers-Recomp-1.5.2-win64.zip` SHA-256: `cf42167e9a7b559428a7a656ff24be6dab44be7997db7f16afee29355282b1d8`
