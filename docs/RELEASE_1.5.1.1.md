# Bakugan Battle Brawlers Recomp v1.5.1.1

[English](#english) · [Español](#español) · [GitHub Release / Lanzamiento en GitHub](https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-recomp/releases/tag/v1.5.1)

## English

Windows x64 build `1.5.1.1`. This is a hotfix over v1.5.1.

### Highlights

- **Hybrid Shake Battle input.** The Sixaxis shake now works when a player mixes a gamepad with keyboard and mouse. Each shake produces an alternating 2–3 G pulse on all three axes plus a mirrored left-stick impulse, so the guest minigame sees the motion even from a single sample. The R3 throw pulse no longer leaks into the minigame, and a held button does not block the shake.
- **PS3 trophies and RecompLauncher achievements.** Trophy progress for `NPWR00874` is written atomically to `{data}/trophies/NPWR00874.json` on every unlock and reloaded at start. Unlocks are forwarded to RecompLauncher through the local `RL_SESSION` channel, trophies already present in the JSON are replayed as earlier unlocks, and the manifest lists the JSON under `saves` so backups and cloud saves include it. The catalog list can be generated from your own disc with `tools/build_recomp_trophies.py`.
- **Save selector refresh.** The save/load overlay reads the save's `ICON0` art as a cover, localizes labels, shows date, size and play time per slot, uses the game's real fonts, and draws the prompt badges for the active pad or keyboard and mouse layout.
- **Launcher controls.** The native PC scheme is available as **Use keyboard and mouse as a controller** in RecompLauncher. Old `player.ini` files migrate once to keymap version 2 (arrows on the D-pad, WASD on the left stick, `T` for Triangle) and the editable map is preserved when the native scheme is turned off.
- **Restored shop rows always on.** The hidden-Bakugan toggle was removed. Manion, Ravenoid, Warius and Ventus Terrorclaw stay enabled without touching save data.

### Packaging

`BakuganSetup.exe` (`0eb26040…`) and `Uninstall.exe` (`d5596037…`) are reused byte-for-byte from v1.5.1. Only `BakuganRecomp.exe` and `BakuganLauncher.exe` were rebuilt:

- Port: clang-cl and Ninja, Release `/O2`, `/DYNAMICBASE /HIGHENTROPYVA /NXCOMPAT /GUARD:CF /RELEASE /OPT:REF /OPT:ICF`, `asInvoker` manifest.
- Launcher: MSVC `cl /O2 /MT /guard:cf`, the same recipe that produced the v1.5.1 binary.

### Verification

All five release artifacts report zero detections.

| File | SHA-256 | VirusTotal |
| --- | --- | --- |
| `BakuganRecomp.exe` | `0b8d381733cf2acb6220bf7123e90453ddf65f244d7a7e5d6d3f8ff80be0889e` | [0/68](https://www.virustotal.com/gui/file/0b8d381733cf2acb6220bf7123e90453ddf65f244d7a7e5d6d3f8ff80be0889e) |
| `BakuganLauncher.exe` | `5ed37776a723ef8710d6e885f2c3caadff251f90edd130a6757d9be6be085611` | [0/69](https://www.virustotal.com/gui/file/5ed37776a723ef8710d6e885f2c3caadff251f90edd130a6757d9be6be085611) |
| `BakuganSetup.exe` | `0eb26040d071fa02a764eac31762fbb1343e5424b50010f927275da1c6bdfc9b` | [0/69](https://www.virustotal.com/gui/file/0eb26040d071fa02a764eac31762fbb1343e5424b50010f927275da1c6bdfc9b) |
| `Uninstall.exe` | `d55960377cdd7f57ee6187f6c30ebb503ea1d4412b705e23d82812072d0070a0` | [0/69](https://www.virustotal.com/gui/file/d55960377cdd7f57ee6187f6c30ebb503ea1d4412b705e23d82812072d0070a0) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.1.1-win64.zip` | `1be8387531fa7bba8143ed42c68f8a0a2374ae43c3670b5bfe122162f7ae8321` | [0/67](https://www.virustotal.com/gui/file/1be8387531fa7bba8143ed42c68f8a0a2374ae43c3670b5bfe122162f7ae8321) |

The port and toolkit were built with clang-cl and Ninja in Release; the launcher was rebuilt with MSVC `/MT` using the v1.5.1 recipe. The 20 toolkit tests, player input/pad provider tests, trophy channel test, configuration boot fixture and repository contract test passed. `BakuganSetup.exe` and `Uninstall.exe` keep the exact v1.5.1 hashes.

### Install / Upgrade

- **Fresh install:** extract the complete ZIP (`BakuganSetup.exe` needs the `payload` folder beside it), run `BakuganSetup.exe`, select your European `BLES00758` `.iso` or extracted `PS3_GAME` folder, and click **Install / Update**.
- **Upgrade from v1.2.0 – v1.5.1:** close the game and launcher, extract the ZIP, run `BakuganSetup.exe`, select your existing install folder and leave the ISO/folder field blank. Your saves, `player.ini` and trophy progress are preserved.

### Linux (AppImage)

`Bakugan-Battle-Brawlers-Recomp-1.5.1.1-x86_64.AppImage` (50.1 MB) wraps the same `payload/` used by the Windows ZIP and runs it through `umu-run`/Proton.

- **System requirements**: `umu-launcher` (`umu-run`), `zenity`, `7zip` (`7z`), and a Vulkan 1.3-capable GPU (for `vkd3d-proton` / Direct3D 12).
- **Install and run**:
  ```bash
  chmod +x Bakugan-Battle-Brawlers-Recomp-1.5.1.1-x86_64.AppImage
  ./Bakugan-Battle-Brawlers-Recomp-1.5.1.1-x86_64.AppImage
  ```
- On first launch it asks for your European `.iso` or `PS3_GAME` folder, offers a Proton version (`GE-Proton` by default, `UMU-Proton`, or a custom path), stores data, prefix and saves in `~/.local/share/BakuganRecomp/`, and creates Desktop/menu shortcuts. Optional flags: `--play`, `--proton`, `--setup`, `--check`; see `--help` for the full list.
- **SHA-256 (`Bakugan-Battle-Brawlers-Recomp-1.5.1.1-x86_64.AppImage`)**: `16805c51ce7431380896fc392d587270adbd66e9370e96a402c81cc89866efcb`
- The published AppImage contains no `key_vault.json`; the local key vault stays out of the release. Packaging uses `tools/linux/build_appimage.sh`, which builds the AppDir inside a native Linux temporary directory so `AppRun` keeps its `0755` mode and `.DirIcon` stays a valid symlink.

## Español

Compilación `1.5.1.1` para Windows x64. Es un hotfix sobre la v1.5.1.

### Novedades

- **Entrada híbrida en Shake Battle.** La sacudida Sixaxis funciona cuando un jugador combina mando con teclado y ratón. Cada sacudida genera un pulso alterno de 2–3 G en los tres ejes y un impulso espejo en el stick izquierdo, de modo que el minijuego del juego ve el movimiento incluso con una sola muestra. El pulso de lanzamiento de R3 ya no se filtra al minijuego y mantener pulsado un botón no bloquea la sacudida.
- **Trofeos de PS3 y logros de RecompLauncher.** El progreso de `NPWR00874` se escribe de forma atómica en `{data}/trophies/NPWR00874.json` en cada desbloqueo y se recarga al arrancar. Los desbloqueos se envían a RecompLauncher por el canal local `RL_SESSION`, los trofeos que ya constaban en el JSON se reproducen como anteriores, y el manifiesto declara el JSON en `saves` para incluirlo en respaldos y cloud saves. La lista de catálogo se genera desde tu propio disco con `tools/build_recomp_trophies.py`.
- **Selector de guardado renovado.** El overlay de guardar/cargar usa el `ICON0` de la partida como portada, traduce las etiquetas, muestra fecha, tamaño y tiempo de juego por ranura, usa las fuentes reales del juego y dibuja los avisos del mando o del esquema de teclado y ratón activo.
- **Controles del launcher.** El esquema nativo de PC está disponible como **Use keyboard and mouse as a controller** en RecompLauncher. Los `player.ini` antiguos migran una vez a la versión 2 del mapa (flechas en el D-pad, WASD en el stick izquierdo, `T` para Triángulo) y el mapa editable se conserva al desactivar el esquema nativo.
- **Tienda restaurada siempre activa.** Se eliminó la opción de Bakugan ocultos. Manion, Ravenoid, Warius y Terrorclaw Ventus quedan habilitados sin tocar las partidas.

### Empaquetado

`BakuganSetup.exe` (`0eb26040…`) y `Uninstall.exe` (`d5596037…`) se reutilizan byte a byte desde la v1.5.1. Solo se recompilaron `BakuganRecomp.exe` y `BakuganLauncher.exe`:

- Port: clang-cl y Ninja, Release `/O2`, `/DYNAMICBASE /HIGHENTROPYVA /NXCOMPAT /GUARD:CF /RELEASE /OPT:REF /OPT:ICF`, manifiesto `asInvoker`.
- Launcher: MSVC `cl /O2 /MT /guard:cf`, la misma receta que produjo el binario de la v1.5.1.

### Verificación

Los cinco artefactos de la release no presentan detecciones.

| Archivo | SHA-256 | VirusTotal |
| --- | --- | --- |
| `BakuganRecomp.exe` | `0b8d381733cf2acb6220bf7123e90453ddf65f244d7a7e5d6d3f8ff80be0889e` | [0/68](https://www.virustotal.com/gui/file/0b8d381733cf2acb6220bf7123e90453ddf65f244d7a7e5d6d3f8ff80be0889e) |
| `BakuganLauncher.exe` | `5ed37776a723ef8710d6e885f2c3caadff251f90edd130a6757d9be6be085611` | [0/69](https://www.virustotal.com/gui/file/5ed37776a723ef8710d6e885f2c3caadff251f90edd130a6757d9be6be085611) |
| `BakuganSetup.exe` | `0eb26040d071fa02a764eac31762fbb1343e5424b50010f927275da1c6bdfc9b` | [0/69](https://www.virustotal.com/gui/file/0eb26040d071fa02a764eac31762fbb1343e5424b50010f927275da1c6bdfc9b) |
| `Uninstall.exe` | `d55960377cdd7f57ee6187f6c30ebb503ea1d4412b705e23d82812072d0070a0` | [0/69](https://www.virustotal.com/gui/file/d55960377cdd7f57ee6187f6c30ebb503ea1d4412b705e23d82812072d0070a0) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.1.1-win64.zip` | `1be8387531fa7bba8143ed42c68f8a0a2374ae43c3670b5bfe122162f7ae8321` | [0/67](https://www.virustotal.com/gui/file/1be8387531fa7bba8143ed42c68f8a0a2374ae43c3670b5bfe122162f7ae8321) |

El port y el toolkit se compilaron en Release con clang-cl y Ninja; el launcher se recompiló con MSVC `/MT` usando la receta de la v1.5.1. Pasaron las 20 pruebas del toolkit, las pruebas de entrada/pad del jugador, la prueba del canal de trofeos, el arranque con configuración y el contrato del repositorio. `BakuganSetup.exe` y `Uninstall.exe` conservan exactamente los hashes de la v1.5.1.

### Instalación / Actualización

- **Instalación nueva:** descomprime el ZIP completo (`BakuganSetup.exe` necesita la carpeta `payload` a su lado), ejecuta `BakuganSetup.exe`, selecciona tu `.iso` europeo `BLES00758` o la carpeta `PS3_GAME` extraída y pulsa **Instalar / Actualizar**.
- **Actualizar desde v1.2.0 – v1.5.1:** cierra el juego y el launcher, descomprime el ZIP, ejecuta `BakuganSetup.exe`, selecciona tu carpeta de instalación actual y deja el campo de ISO/carpeta en blanco. Tus partidas, `player.ini` y progreso de trofeos se conservan.

### Linux (AppImage)

`Bakugan-Battle-Brawlers-Recomp-1.5.1.1-x86_64.AppImage` (50,1 MB) envuelve el mismo `payload/` que el ZIP de Windows y lo ejecuta mediante `umu-run`/Proton.

- **Requisitos del sistema**: `umu-launcher` (`umu-run`), `zenity`, `7zip` (`7z`) y una GPU compatible con Vulkan 1.3 (para `vkd3d-proton` / Direct3D 12).
- **Instalación y ejecución**:
  ```bash
  chmod +x Bakugan-Battle-Brawlers-Recomp-1.5.1.1-x86_64.AppImage
  ./Bakugan-Battle-Brawlers-Recomp-1.5.1.1-x86_64.AppImage
  ```
- En el primer arranque pide tu `.iso` europeo o carpeta `PS3_GAME`, ofrece una versión de Proton (`GE-Proton` por defecto, `UMU-Proton` o una ruta personalizada), guarda datos, prefijo y partidas en `~/.local/share/BakuganRecomp/` y crea accesos directos en escritorio y menú. Flags opcionales: `--play`, `--proton`, `--setup`, `--check`; consulta `--help` para la lista completa.
- **SHA-256 (`Bakugan-Battle-Brawlers-Recomp-1.5.1.1-x86_64.AppImage`)**: `16805c51ce7431380896fc392d587270adbd66e9370e96a402c81cc89866efcb`
- El AppImage publicado no contiene `key_vault.json`; el almacén local de claves queda fuera de la release. El empaquetado usa `tools/linux/build_appimage.sh`, que arma el AppDir en un directorio temporal Linux nativo para que `AppRun` conserve el modo `0755` y `.DirIcon` siga siendo un symlink válido.
