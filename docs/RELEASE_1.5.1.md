# Bakugan Battle Brawlers Recomp v1.5.1

[English](#english) · [Español](#español)

## English

Windows x64 build `1.5.1.0`.

- **Native keyboard and mouse.** Enable **Use keyboard and mouse as a controller** for a complete PC layout. Menus use the native Player 1 pointer and restore the Windows cursor when capture ends. [PC controls and cursor behavior](PC_CONTROLS.md).
- **Hidden Bakugan in the shop.** Manion, Ravenoid, Warius, and Ventus Terrorclaw return with models, animations, audio, and balanced prices. Existing saves are supported. Toggle **Hidden Bakugan** in the launcher or set `unlock_hidden_bakugan` under `[Player]` in `player.ini`.
- **DirectX 12 frame pacing.** A persistent PSO library reuses compiled pipelines, and asynchronous DXGI presentation helps stabilize frame delivery in four-player battles.
- **RecompStore support.** Find the port through the catalog and use RecompLauncher to install or update it from the Windows package. [Catalog listing](https://recomplauncher.com/game/bakugan-battle-brawlers-ps3-recomp).
- **Sixaxis, rumble, and button prompts.** The hotfix restores Sixaxis motion input and SDL3 rumble. Rumble stays enabled on supported controllers at the game’s requested levels. Auto selects prompts by player in battles and uses P1 in menus. The manual styles include PlayStation, Xbox, Nintendo, and keyboard and mouse.

See the [v1.5.1 gallery](../README.md#v151-gallery) for shop and battle screenshots.

### Verification

Publication is pending. DeepInstinct flagged the launcher and the ZIP, and APEX flagged the uninstaller.

| File | SHA-256 | VirusTotal |
| --- | --- | --- |
| `BakuganRecomp.exe` | `d0c7382a539e28c126fdca7016c51b9604dde2aa7f63f04a8a67dd8d6833adf2` | [0/68](https://www.virustotal.com/gui/file/d0c7382a539e28c126fdca7016c51b9604dde2aa7f63f04a8a67dd8d6833adf2) |
| `BakuganLauncher.exe` | `c9d3050aa7824af7d2b8298c9d3c8ea9e89861d5adf0db741bfed0c15ece4e8d` | [1/69](https://www.virustotal.com/gui/file/c9d3050aa7824af7d2b8298c9d3c8ea9e89861d5adf0db741bfed0c15ece4e8d) |
| `BakuganSetup.exe` | `0eb26040d071fa02a764eac31762fbb1343e5424b50010f927275da1c6bdfc9b` | [0/69](https://www.virustotal.com/gui/file/0eb26040d071fa02a764eac31762fbb1343e5424b50010f927275da1c6bdfc9b) |
| `Uninstall.exe` | `13c9b66938d9a60ea057581e926857ce9368a7ec4a2263c874a1d4f883dd91b7` | [1/68](https://www.virustotal.com/gui/file/13c9b66938d9a60ea057581e926857ce9368a7ec4a2263c874a1d4f883dd91b7) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.1-win64.zip` | `84b56fd99112709b051615d0819f510c4f6eaaa1acdfcf8062c861f1048cb10e` | [1/67](https://www.virustotal.com/gui/file/84b56fd99112709b051615d0819f510c4f6eaaa1acdfcf8062c861f1048cb10e) |

The port and toolkit were built with clang-cl and Ninja in Release. The native input tests, configuration boot fixture, installer upgrade test, and 20 toolkit tests passed. The visual and controller checks remain part of desktop playtesting.

## Español

Compilación `1.5.1.0` para Windows x64.

- **Teclado y ratón nativos.** Activa **Usar teclado y ratón como control** para jugar con el esquema completo de PC. Los menús usan el puntero nativo de J1 y el cursor de Windows se restaura al liberar la captura. [Controles de PC y gestión del cursor](PC_CONTROLS.md).
- **Bakugan ocultos en la tienda.** Regresan Manion, Ravenoid, Warius y Terrorclaw Ventus con sus modelos, animaciones, audio y precios balanceados. Son compatibles con las partidas existentes. Usa **Bakugan ocultos** en el launcher o `unlock_hidden_bakugan` en la sección `[Player]` de `player.ini`.
- **Ritmo de fotogramas en DirectX 12.** La biblioteca PSO persistente reutiliza pipelines compilados y la presentación asíncrona de DXGI ayuda a estabilizar la entrega de fotogramas en combates de cuatro jugadores.
- **Compatibilidad con RecompStore.** Encuentra el port en el catálogo e instala o actualiza el paquete de Windows mediante RecompLauncher. [Ficha del juego en el catálogo](https://recomplauncher.com/game/bakugan-battle-brawlers-ps3-recomp).
- **Sixaxis, vibración e iconos de botones.** El hotfix restablece el movimiento Sixaxis y la vibración de SDL3. Los mandos compatibles vibran con la intensidad solicitada por el juego. En Auto, los iconos siguen al jugador correspondiente en combate y a J1 en los menús. También se puede elegir PlayStation, Xbox, Nintendo o teclado y ratón.

La [galería de la v1.5.1](../README.es.md#galería-de-la-v151) muestra la tienda y los avisos durante el combate.

### Verificación

La publicación queda pendiente. DeepInstinct marcó el launcher y el ZIP, y APEX marcó el desinstalador.

| Archivo | SHA-256 | VirusTotal |
| --- | --- | --- |
| `BakuganRecomp.exe` | `d0c7382a539e28c126fdca7016c51b9604dde2aa7f63f04a8a67dd8d6833adf2` | [0/68](https://www.virustotal.com/gui/file/d0c7382a539e28c126fdca7016c51b9604dde2aa7f63f04a8a67dd8d6833adf2) |
| `BakuganLauncher.exe` | `c9d3050aa7824af7d2b8298c9d3c8ea9e89861d5adf0db741bfed0c15ece4e8d` | [1/69](https://www.virustotal.com/gui/file/c9d3050aa7824af7d2b8298c9d3c8ea9e89861d5adf0db741bfed0c15ece4e8d) |
| `BakuganSetup.exe` | `0eb26040d071fa02a764eac31762fbb1343e5424b50010f927275da1c6bdfc9b` | [0/69](https://www.virustotal.com/gui/file/0eb26040d071fa02a764eac31762fbb1343e5424b50010f927275da1c6bdfc9b) |
| `Uninstall.exe` | `13c9b66938d9a60ea057581e926857ce9368a7ec4a2263c874a1d4f883dd91b7` | [1/68](https://www.virustotal.com/gui/file/13c9b66938d9a60ea057581e926857ce9368a7ec4a2263c874a1d4f883dd91b7) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.1-win64.zip` | `84b56fd99112709b051615d0819f510c4f6eaaa1acdfcf8062c861f1048cb10e` | [1/67](https://www.virustotal.com/gui/file/84b56fd99112709b051615d0819f510c4f6eaaa1acdfcf8062c861f1048cb10e) |

El port y el toolkit se compilaron en Release con clang-cl y Ninja. Pasaron las pruebas nativas de entrada, arranque con configuración, actualización del instalador y las 20 pruebas del toolkit. La revisión visual y de mandos queda pendiente de la prueba en el escritorio.
