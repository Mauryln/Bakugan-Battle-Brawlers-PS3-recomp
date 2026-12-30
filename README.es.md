# Bakugan: Battle Brawlers — Recompilación de PS3 para Windows, Linux e iOS

<p align="center">
  <img src="docs/images/mainscreen.png" alt="Pantalla principal" width="100%">
</p>
<p align="center">
  <img src="docs/images/arena-ventus.png" alt="Arena Ventus" width="49%">
  <img src="docs/images/arena-pyrus.png" alt="Arena Pyrus" width="49%">
</p>

Recompilación estática del juego de PlayStation 3. Se ejecuta de forma nativa en **Windows x64** con Direct3D 12, en **Linux** mediante el AppImage y Proton, y en **iOS** (iOS/iPadOS 17+) con ARM64 y Metal.

Usa una copia de tu propio disco de PS3. La v1.5.3.5 admite **PAL (`BLES00758`)** y **NTSC-U (`BLUS30356`)** en formato ISO o como carpeta `PS3_GAME` extraída.

[Descargar v1.5.3.5](https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-recomp/releases/tag/v1.5.3.5) · [iOS](README.es.md#ios-17-metal) · [RecompLauncher](https://recomplauncher.com/game/bakugan-battle-brawlers-ps3-recomp?lang=es) · [English](README.md) · [Português (BR)](README.pt-BR.md)

> [!TIP]
> **¡Ya disponible en iOS!** Bakugan: Battle Brawlers se ejecuta de forma nativa en iOS y iPadOS 17+ con ARM64 y Metal. Descarga el [IPA de iOS v1.0.18](https://github.com/Mauryln/Bakugan-Battle-Brawlers-iOS-recomp/releases/tag/v1.0.18) y crea tu propio `romfs.img` con el [ROMFS Builder](https://mauryln.github.io/Bakugan-Battle-Brawlers-iOS-recomp/). Consulta [iOS](#ios-17-metal).

[![Desarrollador verificado en RecompStore](https://recompstore.com/assets/press/verified-dark.svg)](https://recompstore.com/dev/mauryln)

[![Disponible en RecompLauncher](https://recomplauncher.com/assets/press/launcher/badge-dark.svg)](https://recomplauncher.com/game/bakugan-battle-brawlers-ps3-recomp?lang=es)

[Novedades](docs/RELEASE_1.5.3.5.md) · [VirusTotal (0 detecciones)](README.es.md#sha-256--virustotal-v1535) · [Requisitos del sistema](README.es.md#requisitos-del-sistema) · [Guía de instalación](README.es.md#instalación-y-cómo-jugar) · [Controles y Sixaxis](README.es.md#controles-y-sixaxis) · [Guía de Mods](docs/MODDING_GUIDE.md) · [Créditos](README.es.md#agradecimientos-y-créditos)

---

## Descripción del Proyecto

[Bakugan: Battle Brawlers](https://es.wikipedia.org/wiki/Bakugan:_Battle_Brawlers) (2009) se lanzó originalmente de manera exclusiva para consolas y nunca tuvo un port oficial de PC. Este proyecto recompila estáticamente el código binario **PPU (CPU)** y **SPU (DSP)** de la versión de PlayStation 3 a código C++ optimizado para Windows x64 utilizando el toolkit **[PS3Recomp](https://github.com/sp00nznet/ps3recomp)**, enlazado contra un runtime HLE que implementa las librerías del sistema sobre **Direct3D 12**, **WASAPI** e hilos nativos de Windows.

El juego es **completamente jugable de principio a fin**: modo historia, tutoriales, arenas de batalla, minijuegos de cartas, cinemáticas, videos FMV, multijugador (hasta 7 puertos) y sistema de guardado y carga funcionan de forma nativa.

---

## iOS (17+, Metal)

La misma recompilación de PS3 se ejecuta ahora de forma nativa en **iOS** (ARM64 + Metal) mediante [Bakugan-Battle-Brawlers-iOS-recomp](https://github.com/Mauryln/Bakugan-Battle-Brawlers-iOS-recomp). La primera release de iOS es la **v1.0.18 (27)** y admite el disco europeo **BLES00758**.

> [!NOTE]
> **Para atención detallada, firma, instrucciones del ROMFS Builder, solución de problemas y código fuente, ve al subrepositorio dedicado de iOS: [Bakugan-Battle-Brawlers-iOS-recomp](https://github.com/Mauryln/Bakugan-Battle-Brawlers-iOS-recomp).**

- **Descarga:** [`Bakugan-Battle-Brawlers-iOS-1.0.18.ipa`](https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-recomp/releases/download/v1.5.2.7/Bakugan-Battle-Brawlers-iOS-1.0.18.ipa) (también adjunto en la [release iOS v1.0.18](https://github.com/Mauryln/Bakugan-Battle-Brawlers-iOS-recomp/releases/tag/v1.0.18)).
- **Requisitos:** iOS o iPadOS 17 o posterior, tu propia copia legal del disco `BLES00758` y un perfil de firma que admita los [permisos necesarios](https://github.com/Mauryln/Bakugan-Battle-Brawlers-iOS-recomp/blob/main/ios/native/Bakugan.entitlements) (direccionamiento virtual ampliado y memoria ampliada). El IPA no está firmado y no incluye datos del juego.
- **Crea tu `romfs.img`:** Abre el [ROMFS Builder](https://mauryln.github.io/Bakugan-Battle-Brawlers-iOS-recomp/) en Chrome o Edge de escritorio, selecciona tu ISO o carpeta `PS3_GAME`, descarga `romfs.img` y cópialo en Archivos dentro de **En mi iPhone o iPad → Bakugan Battle Brawlers**.
- **Características:** renderizado a 720p/1080p/1440p, reescalado MetalFX opcional, filtrado anisotrópico 16×, controles táctiles o mando, Sixaxis con giroscopio o stick derecho y copias de seguridad desde la app Archivos.

---

## Novedades y Correcciones (v1.5.3.5)

[Notas de la v1.5.3.5](docs/RELEASE_1.5.3.5.md) · [v1.5.3.4](docs/RELEASE_1.5.3.4.md) · [v1.5.3.3](docs/RELEASE_1.5.3.3.md) · [v1.5.3.2](docs/RELEASE_1.5.3.2.md) · [v1.5.3.1](docs/RELEASE_1.5.3.1.md) · [v1.5.3](docs/RELEASE_1.5.3.md) · [v1.5.2.9](docs/RELEASE_1.5.2.9.md) · [v1.5.2.7](docs/RELEASE_1.5.2.7.md) · [v1.5.2.5](docs/RELEASE_1.5.2.5.md) · [v1.5.2](docs/RELEASE_1.5.2.md) · [v1.5.1](docs/RELEASE_1.5.1.md) · [hotfix v1.5.1.1](docs/RELEASE_1.5.1.1.md) · [v1.4.0](docs/RELEASE_1.4.0.md) · [v1.3.6](docs/RELEASE_1.3.6.md) · [v1.3.5](docs/RELEASE_1.3.5.md) · [v1.3.0](docs/RELEASE_1.3.0.md)

> [!NOTE]
> **Hoja de ruta y contacto:** Por ahora, las próximas mejoras estarán pensadas según lo que quiera la comunidad.
>
> Si quieres integrar un mod o proponer alguna mejora para el juego, puedes escribirme por **[Discord (`@maurylm`)](https://discord.com/users/291732408657510400)** o **[X (Twitter) @Maurylmn](https://x.com/Maurylmn)**.

### Novedades de v1.5.3.5 (Hotfix de mods)

- **Selector HD de `bundled_mods\alice_hal_g\hd_textures` (`rsx_d3d12_backend.c`):** escaneo de `%PS3_EXTRA_PLAYERS%\hd_textures` y `<exe_dir>\bundled_mods\*\hd_textures` para aplicar automáticamente los 7 `.hdp` 4K del selector modificado.
- **Alice y Hal-G con Female MC (`0x000576C0`):** encadenado `bakugan_extra_player_load` antes de `refresh_player_model_slots` (`extra_players_hooks.inc` + `mc_bridge.cpp`) para que Alice y Hal-G carguen sus modelos 3D junto con Female MC.
- **Compatibilidad de Female MC 1.3.4 en `>= 1.5.3.4` (`mod_catalog.h` + `player_config.cpp`):** `is_port_compatible()` y `pal_pack()` ahora aceptan `>= 1.5.3.4` y exportan `PS3_MOD_FEMALE_MC=1`.

### Novedades de v1.5.3.4

- **Mejora importante de rendimiento y logs silenciosos en Release:** fast-path en `vm_write`, coherencia SPU inline, worker SPSC asíncrono de vertex-fetch, precalentado paralelo de caché fría PSO/FP y logs diagnósticos en rutas calientes (`[FRAME]` / `[flow]` stderr) desactivados por defecto en Release.
- **Compatibilidad total EU (`BLES00758`) / US (`BLUS30356`) y auto-update de mods:**
  - Eliminada la restricción `pal &&` en `player_config.cpp` para que **White Naga** y **Alice & Hal-G** funcionen igual en EU y US desde el launcher.
  - `launcher.cpp` ahora respeta `entry.pal_only` al descargar/actualizar (`white_naga`, `alice_hal_g`, `anime_cards` y `female_mc` v1.3.4+ en US) y resuelve copias incluidas en `bundled_mods\` con `player::pal_pack()` para que se actualicen solas.
  - Habilitados los hooks de **Alpha Hydranoid** (`text_manager_get_text`, `func_0026D1B0`, `func_0026D3B4`) también en US.
- **Corrección de ratón y teclado (Game Options):** corregido el clic izquierdo en las flechas `<` y `>` del menú de opciones de partida (`CRuleTask`) con ratón y teclado activos.
- **Female MC v1.3.4, Alpha Hydranoid y Arena Enhancement v1.5:**
  - **Female MC:** gracias a **`@nsyds0096`** (Discord) y a **`lunaway024`** — gracias a la usuaria `lunaway024` por hacerme notar que los diseños de la versión anterior no encajaban y mandarme sus propios diseños como aporte para el mod.
  - **Alpha Hydranoid** (paquete aparte): aporte de **`brotherjeppa2320`** (carta: [Pinterest](https://mx.pinterest.com/pin/61080138757559888/) · esfera 3D: [Cults3D](https://cults3d.com/es/modelo-3d/juegos/anime-accurate-alpha-hydranoid)).
  - **Arena Enhancement v1.5:** `BakuganArena.dll` actualizado.

| Alpha Hydranoid (Tienda) | Diseños de Female MC v1.3.4 |
| --- | --- |
| ![Alpha Hydranoid](docs/images/v1.5.3.4/alpha_hydranoid_shop.webp) | ![Female MC v1.3.4](docs/images/v1.5.3.4/female_mc_outfits_134.webp) |

### Novedades de v1.5.3.3

- **Autoguardado silencioso y recuperación tras cierres:** guardado automático en segundo plano por eventos (cinemáticas, victorias en combate, compras en tienda y cambios de mazo) con escritura atómica, copias de seguridad y avisos de recuperación localizados.
- **ABI nativo de plugins en proceso v1 (`BakuganArena.dll`):** se carga directamente dentro del juego sin inyección remota, incluido de forma opcional y con total coexistencia junto a `female_mc`.
- **White Naga v1.3 y Female MC v1.1:** White Naga actualizado con VFX y SFX del rayo de Fase 2 corregidos, y Female MC independiente actualizable (trajes, peinados y accesorios GLB nativos más 137 voces); agradecimiento especial a **`@nsyds0096`** (Discord) por el modelo de White Naga y los diseños de trajes de Female MC.
- **Portugués brasileño (`pt-br` v1.3) para PAL y NTSC-U:** pack completo de traducción compatible con `BLES00758` y `BLUS30356`, con corrección UTF-8 en subtítulos; gracias a **Placionda** ([YouTube](https://www.youtube.com/@placionda)).
- **Catálogo remoto de mods preparado para GameBanana:** catálogo gestionado desde Git retirando Backblaze B2, con comprobación automática de actualizaciones al iniciar y verificación SHA-256.
- **Correcciones de estabilidad, Linux y 21:9:** mayor margen de memoria (254 MB) para sesiones largas, corrección temporal de centrado 16:9 en monitores ultrawide 21:9, ajuste automático de `vkd3d` e instalador completo del pack HD en Linux, y soporte de mandos con `gamecontrollerdb.txt`.

| White Naga v1.3 | Female MC v1.1 | Autoguardado silencioso |
| --- | --- | --- |
| ![White Naga v1.3](docs/images/v1.5.3.3/white_naga_showcase.webp) | ![Female MC v1.1](docs/images/v1.5.3.3/female_mc_showcase.webp) | ![Autoguardado silencioso](docs/images/v1.5.3.3/autosave_showcase.webp) |

### Compatibilidad Total con Mods y Gestor Modular

`BakuganLauncher.exe` estrena un **gestor de mods** conectado al [catálogo de mods en GitHub](https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods). Se pueden añadir nuevos mods fácilmente: el launcher los detecta, descarga, verifica por SHA-256, instala, actualiza, activa o quita en un clic **sin necesidad de actualizar el launcher**. También puedes añadir tus propias texturas personalizadas en `mods/custom_textures` (funciona incluso con Texturas HD desactivado).

![Gestor de mods en BakuganLauncher v1.5.3](docs/images/v1.5.3/launcher-mods.png)

| White Naga jugable | Hal-G en la Arena de batalla | Alice en la Arena de batalla |
| --- | --- | --- |
| ![White Naga jugable](docs/images/v1.5.3/white-naga.jpg) | ![Hal-G en la Arena de batalla](docs/images/v1.5.3/hal-g-arena.jpg) | ![Alice en la Arena de batalla](docs/images/v1.5.3/alice-arena.jpg) |

### Mods Incluidos y Disponibles en v1.5.3

- **White Naga jugable (PAL `BLES00758` y NTSC-U `BLUS30356`).** Incluido por defecto en el instalador (`bundled_mods/`) y actualizable desde **Mods**. Añade a White Naga (Darkus, especie 66, ranura 38 de la tienda, 500 BP, 470 G) con esfera, animación de apertura, retrato y selector de 6 atributos propios.
- **Alice y Hal-G jugables (PAL `BLES00758` y NTSC-U `BLUS30356`).** Incluidos por defecto en el instalador (`bundled_mods/`) y actualizables desde **Mods**. Añade a Alice y Hal-G como personajes seleccionables en la Arena de batalla con voces.
- **Modos de dificultad (`Hard`, `Nuzlocke`, `Randomlock`).** Reglas de reto alternativas disponibles desde **Mods** y RecompStore, guardadas en un archivo aparte sin modificar tu partida (puedes volver a **Normal** cuando quieras). Además admite actualizaciones externas mediante `BakuganChallenge.dll` desde el catálogo de mods para ajustar reglas o corregir fallos sin tocar el juego base.
- **Cartas del anime y texturas personalizadas.** Selector **Cartas del anime** (**Original**, **Anime** o **Anime HD**, ambos con frente de carta Gate), copia offline y actualizaciones desde **Mods**, además de soporte genérico de `mods/custom_textures`.
- **Pack de texturas HD 2.1 (~503 MB).** Pack 4K actualizado para interfaz 2D, fuentes, retratos y fondos.
- **Banda sonora de Nintendo DS (~265 MB) y Save Editor 1.1 (~11 MB).** Instalables, actualizables o eliminables directamente desde **Mods**.
- **Multijugador Online (Beta) — Próximamente.** Visible en el listado de mods pero deshabilitado hasta terminar las pruebas del equipo.

### Mejoras de Calidad de Vida (QoL) y Actualizador

- **Selector de 6 atributos de Preyas.** Sustituye la ruleta aleatoria de Preyas por un selector determinista 2×3 de los seis atributos con todos los retratos precargados.
- **Actualizador interno completo del juego.** `BakuganLauncher.exe` comprueba GitHub Releases, descarga la actualización, verifica su SHA-256 y la instala automáticamente en un clic (desactivado bajo RecompLauncher).
- **Recordar ruta de `EBOOT.elf`.** Seleccionas tu dump una sola vez y el launcher lo recuerda (`Game/Path`).
- **Carpeta de datos personalizada.** Permite mover partidas, `player.ini`, mods y caché de shaders fuera de `C:\` desde **Carpeta de datos…**.
- **Saltar vídeos iniciales.** Opción **Saltar vídeos iniciales** (`SkipIntro`) para entrar directo a la pantalla de título/partidas.

### SHA-256 · VirusTotal (v1.5.3.5)

Los ocho artefactos de Windows registraron **0 detecciones (`0/XX`)** en VirusTotal API v3. Cada resultado enlaza a su informe público.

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

### Efectos ambientales y partículas en las seis arenas (v1.5.2.9)

El calor ondula el aire en **Pyrus**, las gotas de agua salpican la pantalla en **Aquos**, las ráfagas de viento atraviesan **Ventus** y el polvo se levanta en **Subterra**. En **Darkus**, una sombra circular se cierra poco a poco. **Haos** recupera los destellos dorados y el desenfoque radial original del rugido del Bakugan. La mira se mantiene nítida.

| Aquos · Salpicaduras | Subterra · Polvo | Darkus · Sombra circular |
| --- | --- | --- |
| ![Gotas de agua sobre la arena de Aquos](docs/images/v1.5.2.9/arena-aquos.webp) | ![Polvo suspendido al apuntar en Subterra](docs/images/v1.5.2.9/arena-subterra.webp) | ![Sombra circular alrededor de la mira en Darkus](docs/images/v1.5.2.9/arena-darkus.webp) |

### Más novedades de v1.5.2.9

- **Cinemáticas y sombras.** Las escenas en tiempo real se reproducen a su ritmo nativo y mantienen la sincronización con el audio. El juego compila los shaders con DXC y recurre a FXC si hace falta. También se corrigieron los huecos en las sombras de los personajes y pequeños defectos de las texturas y el HUD.
- **Mods.** Abre **Mods** en `BakuganLauncher.exe` para descargar, instalar o quitar la **música de Nintendo DS** (~265 MB) y el **Save Editor 1.1** (editor de partidas) (~11 MB). El tema de los menús se repite completo. Si falta una pista, suena la original de PS3. Se conservan las voces y los efectos de sonido. Cierra el juego antes de editar una partida.
- **Controles al rodar.** Pulsa **Cruz/A** para saltar. La estabilización del eje vertical del giroscopio ayuda a evitar saltos accidentales. **Controles → Alternar R2** está apagado por defecto. Mantén **R2/RT** para dirigir o activa la opción para pulsar una vez y soltar con otra pulsación.
- **Launcher y Recomp Store.** **Idioma del juego** pasa a **Pantalla y gráficos**, entre Fluidez de imagen y Texturas HD. El manifiesto `recomplauncher.json` incorpora la dirección con pulsación alternada y la opción de abrir el launcher antes de jugar. En Windows también puedes instalar ambos mods durante la configuración inicial.

**¿Vienes de v1.5.2?** También puedes elegir entre 720p, 1080p (por defecto), 1440p y 4K de resolución interna. La imagen se mantiene centrada en 16:9 por HDMI. Se incluyen SMAA, generación de fotogramas FSR 3.1 en combates compatibles y el pack opcional de texturas HD 2.0. Las versiones anteriores añadieron variantes de los seis atributos, corrigieron la ruleta de atributos de Preyas (Attribute Roulette) e incorporaron avisos de actualización en el launcher.

#### v1.5.2.7

- **Audio de cinemáticas sincronizado.** Las paradas largas del host (compilación de shaders y PSO, inicialización de FSR 3.1, cambio de Frame Generation, redimensionado de la swap chain) retienen el consumo de audio del guest y lo reanudan en el mismo bloque, así las cinemáticas 3D dejan de desfasarse.
- **Sombras corregidas.** El sesgo de profundidad se limita según el ancho del shadow map: el pelo, el cuello y las golas a contraluz ya no agujerean la sombra del personaje. La profundidad y las sombras en crudo usan filtro punto y LOD bias 0. Cubre 720p, 1080p y 4K.
- **Todos los Bakugan en los seis atributos.** Las 38 ranuras de la tienda aceptan Fi/Agua/Tierra/Luz/Oscuridad/Viento, con los retratos reescritos dentro de `D00.ARC` y geometría completa en cada compañero. Preyas, Angelo y Diablo siguen vendiéndose en Aquos con sus atributos nativos de combate.
- **Minijuegos corregidos.** La Attribute Roulette de Preyas recibe siempre tres atributos válidos y distintos, y se precargan todos los slots de retrato; un mando sin giroscopio agita con la lectura cruda del stick derecho sin mover el stick que ve el juego.
- **Pack HD y prompts.** El pack `.hdp` respeta el presupuesto por modelo y publica tamaño y SHA-256; los atlas de botones del launcher, el HUD y los avisos siguen el dispositivo seleccionado.
- **Aviso de actualización en el launcher.** `BakuganLauncher.exe` consulta la última release de GitHub, la compara con su propia versión y ofrece la página de descarga, sin bloquear la ventana y sin ejecutarse bajo RecompLauncher.

### Bakugan en los seis atributos

Directo de la tienda: la misma especie con su color, icono y precio por atributo,
lista para cualquier baraja.

| Dragonoid Aquos | Fortress Ventus | Gorem Darkus |
| --- | --- | --- |
| ![Dragonoid Aquos](docs/images/v1.5.2.7/dragonoid-aquos.webp) | ![Fortress Ventus](docs/images/v1.5.2.7/fortress-ventus.webp) | ![Gorem Darkus](docs/images/v1.5.2.7/gorem-darkus.webp) |

| Hydranoid Haos | Skyress Subterra | Tigrerra Pyrus |
| --- | --- | --- |
| ![Hydranoid Haos](docs/images/v1.5.2.7/hydranoid-haos.webp) | ![Skyress Subterra](docs/images/v1.5.2.7/skyress-subterra.webp) | ![Tigrerra Pyrus](docs/images/v1.5.2.7/tigrerra-pyrus.webp) |

| Tentaclear Darkus |
| --- |
| ![Tentaclear Darkus](docs/images/v1.5.2.7/tentaclear-darkus.webp) |

#### v1.5.2.5

- **Resolución interna nativa (720p / 1080p / 1440p / 4K).** Reemplaza FSR 1.0 por escalado interno real en D3D12 (1080p por defecto), con AMD FSR 3.1 Frame Generation (hasta 60 FPS) disponible en todas las resoluciones y SMAA aplicado solo a la escena 3D antes del HUD y textos.
- **Pack de texturas HD 2.0 (opcional).** Rehecho para el render interno a 4K: 76 texturas BC7 DDS con todas las fuentes principales, retratos de personajes, menús, marcos del HUD y fondos 2D en 4K.
- **Correcciones de pantalla, audio y launcher.** Pantalla completa encaja 16:9 sin estirado por HDMI, WASAPI sigue automáticamente cambios/desconexiones de audífonos o salida de audio, los filtros gráficos (`Vivid`/`Anime`, LOD bias, anisotrópico) se aplican correctamente y el launcher escala bien en pantallas 4K con alto DPI.

#### v1.5.2

- **NTSC-U `BLUS30356`.** El instalador y el launcher aceptan el disco americano y arrancan el ejecutable correspondiente; `BLES00758` (PAL) sigue funcionando.
- **Gráficos en el launcher.** Modo de salida, SMAA, anisotropía, sesgo LOD y color se guardan en `player.ini` y aparecen en RecompLauncher. El AA corre después de RCAS a la resolución de salida y la pasada final quita bandas con un dither de medio LSB.
- **Perfiles de mando y launcher.** Bindeos e iconos por dispositivo para mandos PlayStation, Xbox, Nintendo y genéricos, con keymap v3 y una disposición renovada del launcher.
- **Menú de pausa.** `Start` abre y cierra el menú con la inclinación Sixaxis activa.
- **Pack HD opcional.** Escenarios, HUD y efectos se descargan del repositorio de mods, se verifican por SHA-256 y se guardan en el perfil.
- **Recomp Store.** Easy Setup, soporte del AppImage de Linux y el mismo manifiesto dentro del ZIP y del AppImage.

### Teclado y ratón nativos

**Dónde:** `BakuganLauncher.exe` → **Usar teclado y ratón como control** (desactivado por defecto; se guarda como `[Input] PcControls=1` en `player.ini`).

No es un remapeo de teclas a botones. El port reutiliza la ruta de puntero del modo Wii del propio juego (`CHidManagerWii::SetPointerEnabled`, `CPointerDraw`, `GetPointerPixelXY`), así que el ratón se publica como puntero J1 nativo: al pasar por encima se selecciona el Bakugan bajo el cursor en listas y en la bandeja 3D, el clic confirma, y el resaltado de arena y el Shooting Battle se comportan como el Wii Remote. El cursor de Windows cede el paso al sprite J1 dentro del área de juego y vuelve en diálogos, el selector de guardado, la barra de título y los bordes de pantalla. En combate, el movimiento del ratón también alimenta el stick izquierdo y el Sixaxis, así que apuntar, cargar y rodar usan la misma entrada que un mando. El mapa nativo es:

| Entrada | Acción |
| --- | --- |
| Clic izquierdo | Cruz (confirmar, elegir, lanzar) |
| Clic derecho / `Esc` | Círculo (atrás) |
| Movimiento del ratón | Puntero J1; stick izquierdo y Sixaxis en fases de combate |
| Agitar el ratón | Sacudida Sixaxis (lanzamiento y minijuego de potencia) |
| `WASD` / flechas | Cruceta |
| `Espacio` | R2 (mantener para cargar, soltar para disparar) |
| `Enter` / `Backspace` | Start / Select |
| `Q` / `E` | Cuadrado / Triángulo |
| `1` / `2` / `3` | L1 (anterior) / R1 (siguiente) / L2 |
| Rueda del ratón | L3 |

Consulta [Controles de PC y gestión del cursor](docs/PC_CONTROLS.md).

### Bakugan restaurados en la tienda

La versión retail de PS3 incluye los datos completos de Manion, Ravenoid, Warius y Terrorclaw, pero deja la mayoría de variantes desactivadas en las tablas de la tienda. La v1.5.1 restaura esas filas sin tocar las partidas:

| Bakugan | Elementos | Precio |
| --- | --- | --- |
| **Manion** | Subterra, Aquos, Darkus, Haos, Ventus | 5.000 P |
| **Ravenoid** | Ventus, Haos, Pyrus | 5.000 P |
| **Warius** | Pyrus, Aquos, Darkus | 5.000 P |
| **Terrorclaw** | Ventus | 12.000 P |

Conservan modelos, animaciones y audio; las variantes de elemento reutilizan el modelo de la especie con texturas recoloreadas. Las partidas de versiones anteriores funcionan tal cual. Las filas restauradas quedan siempre activas y ya no tocan los datos de guardado.

| Manion Subterra | Ravenoid Ventus | Warius Pyrus |
| --- | --- | --- |
| ![Manion Subterra](docs/images/v1.5.1/shop-manion-subterra.webp) | ![Ravenoid Ventus](docs/images/v1.5.1/shop-ravenoid-ventus.webp) | ![Warius Pyrus](docs/images/v1.5.1/shop-warius-pyrus.webp) |

<details>
<summary>Más variantes de la tienda y Terrorclaw Ventus</summary>

| Manion Aquos | Manion Darkus | Manion Haos |
| --- | --- | --- |
| ![Manion Aquos](docs/images/v1.5.1/shop-manion-aquos.webp) | ![Manion Darkus](docs/images/v1.5.1/shop-manion-darkus.webp) | ![Manion Haos](docs/images/v1.5.1/shop-manion-haos.webp) |

| Manion Ventus | Ravenoid Haos | Ravenoid Pyrus |
| --- | --- | --- |
| ![Manion Ventus](docs/images/v1.5.1/shop-manion-ventus.webp) | ![Ravenoid Haos](docs/images/v1.5.1/shop-ravenoid-haos.webp) | ![Ravenoid Pyrus](docs/images/v1.5.1/shop-ravenoid-pyrus.webp) |

| Warius Aquos | Warius Darkus | Terrorclaw Ventus |
| --- | --- | --- |
| ![Warius Aquos](docs/images/v1.5.1/shop-warius-aquos.webp) | ![Warius Darkus](docs/images/v1.5.1/shop-warius-darkus.webp) | ![Terrorclaw Ventus](docs/images/v1.5.1/shop-terrorclaw-ventus.webp) |

</details>

### Rendimiento en DirectX 12 en batallas de 4 personajes

Medido con el banco de batalla 4P (`diagnostics/battle4p-bench`, misma ruta grabada, compilación Release):

| Por fotograma, batalla de 4 | Antes (strips expandidos) | Ahora (indexado + compacto) |
| --- | --- | --- |
| Vértices | ~392k verts × 256 B ≈ 96 MiB | ~19,7 MiB |
| Búfer de índices | no se usaba | ~0,7 MiB |
| **Total** | **≈ 96 MiB** | **≈ 20,4 MiB (−79 %)** |

- **Dibujo indexado real.** `DrawIndexedInstanced` con búfer de índices por paridad y strip-cut de 16/32 bits; el camino anterior expandía cada strip a una lista de vértices de 256 B.
- **Staging preasignado.** 48 MiB de vértices y 8 MiB de índices por paridad (tres paridades) reservados al arrancar, así la batalla no crece ni copia el stream a mitad de combate. `RSX_VB_INITIAL_MIB` amplía la reserva de vértices; el crecimiento queda como respaldo.
- **Constantes más baratas.** El bloque de constantes del VS se reutiliza mientras no cambia, y `NV4097_SET_TRANSFORM_CONSTANT` se consume en bloque (hasta 32 dwords por comando) con rango sucio exacto.
- **Biblioteca PSO persistente.** Los pipelines se serializan en `shadercache/pso_v1_<adaptador>.bin`; una segunda sesión carga ~717 KB y resuelve ~133 pipelines desde ahí, compilando solo 2 nuevas.
- **Presentación asíncrona.** Swapchain de tres backbuffers, hilo de presentación dedicado y fence por fotograma mantienen al hilo del juego fuera de la espera del VSync (latencia DXGI máxima de 2). El tope sigue en 30 FPS nativos: esto quita bloqueos y mejora la regularidad del frame-time.

### Hotfix de mandos

- **Sixaxis restaurado.** La regresión venía del proveedor de entrada autoritativo del launcher, que marcaba el puerto del mando como desconectado; ahora el puerto vuelve a reportar el mando conectado y sus sensores.
- **Vibración siempre activa.** Se eliminó el ajuste de intensidad; los mandos compatibles reciben el 100 % del nivel que pide el juego.

### Recomp Store, seguridad y documentación

- **Recomp Store.** Un manifiesto `recomplauncher.json` validado permite a RecompLauncher descubrir, instalar y actualizar el port desde el catálogo. [Ficha del juego en el catálogo](https://recomplauncher.com/game/bakugan-battle-brawlers-ps3-recomp).
- **Endurecimiento del launcher.** `SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_APPLICATION_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32)` bloquea la carga de DLL desde el directorio de trabajo. El launcher usa el runtime estático de MSVC (`/MT`, CFG, ASLR, DEP, high-entropy VA) y solo depende de DLL de Windows, SDL3 y GDI+.
- **Endurecimiento del instalador.** El desinstalador rechaza rutas e hijos que resuelven a través de reparse points o junctions antes de borrar nada.
- **Documentación.** Ambos README incluyen 17 capturas WebP de la tienda restaurada y los avisos dinámicos.

### Verificación de la v1.5.2.9 en VirusTotal

Los siete archivos registraron **0 detecciones**. Compara el SHA-256 de tu descarga con el de la tabla. Cada resultado enlaza al informe correspondiente.

| Archivo | Tamaño | SHA-256 | VirusTotal |
| --- | ---: | --- | ---: |
| `Bakugan-Battle-Brawlers-Recomp-1.5.2.9-win64.zip` | 90.723.948 B | `e0357796a0ac72c978037d1462b14366cc2d1f4c0ef238baf6a2b272af1ae144` | [0/65](https://www.virustotal.com/gui/file/e0357796a0ac72c978037d1462b14366cc2d1f4c0ef238baf6a2b272af1ae144) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.2.9-x86_64.AppImage` | 82.430.456 B | `a5233346bf52b9acf4e838ccb4ad386bf322dc875132bc1b91aef1675b0dc77e` | [0/63](https://www.virustotal.com/gui/file/a5233346bf52b9acf4e838ccb4ad386bf322dc875132bc1b91aef1675b0dc77e) |
| `BakuganRecomp.exe` | 58.603.520 B | `aa817084c943634a5807bd8eb537db4e32aab4b3f84f2737cdacdc230566eceb` | [0/68](https://www.virustotal.com/gui/file/aa817084c943634a5807bd8eb537db4e32aab4b3f84f2737cdacdc230566eceb) |
| `BakuganRecomp-US.exe` | 58.601.472 B | `9c0ab76b58bfd859c8c7588df751d2b7952c78513011e661e87c92476072c6f4` | [0/68](https://www.virustotal.com/gui/file/9c0ab76b58bfd859c8c7588df751d2b7952c78513011e661e87c92476072c6f4) |
| `BakuganLauncher.exe` | 429.056 B | `7f75c7f839e5f6357a4af25fa22c9df789c718c31345a6be956773dd699b5e2b` | [0/66](https://www.virustotal.com/gui/file/7f75c7f839e5f6357a4af25fa22c9df789c718c31345a6be956773dd699b5e2b) |
| `BakuganSetup.exe` | 73.728 B | `e13cf3be145b2aace46a7476b7000fe800590ff4ffffff221fef162fe97d910d` | [0/69](https://www.virustotal.com/gui/file/e13cf3be145b2aace46a7476b7000fe800590ff4ffffff221fef162fe97d910d) |
| `Uninstall.exe` | 34.816 B | `bfdae82f67356e2f5e3cbbf40d280476dc0daccf3a95479398b721bd08a55837` | [0/69](https://www.virustotal.com/gui/file/bfdae82f67356e2f5e3cbbf40d280476dc0daccf3a95479398b721bd08a55837) |

<details>
<summary>Versión anterior (v1.5.2.7)</summary>

Los siete artefactos dieron **0 detecciones** en VirusTotal.

| Archivo | SHA-256 | VirusTotal |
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
<summary>Versión anterior (v1.5.2.5)</summary>

Los siete artefactos dieron **0 detecciones** en VirusTotal.

| Archivo | SHA-256 | VirusTotal |
| --- | --- | --- |
| `BakuganRecomp.exe` | `f94e789653d2b4516803db2c57c3a4f44380ced0ec6582415131c6930d6e674f` | [0/68](https://www.virustotal.com/gui/file/f94e789653d2b4516803db2c57c3a4f44380ced0ec6582415131c6930d6e674f) |
| `BakuganRecomp-US.exe` | `8750d029e12c57fbae2d7c1815e84241e1c8e81d15c7aec4aac2587a1100122a` | [0/67](https://www.virustotal.com/gui/file/8750d029e12c57fbae2d7c1815e84241e1c8e81d15c7aec4aac2587a1100122a) |
| `BakuganLauncher.exe` | `3b63b24f7c5fb7bf794b65fb8f6265eadc2ac9ef756ffdbcc6daaee9bd214e51` | [0/69](https://www.virustotal.com/gui/file/3b63b24f7c5fb7bf794b65fb8f6265eadc2ac9ef756ffdbcc6daaee9bd214e51) |
| `BakuganSetup.exe` | `592255c2d765768240e58934fc6fa6c5019fe2fdc052afa76543c6d5291bf81f` | [0/69](https://www.virustotal.com/gui/file/592255c2d765768240e58934fc6fa6c5019fe2fdc052afa76543c6d5291bf81f) |
| `Uninstall.exe` | `897a61716d45c2522059c3017f33844fdcf0f15d703610b644691a83e02ea7cf` | [0/69](https://www.virustotal.com/gui/file/897a61716d45c2522059c3017f33844fdcf0f15d703610b644691a83e02ea7cf) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.2.5-x86_64.AppImage` | `86bc59f4d03a809ba777e8a5b8f7c870f06a89e3bdd4be874e2e0d1161c50bd2` | [0/62](https://www.virustotal.com/gui/file/86bc59f4d03a809ba777e8a5b8f7c870f06a89e3bdd4be874e2e0d1161c50bd2) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.2.5-win64.zip` | `990e2c6e760411f4b7b74cf5465168547a89d30f8fd3029f6232c8dc3fc7d170` | [0/65](https://www.virustotal.com/gui/file/990e2c6e760411f4b7b74cf5465168547a89d30f8fd3029f6232c8dc3fc7d170) |

</details>

### Rendimiento D3D12 y Gráficos
- **AMD FSR 3.1 Frame Generation (Optical Flow)**: Interpolación de 30 FPS nativos hasta ~60 FPS presentados en arenas compatibles con **separación de HUD (`hudless`)**, manteniendo menús, cartas e interfaz nítidos y sin artefactos.
- **Antialiasing SMAA y Reescalado FSR 1**: Pipeline completo con **SMAA**, **AMD FSR 1.0 (EASU + nitidez RCAS configurable)** en salidas 720p / 1080p / 1440p / 4K, y **Filtrado Anisotrópico 16x** (con protección para texturas 2D).
- **Caché Unificada de Shaders y Optimizaciones de Pipeline**: Caché unificada en disco (`fp_v4` / `vs_v1`) en `%LOCALAPPDATA%\BakuganRecomp\shadercache`, búsquedas por tabla hash, **dirty tracking de SRVs** para omitir escrituras redundantes y **atlas de fuentes persistente** en los overlays.
- **Modos de Pantalla y Diagnóstico**: Modos nativos `windowed`, `borderless` y `fullscreen` DXGI con relación de aspecto **16:9 exacta**, alternancia instantánea entre ventana y sin bordes con **`F11`** y overlay de diagnóstico en tiempo real con **`F12`**.

### Pacing y Jugabilidad a 30 / 60 FPS
- **Corrección de Cuantización en 144 Hz**: Solucionado el fallo que limitaba el ritmo de fotogramas a 28.80 FPS en monitores de 144 Hz, clavando **30.00 FPS estables**.
- **30 FPS Nativos y Modo Opcional de 60 FPS**: Los 30 FPS nativos quedan fijos por defecto (con interpolación opcional FSR 3.1 hasta ~60 FPS visuales), manteniendo además soporte opcional de 60 FPS nativos (`PS3_FPS_CAP=60`) con la corrección del flanco de `Start` para que el **menú de opciones/pausa en batalla** sea totalmente funcional.

### Audio SPU / MultiStream / WASAPI
- **Aceleración SIMD SSSE3 (~12x)**: Núcleos de audio SPU con SSE float y acceso rápido SSSE3 al Local Store para MultiStream.
- **Limitador Dinámico de Picos (Soft-Knee Limiter)**: Evita clipping y distorsión durante combates intensos, acompañado de limpieza de slots huérfanos, de-click y amortiguación adaptativa de jitter.
- **Priorización de ACKs de SPU y Cierre Ordenado de FMV**: La priorización de ACKs del buzón SPU evita bloqueos en ráfagas rápidas de disparos, y los hilos de vídeo/audio se cierran de forma ordenada durante cinemáticas FMV y al salir del juego.

### Sixaxis, Launcher e Instalador
- **Sixaxis y Controles Analógicos Refinados**: Emulación Sixaxis suavizada con **filtro EMA independiente de FPS**, zona muerta radial 2D, soporte calibrado para mandos con giroscopio real sin doble inclinación, **modo Híbrido** (corrige con el stick derecho incluso inclinando el mando), perfil **Estándar** por defecto y respuesta progresiva del stick izquierdo en diagonales.
- **Nuevo Launcher Oscuro Estilo Pyrus**: Interfaz bilingüe renovada (`BakuganLauncher.exe`) con mapa interactivo del mando (`assets/launcher/Control.png`), vibración SDL3 y selector de iconos de botones (`assets/button_prompts/`), la opción de **teclado y ratón** nativos, persistencia fiel de `player.ini`, gestión inteligente de visibilidad/captura del cursor y diálogo de confirmación de salida con **`Esc`** (solo en el launcher).
- **Runtime Autocontenido e Instalador**: `BakuganRecomp.exe` usa el runtime dinámico de MSVC (`/MD`) con las DLLs oficiales **firmadas por Microsoft** incluidas (sin necesidad de instalar VC++ Redistributable aparte); `BakuganLauncher.exe` se compila con runtime estático (`/MT`) y no tiene dependencia de VC++. AMD FidelityFX FSR 3.1 va en DLLs dedicadas. `BakuganSetup.exe` usa APIs nativas Win32 (`virtdisk.dll` / `IShellLinkW`), admite imágenes `.iso` y carpetas `PS3_GAME`, extrae SELF nativamente en C# mediante `SelfExtract` (con cero binarios de emuladores ni en el instalador ni en la carpeta final y respaldo silencioso `--eboot` por CLI) y protege partidas y `player.ini`.

---

## Requisitos del Sistema

| Componente | Requisitos Mínimos | Configuración Recomendada |
| :--- | :--- | :--- |
| **Sistema Operativo** | Windows 10 de 64 bits (Versión 1909+) o Windows 11 | Windows 10/11 de 64 bits (última actualización) |
| **Procesador (CPU)** | **x86-64 con soporte obligatorio de AVX2 y SSE4.1**<br>*(Intel Core 4ª gen Haswell / AMD Ryzen serie 1000 o superior)* | Procesador de 6 núcleos / 12 hilos con AVX2<br>*(Intel Core i5-10400 / AMD Ryzen 5 3600 o más reciente)* |
| **Memoria (RAM)** | 4 GB de memoria RAM | 8 GB de memoria RAM o superior |
| **Tarjeta Gráfica (GPU)** | Compatible con Direct3D 12 Feature Level 11_0<br>*(NVIDIA GeForce GTX 960 / AMD Radeon RX 460 / Intel Iris Xe)* | Compatible con Direct3D 12 Feature Level 12_0 (para FSR 3.1 Frame Generation)<br>*(NVIDIA GeForce RTX 2060/3050 / AMD Radeon RX 6600 o mejor)* |
| **Almacenamiento** | 6 GB de espacio disponible (compatible con HDD) | 6 GB de espacio disponible en SSD |
| **Sonido** | Dispositivo de audio compatible con Windows / WASAPI | Auriculares o altavoces estéreo / multicanal |
| **Dependencias de Runtime** | **Ninguna** (DLLs `/MD` firmadas por Microsoft incluidas; no requiere VC++ Redistributable) | — |
| **Copia del Juego** | Copia legal del disco original de PS3 (PAL `BLES00758` o NTSC-U `BLUS30356`) | Imagen `.iso` o carpeta `PS3_GAME` extraída |

> [!NOTE]
> Los binarios Release se compilan con **SSE4.1** y **AVX2** activados para los kernels SPU de audio y cómputo. Los procesadores sin soporte para AVX2 o SSE4.1 no son compatibles con los binarios precompilados.

---

## Requisito de Edición del Juego (PAL y NTSC-U)

> [!IMPORTANT]
> Esta recompilación es compatible con la **versión PAL en disco (`BLES00758`)** y la **versión NTSC-U en disco (`BLUS30356`)** de Bakugan: Battle Brawlers.
> Ambos discos salen del mismo build; el instalador detecta el serial en `PARAM.SFO` e instala el ejecutable correspondiente. El disco NTSC-U solo incluye audio y textos en inglés y francés.

Debes proporcionar tu propia copia legal del disco en formato **archivo ISO (`.iso`)** o una carpeta extraída que contenga `PS3_GAME/USRDIR/EBOOT.BIN`.

---

## Instalación y Cómo Jugar

### Instalación Nueva
1. Descarga el paquete completo de la versión **`Bakugan-Battle-Brawlers-Recomp-1.5.3.4-win64.zip`** desde la sección de [lanzamiento en GitHub](https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-recomp/releases/tag/v1.5.3.3).
2. Descomprime completamente el archivo ZIP en la carpeta que prefieras (mantén `payload` junto a `BakuganSetup.exe`).
3. Ejecuta **`BakuganSetup.exe`** desde la carpeta descomprimida.
4. Selecciona tu **archivo ISO PAL (`BLES00758`)** o **ISO NTSC-U (`BLUS30356`)**, o la carpeta **`PS3_GAME`** extraída (mediante **ISO...** o **Carpeta...**).
5. Elige la carpeta de destino y accesos directos (Escritorio / Menú Inicio), y pulsa en **Instalar / Actualizar**. `BakuganSetup.exe` copia los datos del juego y extrae `EBOOT.elf` nativamente con `SelfExtract` (sin binarios de emulador).
6. Abre el juego desde el acceso directo o ejecutando **`BakuganLauncher.exe`**, configura gráficos y controles, y pulsa **Jugar**.

### Actualizar desde una Versión Anterior
1. Cierra el juego y `BakuganLauncher.exe`.
2. Descomprime el ZIP y ejecuta **`BakuganSetup.exe`**.
3. Selecciona la carpeta donde ya lo tienes instalado y **deja el campo de ISO/carpeta en blanco**. El instalador actualizará los binarios y recursos del launcher reutilizando los datos del juego y conservando tus partidas guardadas y `player.ini`.

### Linux (AppImage)
- **Requisitos del sistema**: `umu-launcher` (`umu-run`), `zenity`, `7zip` (`7z`) y una GPU compatible con Vulkan 1.3 (para `vkd3d-proton` / Direct3D 12).
- **Instalación y ejecución**:
  ```bash
  chmod +x Bakugan-Battle-Brawlers-Recomp-1.5.3.4-x86_64.AppImage
  ./Bakugan-Battle-Brawlers-Recomp-1.5.3.4-x86_64.AppImage
  ```
- El Set Up descifra `EBOOT.BIN` con el mismo material de claves que el instalador de Windows; no hace falta un dump previamente descifrado.
- En el primer arranque pide tu archivo `.iso` o carpeta `PS3_GAME` (`BLES00758` PAL o `BLUS30356` NTSC-U), permite elegir la versión de Proton (`GE-Proton` mediante `umu-run` por defecto, `UMU-Proton` o cualquier Proton local de Steam/personalizado guardado en `~/.local/share/BakuganRecomp/linux_proton.conf`), guarda los datos, prefijo y partidas en `~/.local/share/BakuganRecomp/` y crea los accesos directos en el escritorio y en el menú de aplicaciones (se omiten automáticamente si usas Gear Lever o AppImageLauncher para evitar duplicados). Flags opcionales: `--play` (iniciar directo), `--proton` / acción **"Select Proton Version"** (cambiar Proton; `PROTONPATH=...` tiene prioridad), `--setup` (reabrir el asistente) y `--check` (mostrar rutas y estado de la instalación). Ejecútalo con `--help` para ver la lista completa.
- **SHA-256 (`Bakugan-Battle-Brawlers-Recomp-1.5.3.4-x86_64.AppImage`)**: `e7eee05eb51082f51951b8353d2d9260523305373efebc246d8e370bd6a09eb2`

---

## Controles y Sixaxis

El puente de entrada admite hasta **7 puertos simultáneos** combinando Teclado, Ratón y Mandos (DualShock 4, DualSense, Nintendo Switch Pro, Xbox/XInput y mandos genéricos SDL3). El mapa editable se reasigna desde **`BakuganLauncher.exe`**; el esquema nativo de PC usa los controles fijos de [Teclado y ratón nativos](#teclado-y-ratón-nativos).

### Teclado y ratón

Activa **Usar teclado y ratón como control** para usar ambos en el juego y el selector de partidas. Con la opción desactivada, el juego usa mandos físicos. F11, F12 y Alt+F4 siguen disponibles.

### Implementación del Sensor Sixaxis

Tres métodos de control funcionan simultáneamente y pueden ajustarse desde `BakuganLauncher.exe` (con el perfil **Estándar** activo por defecto):

- **Conducción con Ratón**: Inclinación natural con suavizado EMA independiente de FPS, zona muerta radial y retorno elástico al centro. La captura del cursor se adapta automáticamente a menús, overlays y Alt-Tab.
- **Stick Analógico Derecho**: Control suave de 360° en mandos estándar, acompañado de puntería progresiva en el stick izquierdo.
- **Giroscopio Físico y Modo Híbrido**: Soporte calibrado de sensores mediante SDL3 en DualShock 4, DualSense y Switch Pro sin doble inclinación. En modo **Híbrido**, puedes corregir la trayectoria con el stick derecho aunque el mando siga inclinado.

---

## Detalles Técnicos

- **Recompilación Estática AOT**: 15.682 funciones de PPU y 1.331 de SPU compiladas a código máquina x64 nativo con LLVM `clang-cl` `/O2`; el juego usa el CRT dinámico (`/MD`) con las DLLs oficiales firmadas por Microsoft, y el launcher es autocontenido (`/MT`). No se distribuye ni ejecuta ningún emulador de PS3.
- **Rutas SPU Aceleradas por SIMD**: Helpers SPU con SSE4.1 / AVX2 y núcleos de audio MultiStream con SSSE3 y SSE float.
- **HLE Direct3D 12**: Traductor de command buffers RSX con subida paralela de vértices, dirty tracking de SRVs, caché unificada de shaders en disco (`fp_v4`/`vs_v1`), SMAA, AMD FSR 1.0 y AMD FSR 3.1 Frame Generation con separación de HUD.
- **Audio WASAPI de Baja Latencia**: Mezcla multicanal con limitador dinámico soft-knee, amortiguación adaptativa de jitter y priorización de ACKs SPU.
- **Ubicación de Partidas y Ajustes**: Partidas en `%LOCALAPPDATA%\BakuganRecomp\dev_hdd0\home\00000001\savedata`; ajustes en `%LOCALAPPDATA%\BakuganRecomp\player.ini`.

---

## Agradecimientos y Créditos

Este port no hubiera sido posible sin la comunidad de emulación y recompilación de código abierto:

- **Equipo de PS3Recomp y Ned Heller ([sp00nznet](https://github.com/sp00nznet))**:\
  Nuestro más sincero agradecimiento a los creadores del proyecto de recompilación estática **[PS3Recomp](https://github.com/sp00nznet/ps3recomp)**. Su trabajo pionero en la traducción PPU/SPU y la arquitectura del runtime HLE hizo viable este proyecto.
- **Desarrolladores de RPCS3 ([RPCS3](https://github.com/rpcs3/rpcs3) / [rpcs3.net](https://rpcs3.net))**:\
  Por su emulador de PS3 y su documentación de ingeniería inversa sobre Cell Broadband Engine, RSX y el software del sistema PlayStation 3.
- **libsdl-org ([SDL3](https://github.com/libsdl-org/SDL))**:  
  Por el soporte multiplataforma de detección de mandos, vibración y lectura de sensores de movimiento.
- **AMD FidelityFX**:  
  Por FSR 1.0 (EASU + RCAS) y FSR 3.1 Frame Generation (Optical Flow).

---

## Aviso Legal y Responsabilidad

Bakugan: Battle Brawlers es © de Activision, Nowpro, Nelvana, Spin Master y Sega Sammy.  
Este proyecto es una recreación independiente de código abierto y **no está afiliado, respaldado ni patrocinado por Sony Interactive Entertainment, Activision ni los titulares de los derechos**.

**NO SE DISTRIBUYEN ARCHIVOS PROTEGIDOS POR COPYRIGHT, CÓDIGO PROPIETARIO, CLAVES NI DATOS DEL JUEGO.**  
Los usuarios deben poseer y proporcionar su propia copia original del disco de PlayStation 3 (`BLES00758` PAL o `BLUS30356` NTSC-U).
