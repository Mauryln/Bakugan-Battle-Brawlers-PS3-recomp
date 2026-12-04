<div align="center">

# Bakugan: Battle Brawlers — Recompilación Nativa de PS3 para Windows

<p><strong>El lanzamiento original de PlayStation 3 (<code>BLES00758</code> PAL / <code>BLUS30356</code> NTSC-U), recompilado estáticamente a un ejecutable nativo de Windows x64 — ejecución 100 % nativa sin emuladores.</strong></p>

<p>
<a href="https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-recomp/releases/tag/v1.5.2"><img src="https://img.shields.io/badge/release-v1.5.2-blue.svg?style=flat-square" alt="Lanzamiento: v1.5.2"></a>
<img src="https://img.shields.io/badge/plataforma-Windows%20x64-0078D6?style=flat-square" alt="Plataforma: Windows x64">
<img src="https://img.shields.io/badge/gr%C3%A1ficos-Direct3D%2012-107C10?style=flat-square" alt="Gráficos: Direct3D 12">
<img src="https://img.shields.io/badge/t%C3%ADtulo-BLES00758%20%2F%20BLUS30356-c0392b?style=flat-square" alt="Título: BLES00758 / BLUS30356">
<img src="https://img.shields.io/badge/licencia-MIT-2ea44f?style=flat-square" alt="Licencia: MIT">
<img src="https://img.shields.io/badge/estado-jugable%20completo-brightgreen?style=flat-square" alt="Jugable de principio a fin">
</p>

