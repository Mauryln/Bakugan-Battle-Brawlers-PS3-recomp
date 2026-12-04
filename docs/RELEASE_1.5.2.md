# Bakugan Battle Brawlers Recomp v1.5.2

[English](#english) · [Español](#español) · [GitHub Release](https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-recomp/releases/tag/v1.5.2)

## English

Windows x64 build `1.5.2.0` and Linux AppImage. First release with the NTSC-U disc (`BLUS30356`) and with RecompLauncher support on both systems.

### Highlights

- **NTSC-U support (`BLUS30356`).** The installer accepts a PAL `BLES00758` or an American `BLUS30356` ISO/folder, extracts the matching `EBOOT.elf`, and the launcher starts `BakuganRecomp-US.exe` or `BakuganRecomp.exe` from `region.ini`/`PARAM.SFO`. A build refuses the other region's ELF instead of dispatching wrong addresses. NTSC-U offers English and French only; saves and trophies follow the detected title.
- **Graphics settings in the launcher.** Output resolution, display mode, SMAA, anisotropy, **texture LOD bias** (`0` to `-1`) and **colour grade** (`off`/`vivid`/`anime`) are saved in `player.ini` and exposed in RecompLauncher.
- **Cleaner image.** Morphological AA now detects chroma-only edges and runs after RCAS at output resolution without the post-upscale viewport offset. The final pass optionally adds a half-LSB dither to remove banding (`PS3_DEBAND=0` restores the old colour). Native video frames are scaled on the GPU.
- **Pause menu fix.** `Start` opens and closes the pause menu even while Sixaxis tilt is moving the right stick; the pending edge is written as exactly `0x800` only when the pause task polls it.
- **HD texture pack (optional).** Upscaled scenery, HUD and effects, downloaded from the separate mods repository, verified by SHA-256 and stored in the game profile (`{data}/mods/hd_textures`). The launcher has a checkbox and an Install/Remove button; RecompLauncher offers it as an optional Set Up tick. Characters, clothes and cards stay on the original textures.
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
| `BakuganRecomp.exe` | `50b405a1892dae7b0e8092e2b5403add19561caa8fa744d21ec5abd5fe76c5f3` | PENDING |
| `BakuganRecomp-US.exe` | `6207afad10a7547a11621beb6e36a74f981b12bc70d464a030e4051d8afbfc94` | PENDING |
| `BakuganLauncher.exe` | `cb4722834851ae2fc84b23d76dd37c4c69d47ab0022c574bd8d4c20955b3c7b5` | PENDING |
| `BakuganSetup.exe` | `5c629c7813ecbfae69fac1e8bc7aba62dba43df186d8b8b6c40f7f3031c8915a` | PENDING |
| `Uninstall.exe` | `3963db824c4ee7e5ac705d1c533c9fa5909abb2060e3591d0b7c359b6805557c` | PENDING |
| `Bakugan-Battle-Brawlers-Recomp-1.5.2-x86_64.AppImage` | `0c31caac497ea82d57b358d1662bf1e9f093c9e31b52cc4267641d916d2808d8` | PENDING |

`Bakugan-Battle-Brawlers-Recomp-1.5.2-win64.zip` SHA-256: `9fbf43312805fc8e06698a33112ff248b861817e383d002af78ccc27a5f6ceda`



## Español

Compilación `1.5.2.0` para Windows x64 y AppImage de Linux. Primera versión con el disco NTSC-U (`BLUS30356`) y con soporte de RecompLauncher en ambos sistemas.

### Novedades

- **Soporte NTSC-U (`BLUS30356`).** El instalador acepta una ISO o carpeta PAL `BLES00758` o americana `BLUS30356`, extrae el `EBOOT.elf` correspondiente y el launcher arranca `BakuganRecomp-US.exe` o `BakuganRecomp.exe` según `region.ini`/`PARAM.SFO`. Un ejecutable rechaza el ELF de la otra región en vez de ejecutar direcciones equivocadas. NTSC-U solo ofrece inglés y francés; partidas y trofeos usan el título detectado.
- **Ajustes gráficos en el launcher.** Resolución de salida, modo de ventana, SMAA, anisotropía, **sesgo LOD** (`0` a `-1`) y **color** (`off`/`vivid`/`anime`) se guardan en `player.ini` y se exponen en RecompLauncher.
- **Imagen más limpia.** El AA morfológico detecta bordes solo de croma y corre después de RCAS a la resolución de salida, sin el desplazamiento del viewport tras el upscale. La pasada final añade un dither de medio LSB para quitar bandas (`PS3_DEBAND=0` recupera el color anterior). El vídeo nativo se escala en la GPU.
- **Arreglo del menú de pausa.** `Start` abre y cierra la pausa aunque la inclinación Sixaxis mueva el stick derecho; el flanco pendiente se escribe como `0x800` exacto solo cuando la tarea de pausa lo consulta.
- **Pack HD opcional.** Escenarios, HUD y efectos ampliados, descargados del repositorio de mods, verificados por SHA-256 y guardados en el perfil (`{data}/mods/hd_textures`). El launcher tiene casilla y botón Instalar/Quitar; RecompLauncher lo ofrece como tick opcional del Set Up. Personajes, ropa y cartas mantienen las texturas originales.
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
| `BakuganRecomp.exe` | `50b405a1892dae7b0e8092e2b5403add19561caa8fa744d21ec5abd5fe76c5f3` | PENDING |
| `BakuganRecomp-US.exe` | `6207afad10a7547a11621beb6e36a74f981b12bc70d464a030e4051d8afbfc94` | PENDING |
| `BakuganLauncher.exe` | `cb4722834851ae2fc84b23d76dd37c4c69d47ab0022c574bd8d4c20955b3c7b5` | PENDING |
| `BakuganSetup.exe` | `5c629c7813ecbfae69fac1e8bc7aba62dba43df186d8b8b6c40f7f3031c8915a` | PENDING |
| `Uninstall.exe` | `3963db824c4ee7e5ac705d1c533c9fa5909abb2060e3591d0b7c359b6805557c` | PENDING |
| `Bakugan-Battle-Brawlers-Recomp-1.5.2-x86_64.AppImage` | `0c31caac497ea82d57b358d1662bf1e9f093c9e31b52cc4267641d916d2808d8` | PENDING |

`Bakugan-Battle-Brawlers-Recomp-1.5.2-win64.zip` SHA-256: `9fbf43312805fc8e06698a33112ff248b861817e383d002af78ccc27a5f6ceda`


