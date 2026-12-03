# Bakugan Battle Brawlers Recomp v1.5.1

[English](#english) · [Español](#español)

## English

Windows x64 build `1.5.1.0`.

> [!IMPORTANT]
> **Linux AppImage included.** `Bakugan-Battle-Brawlers-Recomp-1.5.1.1-x86_64.AppImage` is published with this release and ships the same `payload/` as the Windows ZIP. See [Linux (AppImage)](RELEASE_1.5.1.1.md#linux-appimage) for requirements and usage.

This release consolidates everything prepared for the unreleased v1.5.0 and the controller hotfix.

### Highlights

- **Native keyboard and mouse.** Enable **Use keyboard and mouse as a controller** in `BakuganLauncher.exe` (off by default; `[Input] PcControls=1`). The port reuses the game's own Wii pointer path, so the mouse becomes the native J1 pointer on menus, prompts, lists, the 3D tray and Shooting Battle. The Windows cursor returns on dialogs, the save selector and outside the play area. In battle, mouse motion also feeds the left stick and Sixaxis. Full map: [PC controls and cursor behavior](PC_CONTROLS.md).
- **Naga (experimental preview).** Only the real monster model, textures, audio and parameters were restored. There is no dedicated sphere yet (Dragonoid mesh with Naga textures), and the attack clips are reused Dragonoid animations. It appears as Darkus, 470 G, 4/4/4/3/4, 500 P, behind the optional local `mods/naga/` overlay (`PS3_MOD_NAGA=1`), which is not shipped. It is a preview for adding more special Bakugan as mods. See [Naga Phase 2](NAGA_FASE2.md).
- **Dynamic button prompts.** With **Button icons → Auto**, each prompt uses the device of the player who receives it: P1/P2 on Gate Cards, Ability Cards, the ready screen and timing duels; menus follow J1. Connecting a pad updates the icons without restarting. Manual styles: PlayStation, Xbox, Nintendo, keyboard and mouse.
- **Controller hotfix.** Sixaxis input is restored (the launcher's input provider no longer reports the pad port as disconnected) and rumble stays at 100% of the level the game requests on supported controllers.
- **Recomp Store, security and docs.** Validated `recomplauncher.json`; `SetDefaultDllDirectories` in the launcher; static `/MT` launcher (CFG, ASLR, DEP, high-entropy VA); junction-safe uninstaller; 17 WebP screenshots in the bilingual READMEs.

### Restored Bakugan in the shop

Manion, Ravenoid, Warius and Ventus Terrorclaw return with their original models, animations and audio; element variants reuse the species model with recolored textures. Existing saves keep working. Toggle **Hidden Bakugan** in the launcher or `[Player] unlock_hidden_bakugan`.

| Bakugan | Elements | Price |
| --- | --- | --- |
| Manion | Subterra, Aquos, Darkus, Haos, Ventus | 5,000 P |
| Ravenoid | Ventus, Haos, Pyrus | 5,000 P |
| Warius | Pyrus, Aquos, Darkus | 5,000 P |
| Terrorclaw | Ventus | 12,000 P |

### DirectX 12 performance (4-player battles)

Measured with the 4P battle bench:

| Per frame | Before | Now |
| --- | --- | --- |
| Vertex stream | ~392k verts × 256 B ≈ 96 MiB | ~19.7 MiB |
| Index buffer | not used | ~0.7 MiB |
| **Total** | **≈ 96 MiB** | **≈ 20.4 MiB (−79 %)** |

Real `DrawIndexedInstanced` drawing with per-parity index buffers; 48 MiB vertex + 8 MiB index staging per parity (three parities) reserved at start-up; VS constant reuse and bulk `NV4097_SET_TRANSFORM_CONSTANT`; persistent PSO library (`shadercache/pso_v1_<adapter>.bin`, ~133 pipelines reused on a second session); three-backbuffer swapchain with a dedicated present thread and a per-frame fence. The cap stays at 30 native FPS: these changes remove stalls and improve frame-time consistency.

### Verification

All five release artifacts report zero detections.

| File | SHA-256 | VirusTotal |
| --- | --- | --- |
| `BakuganRecomp.exe` | `d0c7382a539e28c126fdca7016c51b9604dde2aa7f63f04a8a67dd8d6833adf2` | [0/68](https://www.virustotal.com/gui/file/d0c7382a539e28c126fdca7016c51b9604dde2aa7f63f04a8a67dd8d6833adf2) |
| `BakuganLauncher.exe` | `b822d0d10b1022a302950b73ced82ea6da48027022eb54b8692af942c65e3d7b` | [0/69](https://www.virustotal.com/gui/file/b822d0d10b1022a302950b73ced82ea6da48027022eb54b8692af942c65e3d7b) |
| `BakuganSetup.exe` | `0eb26040d071fa02a764eac31762fbb1343e5424b50010f927275da1c6bdfc9b` | [0/69](https://www.virustotal.com/gui/file/0eb26040d071fa02a764eac31762fbb1343e5424b50010f927275da1c6bdfc9b) |
| `Uninstall.exe` | `d55960377cdd7f57ee6187f6c30ebb503ea1d4412b705e23d82812072d0070a0` | [0/69](https://www.virustotal.com/gui/file/d55960377cdd7f57ee6187f6c30ebb503ea1d4412b705e23d82812072d0070a0) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.1-win64.zip` | `258f7c2f28f864649b4eee5cc0f5fb7094174541f2d9a723a96ea518618bef4b` | [0/67](https://www.virustotal.com/gui/file/258f7c2f28f864649b4eee5cc0f5fb7094174541f2d9a723a96ea518618bef4b) |

The port and toolkit were built with clang-cl and Ninja in Release; the launcher was rebuilt with MSVC `/MT`. The native input tests, configuration boot fixture, installer upgrade test, player input/pad provider tests, repository contract test and 20 toolkit tests passed.

### Install / Upgrade

- **Fresh install:** extract the complete ZIP (`BakuganSetup.exe` needs the `payload` folder beside it), run `BakuganSetup.exe`, select your European `BLES00758` `.iso` or extracted `PS3_GAME` folder, and click **Install / Update**.
- **Upgrade from v1.2.0 – v1.4.0:** close the game and launcher, extract the ZIP, run `BakuganSetup.exe`, select your existing install folder and leave the ISO/folder field blank. Your saves and `player.ini` are preserved.

## Español

Compilación `1.5.1.0` para Windows x64.

> [!IMPORTANTE]
> **AppImage de Linux incluido.** `Bakugan-Battle-Brawlers-Recomp-1.5.1.1-x86_64.AppImage` se publica con esta release y contiene el mismo `payload/` que el ZIP de Windows. Consulta [Linux (AppImage)](RELEASE_1.5.1.1.md#linux-appimage-1) para requisitos y uso.

Esta versión reúne todo lo preparado para la 1.5.0 (no publicada) y el hotfix de mandos.

### Novedades

- **Teclado y ratón nativos.** Activa **Usar teclado y ratón como control** en `BakuganLauncher.exe` (desactivado por defecto; `[Input] PcControls=1`). El port reutiliza la ruta de puntero del modo Wii del juego, así que el ratón pasa a ser el puntero J1 nativo en menús, avisos, listas, la bandeja 3D y el Shooting Battle. El cursor de Windows vuelve en diálogos, el selector de guardado y fuera del área de juego. En combate, el movimiento del ratón también alimenta el stick izquierdo y el Sixaxis. Mapa completo: [Controles de PC y gestión del cursor](PC_CONTROLS.md).
- **Naga (adelanto experimental).** Solo se restauraron el modelo real del monstruo, texturas, audio y parámetros. Todavía no tiene esfera propia (malla de Dragonoid con texturas de Naga) y los clips de ataque son animaciones reutilizadas de Dragonoid. Aparece como Darkus, 470 G, 4/4/4/3/4, 500 P, detrás del overlay local opcional `mods/naga/` (`PS3_MOD_NAGA=1`), que no se distribuye. Es un adelanto para añadir más Bakugan especiales como mods. Ver [Naga Fase 2](NAGA_FASE2.md).
- **Iconos de botones dinámicos.** Con **Iconos de botones → Automático**, cada aviso usa el dispositivo del jugador que lo recibe: J1/J2 en cartas de inicio, cartas de habilidades, pantalla de preparación y duelos de sincronización; los menús siguen a J1. Al conectar un mando los iconos cambian sin reiniciar. Estilos manuales: PlayStation, Xbox, Nintendo y teclado y ratón.
- **Hotfix de mandos.** Se restaura el Sixaxis (el proveedor de entrada del launcher ya no marca el puerto como desconectado) y la vibración queda al 100 % del nivel que pide el juego en mandos compatibles.
- **Recomp Store, seguridad y documentación.** `recomplauncher.json` validado; `SetDefaultDllDirectories` en el launcher; launcher estático `/MT` (CFG, ASLR, DEP, high-entropy VA); desinstalador seguro ante junctions; 17 capturas WebP en los README bilingües.

### Bakugan restaurados en la tienda

Manion, Ravenoid, Warius y Terrorclaw Ventus vuelven con sus modelos, animaciones y audio originales; las variantes de elemento reutilizan el modelo de la especie con texturas recoloreadas. Las partidas existentes siguen funcionando. Activa **Bakugan ocultos** en el launcher o `[Player] unlock_hidden_bakugan`.

| Bakugan | Elementos | Precio |
| --- | --- | --- |
| Manion | Subterra, Aquos, Darkus, Haos, Ventus | 5.000 P |
| Ravenoid | Ventus, Haos, Pyrus | 5.000 P |
| Warius | Pyrus, Aquos, Darkus | 5.000 P |
| Terrorclaw | Ventus | 12.000 P |

### Rendimiento en DirectX 12 (batallas de 4)

Medido con el banco de batalla 4P:

| Por fotograma | Antes | Ahora |
| --- | --- | --- |
| Vértices | ~392k verts × 256 B ≈ 96 MiB | ~19,7 MiB |
| Búfer de índices | no se usaba | ~0,7 MiB |
| **Total** | **≈ 96 MiB** | **≈ 20,4 MiB (−79 %)** |

Dibujo real con `DrawIndexedInstanced` y búfer de índices por paridad; 48 MiB de vértices + 8 MiB de índices de staging por paridad (tres paridades) reservados al arrancar; reutilización de constantes del VS y `NV4097_SET_TRANSFORM_CONSTANT` en bloque; biblioteca PSO persistente (`shadercache/pso_v1_<adaptador>.bin`, ~133 pipelines reutilizados en una segunda sesión); swapchain de tres backbuffers con hilo de presentación dedicado y fence por fotograma. El tope sigue en 30 FPS nativos: estos cambios quitan bloqueos y mejoran la regularidad del frame-time.

### Verificación

Los cinco artefactos de la release no presentan detecciones.

| Archivo | SHA-256 | VirusTotal |
| --- | --- | --- |
| `BakuganRecomp.exe` | `d0c7382a539e28c126fdca7016c51b9604dde2aa7f63f04a8a67dd8d6833adf2` | [0/68](https://www.virustotal.com/gui/file/d0c7382a539e28c126fdca7016c51b9604dde2aa7f63f04a8a67dd8d6833adf2) |
| `BakuganLauncher.exe` | `b822d0d10b1022a302950b73ced82ea6da48027022eb54b8692af942c65e3d7b` | [0/69](https://www.virustotal.com/gui/file/b822d0d10b1022a302950b73ced82ea6da48027022eb54b8692af942c65e3d7b) |
| `BakuganSetup.exe` | `0eb26040d071fa02a764eac31762fbb1343e5424b50010f927275da1c6bdfc9b` | [0/69](https://www.virustotal.com/gui/file/0eb26040d071fa02a764eac31762fbb1343e5424b50010f927275da1c6bdfc9b) |
| `Uninstall.exe` | `d55960377cdd7f57ee6187f6c30ebb503ea1d4412b705e23d82812072d0070a0` | [0/69](https://www.virustotal.com/gui/file/d55960377cdd7f57ee6187f6c30ebb503ea1d4412b705e23d82812072d0070a0) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.1-win64.zip` | `258f7c2f28f864649b4eee5cc0f5fb7094174541f2d9a723a96ea518618bef4b` | [0/67](https://www.virustotal.com/gui/file/258f7c2f28f864649b4eee5cc0f5fb7094174541f2d9a723a96ea518618bef4b) |

El port y el toolkit se compilaron en Release con clang-cl y Ninja; el launcher se recompiló con MSVC `/MT`. Pasaron las pruebas nativas de entrada, arranque con configuración, actualización del instalador, entrada/pad del jugador, contrato del repositorio y las 20 pruebas del toolkit.

### Instalación / Actualización

- **Instalación nueva:** descomprime el ZIP completo (`BakuganSetup.exe` necesita la carpeta `payload` a su lado), ejecuta `BakuganSetup.exe`, selecciona tu `.iso` europeo `BLES00758` o la carpeta `PS3_GAME` extraída y pulsa **Instalar / Actualizar**.
- **Actualizar desde v1.2.0 – v1.4.0:** cierra el juego y el launcher, descomprime el ZIP, ejecuta `BakuganSetup.exe`, selecciona tu carpeta de instalación actual y deja el campo de ISO/carpeta en blanco. Tus partidas y `player.ini` se conservan.