[![Verified developer on RecompStore](https://recompstore.com/assets/press/verified-dark.svg)](https://recompstore.com/dev/mauryln)
<a href="https://recomplauncher.com/game/bakugan-battle-brawlers-ps3-recomp"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

<p>
<a href="README.md"><strong>English Version</strong></a> · Español ·
<a href="#novedades-y-correcciones-v152">Novedades (v1.5.2)</a> ·
<a href="#requisitos-del-sistema">Requisitos del Sistema</a> · 
<a href="#instalación-y-cómo-jugar">Guía de Instalación</a> · 
<a href="#controles-y-sixaxis">Controles y Sixaxis</a> · 
<a href="#agradecimientos-y-créditos">Créditos</a>
</p>

</div>

---

## Galería de Capturas

<div align="center">

### Pantalla Principal
![Pantalla Principal](docs/images/mainscreen.png)

### Arena de Batalla — Pyrus
![Arena Pyrus](docs/images/arena-pyrus.png)

### Arena de Batalla — Ventus
![Arena Ventus](docs/images/arena-ventus.png)

</div>

---

## Descripción del Proyecto

[Bakugan: Battle Brawlers](https://es.wikipedia.org/wiki/Bakugan:_Battle_Brawlers) (2009) se lanzó originalmente de manera exclusiva para consolas y nunca tuvo un port oficial de PC. Este proyecto recompila estáticamente el código binario **PPU (CPU)** y **SPU (DSP)** de la versión de PlayStation 3 a código C++ optimizado para Windows x64 utilizando el toolkit **[PS3Recomp](https://github.com/sp00nznet/ps3recomp)**, enlazado contra un runtime HLE que implementa las librerías del sistema sobre **Direct3D 12**, **WASAPI** e hilos nativos de Windows.

El juego es **completamente jugable de principio a fin**: modo historia, tutoriales, arenas de batalla, minijuegos de cartas, cinemáticas, videos FMV, multijugador (hasta 7 puertos) y sistema de guardado y carga funcionan de forma nativa.

---

## Novedades y Correcciones (v1.5.2)

[Notas de la v1.5.2](docs/RELEASE_1.5.2.md) · [v1.5.1](docs/RELEASE_1.5.1.md) · [hotfix v1.5.1.1](docs/RELEASE_1.5.1.1.md) · [v1.4.0](docs/RELEASE_1.4.0.md) · [v1.3.6](docs/RELEASE_1.3.6.md) · [v1.3.5](docs/RELEASE_1.3.5.md) · [v1.3.0](docs/RELEASE_1.3.0.md)

#### v1.5.2

- **NTSC-U `BLUS30356`.** El instalador y el launcher aceptan el disco americano y arrancan el ejecutable correspondiente; `BLES00758` (PAL) sigue funcionando.
- **Gráficos en el launcher.** Modo de salida, SMAA, anisotropía, sesgo LOD y color se guardan en `player.ini` y aparecen en RecompLauncher. El AA corre después de RCAS a la resolución de salida y la pasada final quita bandas con un dither de medio LSB.
- **Perfiles de mando y launcher.** Bindeos e iconos por dispositivo para mandos PlayStation, Xbox, Nintendo y genéricos, con keymap v3 y una disposición renovada del launcher.
- **Menú de pausa.** `Start` abre y cierra el menú con la inclinación Sixaxis activa.
- **Pack HD opcional.** Escenarios, HUD y efectos se descargan del repositorio de mods, se verifican por SHA-256 y se guardan en el perfil.
- **Recomp Store.** Easy Setup, soporte del AppImage de Linux y el mismo manifiesto dentro del ZIP y del AppImage.

#### Hotfix v1.5.1.1

Recomp Store añade el ajuste de teclado y ratón y el soporte de trofeos de PS3. Las filas restauradas de la tienda quedan activas para proteger las partidas. El hotfix corrige la navegación por teclado y sus iconos, migra una vez la asignación de teclas, recupera el movimiento 3D en Shake Battle y renueva el selector de guardado.

#### v1.5.1

- **Teclado y ratón nativos.** Activa **Usar teclado y ratón como control** en `BakuganLauncher.exe` para tener el esquema completo de PC. La ruta de puntero del modo Wii del propio juego controla a J1 en menús, avisos y minijuegos, y el cursor de Windows vuelve fuera del área de juego.
- **Bakugan restaurados.** Manion, Ravenoid, Warius y Terrorclaw Ventus vuelven a la tienda con sus modelos, animaciones, audio y precios balanceados. Las partidas existentes siguen funcionando y las filas restauradas quedan siempre activas.
- **Render de batalla en DirectX 12.** El dibujo indexado real con staging compacto recorta el tráfico de vértices e índices ~79 % en batallas de cuatro jugadores, los búferes reservados al arrancar eliminan el crecimiento a mitad de combate, y la biblioteca PSO persistente junto con la presentación asíncrona reducen los tirones por compilación y por VSync.
- **Iconos de botones dinámicos.** El modo Auto sigue al dispositivo del jugador que recibe el aviso: J1/J2 en cartas de inicio, cartas de habilidades, pantalla de preparación y duelos de sincronización.
- **Hotfix de mandos.** El Sixaxis y la vibración de SDL3 vuelven a funcionar; los mandos compatibles vibran con el nivel que pide el juego.
- **Recomp Store y empaquetado.** `recomplauncher.json` validado, carga de DLL endurecida en el launcher, desinstalador seguro ante junctions y documentación bilingüe con 17 capturas WebP.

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

El mapa editable sigue disponible con **PcControls** desactivado. Consulta [Controles de PC y gestión del cursor](docs/PC_CONTROLS.md).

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

### Naga — adelanto experimental

Naga se incluye como un adelanto aparte, no como una incorporación terminada. El disco retail contiene el modelo real del monstruo, texturas, audio y su fila de parámetros, y esta versión los restaura en la tienda, pero el resto sigue siendo provisional:

- **Sin modelo de esfera.** La forma de esfera reutiliza la malla de Dragonoid con texturas de Naga, y el retrato pequeño de la tienda es provisional.
- **Clips de combate reutilizados.** El idle y la pose se ven aceptables, pero las animaciones de ataque son clips de Dragonoid y no encajan con las proporciones de Naga.
- **Balance de prueba.** 470 G, stats 4/4/4/3/4, Darkus, 500 P.
- **Overlay opcional.** Solo aparece con el overlay local `mods/naga/` (`PS3_MOD_NAGA=1`); el overlay no se incluye en el instalador ni en el archivo de la release.

Es un adelanto del siguiente paso: añadir más Bakugan especiales como mods sin tocar el ejecutable. El plan técnico está en [Naga Fase 2](docs/NAGA_FASE2.md).

![Naga en la tienda con el overlay local opcional](docs/images/v1.5.1/shop-naga-optional.webp)

*Naga en la tienda restaurada con el overlay local opcional.*

### Iconos de botones dinámicos

Con **Iconos de botones → Automático**, cada aviso usa el dispositivo del jugador que lo recibe. En la captura, J1 juega con mando de PlayStation y J2 con mando de Nintendo en el mismo duelo de sincronización. En los menús manda J1. Al conectar o desconectar un mando, los iconos cambian sin reiniciar, y los estilos manuales cubren PlayStation, Xbox, Nintendo y teclado y ratón. Las cartas de inicio, cartas de habilidades, la pantalla de preparación y los duelos locales muestran los iconos de cada participante, mientras que la guía compartida inferior lista ambos dispositivos en el orden de los retratos.

![Avisos de PlayStation para J1 y Nintendo para J2 en un duelo de sincronización](docs/images/v1.5.1/prompts-battle-timing.webp)

*Cada lado del duelo usa su propio mando: PlayStation para J1, Nintendo para J2.*

<details>
<summary>Más ejemplos de avisos</summary>

| Iconos PlayStation y Nintendo en una carta de inicio         | Iconos de cartas de habilidades y modo de batalla            | Pantalla de preparación con un icono para cada jugador       |
| ------------------------------------------------------------ | ------------------------------------------------------------ | ------------------------------------------------------------ |
| ![Iconos PlayStation y Nintendo en una carta de inicio](docs/images/v1.5.1/prompts-gate-card.webp) | ![Iconos de cartas de habilidades y modo de batalla](docs/images/v1.5.1/prompts-battle-cards.webp) | ![Pantalla de preparación con un icono para cada jugador](docs/images/v1.5.1/prompts-battle-ready.webp) |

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

### Verificación de la v1.5.2 en VirusTotal

Los siete artefactos dan 0/73 detecciones en VirusTotal.

| Archivo | SHA-256 | VirusTotal |
| --- | --- | --- |
| `BakuganRecomp.exe` | `ce231873d7544270bc9bb9f0a3ab3938c59efddd12fb2c79f81926d281135565` | [0/73](https://www.virustotal.com/gui/file/ce231873d7544270bc9bb9f0a3ab3938c59efddd12fb2c79f81926d281135565) |
| `BakuganRecomp-US.exe` | `0c56db8b7136fa0b1bfcc3653fa30a8b89ab7b30aad41e14ad87cb5c09e2f04b` | [0/73](https://www.virustotal.com/gui/file/0c56db8b7136fa0b1bfcc3653fa30a8b89ab7b30aad41e14ad87cb5c09e2f04b) |
| `BakuganLauncher.exe` | `79fc9e826bdec86c1e98439f79dc59aa521c9a0092fa7225a9658b19d9d26fe3` | [0/73](https://www.virustotal.com/gui/file/79fc9e826bdec86c1e98439f79dc59aa521c9a0092fa7225a9658b19d9d26fe3) |
| `BakuganSetup.exe` | `ada4e75f92e2e7d196f55d3d4e6164549ee068b812ebed6a44b9f49b95cdec6a` | [0/73](https://www.virustotal.com/gui/file/ada4e75f92e2e7d196f55d3d4e6164549ee068b812ebed6a44b9f49b95cdec6a) |
| `Uninstall.exe` | `24143035883ddce08530f3cc2751339d95e0501ff242c162ee49e7e4b7d343a9` | [0/73](https://www.virustotal.com/gui/file/24143035883ddce08530f3cc2751339d95e0501ff242c162ee49e7e4b7d343a9) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.2-win64.zip` | `cf42167e9a7b559428a7a656ff24be6dab44be7997db7f16afee29355282b1d8` | [0/73](https://www.virustotal.com/gui/file/cf42167e9a7b559428a7a656ff24be6dab44be7997db7f16afee29355282b1d8) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.2-x86_64.AppImage` | `44418e1cef5d514be3815679ffc5409e63c6b9f7540fd6cdbaed34cdfa3b2b71` | [0/73](https://www.virustotal.com/gui/file/44418e1cef5d514be3815679ffc5409e63c6b9f7540fd6cdbaed34cdfa3b2b71) |

### Verificación de la v1.5.1.1 en VirusTotal

Los cinco artefactos de la v1.5.1.1 no presentan detecciones.

| Archivo | SHA-256 | VirusTotal |
| --- | --- | --- |
| `BakuganRecomp.exe` | `0b8d381733cf2acb6220bf7123e90453ddf65f244d7a7e5d6d3f8ff80be0889e` | [0/68](https://www.virustotal.com/gui/file/0b8d381733cf2acb6220bf7123e90453ddf65f244d7a7e5d6d3f8ff80be0889e) |
| `BakuganLauncher.exe` | `5ed37776a723ef8710d6e885f2c3caadff251f90edd130a6757d9be6be085611` | [0/69](https://www.virustotal.com/gui/file/5ed37776a723ef8710d6e885f2c3caadff251f90edd130a6757d9be6be085611) |
| `BakuganSetup.exe` | `0eb26040d071fa02a764eac31762fbb1343e5424b50010f927275da1c6bdfc9b` | [0/69](https://www.virustotal.com/gui/file/0eb26040d071fa02a764eac31762fbb1343e5424b50010f927275da1c6bdfc9b) |
| `Uninstall.exe` | `d55960377cdd7f57ee6187f6c30ebb503ea1d4412b705e23d82812072d0070a0` | [0/69](https://www.virustotal.com/gui/file/d55960377cdd7f57ee6187f6c30ebb503ea1d4412b705e23d82812072d0070a0) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.1.1-win64.zip` | `1be8387531fa7bba8143ed42c68f8a0a2374ae43c3670b5bfe122162f7ae8321` | [0/67](https://www.virustotal.com/gui/file/1be8387531fa7bba8143ed42c68f8a0a2374ae43c3670b5bfe122162f7ae8321) |

Las siguientes capacidades vienen de versiones anteriores y siguen activas en la v1.5.2.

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
1. Descarga el paquete completo de la versión **`Bakugan-Battle-Brawlers-Recomp-1.5.2-win64.zip`** desde la sección de [lanzamiento en GitHub](https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-recomp/releases/tag/v1.5.2).
2. Descomprime completamente el archivo ZIP en la carpeta que prefieras (mantén `payload` junto a `BakuganSetup.exe`).
3. Ejecuta **`BakuganSetup.exe`** desde la carpeta descomprimida.
4. Selecciona tu **archivo ISO PAL (`BLES00758`)** o **ISO NTSC-U (`BLUS30356`)**, o la carpeta **`PS3_GAME`** extraída (mediante **ISO...** o **Carpeta...**).
5. Elige la carpeta de destino y accesos directos (Escritorio / Menú Inicio), y pulsa en **Instalar / Actualizar**. `BakuganSetup.exe` copia los datos del juego y extrae `EBOOT.elf` nativamente con `SelfExtract` (sin binarios de emulador).
6. Abre el juego desde el acceso directo o ejecutando **`BakuganLauncher.exe`**, configura gráficos y controles, y pulsa **Jugar**.

### Actualizar desde una Versión Anterior (v1.2.0 - v1.5.1)
1. Cierra el juego y `BakuganLauncher.exe`.
2. Descomprime el ZIP y ejecuta **`BakuganSetup.exe`**.
3. Selecciona la carpeta donde ya lo tienes instalado y **deja el campo de ISO/carpeta en blanco**. El instalador actualizará los binarios y recursos del launcher reutilizando los datos del juego y conservando tus partidas guardadas y `player.ini`.

### Linux (AppImage)
- **Requisitos del sistema**: `umu-launcher` (`umu-run`), `zenity`, `7zip` (`7z`) y una GPU compatible con Vulkan 1.3 (para `vkd3d-proton` / Direct3D 12).
- **Instalación y ejecución**:
  ```bash
  chmod +x Bakugan-Battle-Brawlers-Recomp-1.5.2-x86_64.AppImage
  ./Bakugan-Battle-Brawlers-Recomp-1.5.2-x86_64.AppImage
  ```
- El Set Up descifra `EBOOT.BIN` con el mismo material de claves que el instalador de Windows; no hace falta un dump previamente descifrado.
- En el primer arranque pide tu archivo `.iso` o carpeta `PS3_GAME` (`BLES00758` PAL o `BLUS30356` NTSC-U), permite elegir la versión de Proton (`GE-Proton` mediante `umu-run` por defecto, `UMU-Proton` o cualquier Proton local de Steam/personalizado guardado en `~/.local/share/BakuganRecomp/linux_proton.conf`), guarda los datos, prefijo y partidas en `~/.local/share/BakuganRecomp/` y crea los accesos directos en el escritorio y en el menú de aplicaciones (se omiten automáticamente si usas Gear Lever o AppImageLauncher para evitar duplicados). Flags opcionales: `--play` (iniciar directo), `--proton` / acción **"Select Proton Version"** (cambiar Proton; `PROTONPATH=...` tiene prioridad), `--setup` (reabrir el asistente) y `--check` (mostrar rutas y estado de la instalación). Ejecútalo con `--help` para ver la lista completa.
- **SHA-256 (`Bakugan-Battle-Brawlers-Recomp-1.5.2-x86_64.AppImage`)**: `44418e1cef5d514be3815679ffc5409e63c6b9f7540fd6cdbaed34cdfa3b2b71`

---

## Controles y Sixaxis

El puente de entrada admite hasta **7 puertos simultáneos** combinando Teclado, Ratón y Mandos (DualShock 4, DualSense, Nintendo Switch Pro, Xbox/XInput y mandos genéricos SDL3). El mapa editable se reasigna desde **`BakuganLauncher.exe`**; el esquema nativo de PC usa los controles fijos de [Teclado y ratón nativos](#teclado-y-ratón-nativos).

### Mapas de Teclado y Ratón

- **Mapa editable** (`PcControls=0`, por defecto): cualquier tecla se reasigna en `BakuganLauncher.exe` → **Controles**. Los valores por defecto están abajo.
- **Esquema nativo de PC** (`PcControls=1`, activa **Usar teclado y ratón como control**): añade el puntero J1, la conducción con ratón y los controles fijos de combate, descritos en [Teclado y ratón nativos](#teclado-y-ratón-nativos).
- **Atajos del sistema**: `F11` y `F12` funcionan en ambos mapas; `Alt+F4` cierra el juego.

#### Mapa editable por defecto

| Acción de PS3 / Función | Tecla / Entrada por Defecto | Función en el Juego |
| :--- | :--- | :--- |
| **Cruz (✕)** | `X` *(o Clic Izquierdo del Ratón)* | Confirmar / Saltar / Acción principal |
| **Círculo (○)** | `C` | Cancelar / Retroceder |
| **Cuadrado (□)** | `Z` | Ataque / Carta de habilidad |
| **Triángulo (△)** | `T` | Especial / Carta de inicio |
| **Cruceta y Stick Izquierdo** | Teclas de flecha (`↑`, `↓`, `←`, `→`) | Navegación / Movimiento / Puntería |
| **Stick Derecho** | `I` (arriba), `J` (izquierda), `K` (abajo), `L` (derecha) | Cámara / Inclinación Sixaxis |
| **Impulso Sixaxis** | `F` | Impulso de lanzamiento Sixaxis |
| **Start** | `P` | Menú de pausa / opciones |
| **Select** | `Tab` | Estado / Mapa / Detalles |
| **L1 / R1** | `1` / `2` | Cambiar cartas / Zoom de cámara |
| **L2 / R2** | `Q` / `E` | Acciones secundarias / Vista previa |
| **L3 / R3** | `3` / `R` | Pulsación de sticks |
| **Conducción Sixaxis** | **Movimiento del Ratón** / Stick Derecho / Giroscopio | Guiar la esfera Bakugan en la arena |
| **Cambio de Pantalla** | `F11` | Alternar al instante Ventana ↔ Sin bordes |
| **Overlay de Diagnóstico** | `F12` | Mostrar métricas de FPS / frame-time / ajustes en tiempo real |

> `Esc` no es una tecla del mapa editable. En el esquema nativo de PC actúa como Círculo (Atrás); en el launcher abre la confirmación de salida.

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
