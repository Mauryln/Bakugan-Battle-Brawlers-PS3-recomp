# Bakugan Battle Brawlers Recomp v1.5.2

[English](#english) · [Español](#español) · [GitHub Release](https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-recomp/releases/tag/v1.5.2)

## English

The v1.5.2 release adds support for the North American PS3 disc (`BLUS30356`), a new graphics output pipeline and an optional HD texture pack. It is available as Windows x64 build `1.5.2.0` and as a Linux AppImage.

### NTSC-U disc support (`BLUS30356`)

- Set up the North American `BLUS30356` or European `BLES00758` release from your own ISO or extracted `PS3_GAME` folder. Setup reads the disc's `PARAM.SFO` and records the region in `region.ini`. The launcher selects `BakuganRecomp-US.exe` for NTSC-U and `BakuganRecomp.exe` for PAL. Each executable checks that the game data matches its region.
- The North American disc offers English and French. Saves and trophies follow the detected title ID. Both discs use the `NPWR00874_00` trophy set.

### Graphics and optional HD textures

- **Graphics settings.** The standalone launcher and RecompLauncher expose output resolution, display mode, SMAA, anisotropy, texture LOD bias (`0`, `-0.25`, `-0.5`, `-1`) and colour presets (`off`, `vivid`, `anime`). Settings are saved in `player.ini`.
- **Antialiasing and gradients.** Morphological antialiasing detects edges that differ only in colour and increases coverage from 0.25 to 0.5 texel. With FSR enabled, AA runs after EASU and RCAS at the output resolution. The final pass adds ±0.5 LSB of dither to reduce visible banding in gradients.
- **GPU scaling for cinematics.** In the same 20-window benchmark, time spent in the video block fell from 0.439 s to 0.096 s (about 4.6× faster). The captured 1280×720 cinematic frame matched the CPU output pixel for pixel.
- **Optional HD pack.** The pack includes 74 BC7 DDS textures for scenery, HUD and effects (about 147 MB unpacked). Characters, clothing, faces and cards use their original textures. The launcher downloads the pack separately, verifies its SHA-256 and installs it in the game profile. Use **Install/Remove** in the standalone launcher or select **HD textures** during RecompLauncher Set Up.

### Fixes and launcher

- **Sixaxis pause.** `Start` opens and closes the pause menu while Sixaxis tilt is active.
- **Controller profiles.** PlayStation, Xbox, Nintendo and generic controllers use their own prompts and bindings. The launcher now shows the connected controller, includes a mapping editor for each profile and adds sliders for Sixaxis and mouse settings. Existing settings migrate to keymap v3.
- **Regional launch in RecompLauncher.** Easy Setup starts the executable that matches the disc, including the NTSC-U build for `BLUS30356` dumps.
- **Optional HD download.** Set Up can finish when the HD pack download fails. The failure is recorded as a warning and the pack can be installed later.
- **Linux.** The AppImage decrypts `EBOOT.BIN` during setup. The shader cache lives in `{data}/cache`, separate from cloud-synced saves.

### Recomp Store

The Windows ZIP and Linux AppImage both ship with `recomplauncher.json`. RecompLauncher offers Easy Setup, regional launch, graphics settings, access to the mods folder and optional HD texture installation on both platforms.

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

The seven artifacts below returned **0 detections out of 73 engines** in the VirusTotal reports for this release.

| File | SHA-256 | VirusTotal |
| --- | --- | --- |
| `BakuganRecomp.exe` | `ce231873d7544270bc9bb9f0a3ab3938c59efddd12fb2c79f81926d281135565` | [0/73](https://www.virustotal.com/gui/file/ce231873d7544270bc9bb9f0a3ab3938c59efddd12fb2c79f81926d281135565) |
| `BakuganRecomp-US.exe` | `0c56db8b7136fa0b1bfcc3653fa30a8b89ab7b30aad41e14ad87cb5c09e2f04b` | [0/73](https://www.virustotal.com/gui/file/0c56db8b7136fa0b1bfcc3653fa30a8b89ab7b30aad41e14ad87cb5c09e2f04b) |
| `BakuganLauncher.exe` | `79fc9e826bdec86c1e98439f79dc59aa521c9a0092fa7225a9658b19d9d26fe3` | [0/73](https://www.virustotal.com/gui/file/79fc9e826bdec86c1e98439f79dc59aa521c9a0092fa7225a9658b19d9d26fe3) |
| `BakuganSetup.exe` | `ada4e75f92e2e7d196f55d3d4e6164549ee068b812ebed6a44b9f49b95cdec6a` | [0/73](https://www.virustotal.com/gui/file/ada4e75f92e2e7d196f55d3d4e6164549ee068b812ebed6a44b9f49b95cdec6a) |
| `Uninstall.exe` | `24143035883ddce08530f3cc2751339d95e0501ff242c162ee49e7e4b7d343a9` | [0/73](https://www.virustotal.com/gui/file/24143035883ddce08530f3cc2751339d95e0501ff242c162ee49e7e4b7d343a9) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.2-x86_64.AppImage` | `44418e1cef5d514be3815679ffc5409e63c6b9f7540fd6cdbaed34cdfa3b2b71` | [0/73](https://www.virustotal.com/gui/file/44418e1cef5d514be3815679ffc5409e63c6b9f7540fd6cdbaed34cdfa3b2b71) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.2-win64.zip` | `cf42167e9a7b559428a7a656ff24be6dab44be7997db7f16afee29355282b1d8` | [0/73](https://www.virustotal.com/gui/file/cf42167e9a7b559428a7a656ff24be6dab44be7997db7f16afee29355282b1d8) |

### What's next (v1.5.3)

- **Full mod support and community guides.** The plan includes a documented format for the profile's `mods/` folder, a loader that validates packs, and guides, templates and tools for creating and sharing mods from your own disc dump.
- **Online multiplayer for up to four players.** The plan includes hosting and joining lobbies, rematches and input synchronization for the game's 30 FPS tick and timing-based duels.

The goal for v1.5.3 is to finish the feature roadmap for the base game. Later updates would focus on serious bugs and specific issues raised by the community.
## Español

La v1.5.2 incorpora el disco norteamericano de PS3 (`BLUS30356`), una nueva cadena de salida gráfica y un pack opcional de texturas HD. Está disponible como compilación `1.5.2.0` para Windows x64 y como AppImage para Linux.

### Compatibilidad con el disco NTSC-U (`BLUS30356`)

- Instala la edición norteamericana `BLUS30356` o la europea `BLES00758` desde tu propia ISO o carpeta `PS3_GAME` extraída. El instalador lee `PARAM.SFO` y registra la región en `region.ini`. El launcher elige `BakuganRecomp-US.exe` para NTSC-U y `BakuganRecomp.exe` para PAL. Cada ejecutable comprueba que los datos coincidan con su región.
- El disco norteamericano ofrece inglés y francés. Las partidas y los trofeos usan el identificador del título detectado. Ambos discos comparten el conjunto de trofeos `NPWR00874_00`.

### Gráficos y texturas HD opcionales

- **Ajustes gráficos.** El launcher independiente y RecompLauncher permiten ajustar la resolución de salida, el modo de pantalla, SMAA, el filtrado anisotrópico, el sesgo LOD (`0`, `-0.25`, `-0.5`, `-1`) y los perfiles de color (`off`, `vivid`, `anime`). Los ajustes se guardan en `player.ini`.
- **Suavizado de bordes y degradados.** El antialiasing morfológico detecta bordes que solo cambian de color y aumenta la cobertura de 0,25 a 0,5 texel. Con FSR activo, el suavizado se aplica después de EASU y RCAS a la resolución de salida. La pasada final añade un tramado de ±0,5 LSB para reducir las bandas visibles en los degradados.
- **Escalado de cinemáticas en GPU.** En la misma prueba de 20 ventanas de medición, el tiempo acumulado en el bloque de vídeo bajó de 0,439 s a 0,096 s (unas 4,6 veces más rápido). El fotograma de cinemática capturado a 1280×720 coincidió píxel a píxel con la salida de CPU.
- **Pack HD opcional.** Incluye 74 texturas DDS en BC7 para escenarios, HUD y efectos (unos 147 MB una vez extraído). Personajes, ropa, caras y cartas usan las texturas originales. El launcher descarga el pack por separado, comprueba su SHA-256 y lo instala en el perfil del juego. Usa **Instalar/Quitar** en el launcher independiente o marca **Texturas HD** durante la configuración en RecompLauncher.

### Correcciones y launcher

- **Pausa con Sixaxis.** `Start` abre y cierra el menú de pausa mientras la inclinación Sixaxis está activa.
- **Perfiles de mando.** Los mandos PlayStation, Xbox, Nintendo y genéricos usan sus propios iconos y asignaciones. El launcher muestra el mando conectado, ofrece un editor de asignaciones por perfil e incorpora deslizadores para Sixaxis y ratón. Los ajustes existentes se migran al formato de asignaciones v3.
- **Arranque regional en RecompLauncher.** Easy Setup inicia el ejecutable correspondiente al disco, incluida la compilación NTSC-U para los dumps `BLUS30356`.
- **Descarga opcional del pack HD.** La configuración puede completarse si falla la descarga. El fallo se registra como aviso y el pack se puede instalar más adelante.
- **Linux.** El AppImage descifra `EBOOT.BIN` durante la configuración. La caché de shaders se guarda en `{data}/cache`, separada de las partidas sincronizadas en la nube.

### Recomp Store

El ZIP de Windows y el AppImage de Linux incluyen `recomplauncher.json`. RecompLauncher ofrece Easy Setup, arranque regional, ajustes gráficos, acceso a la carpeta de mods e instalación opcional de texturas HD en ambas plataformas.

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

Los siete archivos de la tabla obtuvieron **0 detecciones en 73 motores** en los informes de VirusTotal de esta versión.

| Archivo | SHA-256 | VirusTotal |
| --- | --- | --- |
| `BakuganRecomp.exe` | `ce231873d7544270bc9bb9f0a3ab3938c59efddd12fb2c79f81926d281135565` | [0/73](https://www.virustotal.com/gui/file/ce231873d7544270bc9bb9f0a3ab3938c59efddd12fb2c79f81926d281135565) |
| `BakuganRecomp-US.exe` | `0c56db8b7136fa0b1bfcc3653fa30a8b89ab7b30aad41e14ad87cb5c09e2f04b` | [0/73](https://www.virustotal.com/gui/file/0c56db8b7136fa0b1bfcc3653fa30a8b89ab7b30aad41e14ad87cb5c09e2f04b) |
| `BakuganLauncher.exe` | `79fc9e826bdec86c1e98439f79dc59aa521c9a0092fa7225a9658b19d9d26fe3` | [0/73](https://www.virustotal.com/gui/file/79fc9e826bdec86c1e98439f79dc59aa521c9a0092fa7225a9658b19d9d26fe3) |
| `BakuganSetup.exe` | `ada4e75f92e2e7d196f55d3d4e6164549ee068b812ebed6a44b9f49b95cdec6a` | [0/73](https://www.virustotal.com/gui/file/ada4e75f92e2e7d196f55d3d4e6164549ee068b812ebed6a44b9f49b95cdec6a) |
| `Uninstall.exe` | `24143035883ddce08530f3cc2751339d95e0501ff242c162ee49e7e4b7d343a9` | [0/73](https://www.virustotal.com/gui/file/24143035883ddce08530f3cc2751339d95e0501ff242c162ee49e7e4b7d343a9) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.2-x86_64.AppImage` | `44418e1cef5d514be3815679ffc5409e63c6b9f7540fd6cdbaed34cdfa3b2b71` | [0/73](https://www.virustotal.com/gui/file/44418e1cef5d514be3815679ffc5409e63c6b9f7540fd6cdbaed34cdfa3b2b71) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.2-win64.zip` | `cf42167e9a7b559428a7a656ff24be6dab44be7997db7f16afee29355282b1d8` | [0/73](https://www.virustotal.com/gui/file/cf42167e9a7b559428a7a656ff24be6dab44be7997db7f16afee29355282b1d8) |

### Qué sigue (v1.5.3)

- **Compatibilidad completa con mods y guías para la comunidad.** El plan incluye un formato documentado para la carpeta `mods/` del perfil, un cargador que valide los paquetes y guías, plantillas y herramientas para crear y compartir mods a partir de una copia de tu propio disco.
- **Multijugador online de hasta cuatro jugadores.** El plan incluye crear y unirse a salas, jugar revanchas y sincronizar las entradas a 30 FPS para los duelos que requieren precisión de tiempo.

El objetivo de la v1.5.3 es completar las funciones previstas para el juego base. Las actualizaciones posteriores se centrarían en fallos graves y problemas concretos que reporte la comunidad.
