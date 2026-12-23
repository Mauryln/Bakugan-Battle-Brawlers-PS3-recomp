# Launcher, idiomas y controles

## Uso

Abre `BakuganBrawlers.cmd` o `bakugan-recomp/build/BakuganLauncher.exe`.
«Guardar ajustes» conserva
la configuración; «Jugar» la guarda y abre el juego. Los cambios se aplican en el
siguiente arranque. La ventana se ajusta al área útil del monitor y a su DPI. El tema usa paneles oscuros,
acentos rojos/dorados y el fondo `PS3_GAME/PIC1.PNG` con la imagen
`PS3_GAME/ICON0.PNG` del dump local. Sin esas imágenes mantiene un tema utilizable.
Las imágenes no se copian al repositorio ni al paquete.

Los ejecutables llevan un icono propio y el juego se compila como aplicación
Windows: no abre consola. La barra de título del juego muestra sólo
«Bakugan: Battle Brawlers»; los contadores de FPS/draws quedan en los logs.
El instalador está documentado en [INSTALLER.md](INSTALLER.md).

- Izquierda, resolución interna 720p/1080p/1440p/2160p (1080p por defecto),
  anisotropía 1–16×,
  sesgo LOD (0 a -1) y color (Original/Vivo/Anime).
  El límite de FPS es fijo a 30 con pacing uniforme y no se expone en la interfaz.
- Derecha: idioma, mando concreto, sensibilidad de giroscopio/Sixaxis,
  zona muerta y editor interactivo gráfico de gamepad con representación visual
  completa del mando y detección inteligente de conflictos.
- **Usar teclado y ratón como control** está desactivado por defecto. Actívalo
  para usar el esquema nativo de PC y su puntero, incluso junto a mandos si
  hay un puerto libre. Con la casilla desmarcada, los menús, el juego y el
  selector de partidas reciben entrada de mandos físicos. F11, F12 y Alt+F4
  siguen disponibles como atajos de ventana y diagnóstico.
- Sixaxis unificado: giroscopio físico y stick derecho funcionan simultáneamente sin dropdown
  ni advertencias de conflicto (ambas fuentes se combinan de forma determinista para la bola).
- Idiomas manuales de esta edición EU: inglés, español, francés, alemán, italiano,
  neerlandés y sueco. «Automático» deja que el HLE consulte el idioma de Windows.
  La selección se comunica mediante `PS3_LANG`; el launcher no modifica assets.

En **Ventana**, la resolución interna determina el tamaño inicial del área de
juego, limitado por el área útil del monitor. **Sin bordes** y **Pantalla
completa** ocupan el monitor y ajustan el fotograma en 16:9. F12 muestra las
dimensiones de render y de presentación. La generación de cuadros FSR 3.1
está disponible a 720p. `PS3_EXCLUSIVE=1` activa DXGI exclusivo para diagnóstico.
Consulta [Notas de la 1.5.2.7](RELEASE_1.5.2.7.md).

## Aviso de actualización

Al abrirse, el launcher consulta la última release del repositorio (una petición
`HEAD` a `releases/latest` con 3 s de límite) y la compara con la versión del
ejecutable. Si hay una más nueva muestra el aviso bajo los controles y un botón
que abre la página de descarga en GitHub. La comprobación se ejecuta en segundo
plano y se omite cuando RecompLauncher gestiona el juego (`--data` o
`RECOMPLAUNCHER_DATA`).

## Mapeo

Selecciona «Editar teclado y ratón» o «Editar mando», pulsa el cuadro de una acción,
suelta los controles y pulsa la entrada nueva. Acepta tecla, botón de ratón,
botón del mando o dirección de un eje. Esc cancela, Supr borra y «Restablecer»
restaura sólo el mapa que se está editando. La captura caduca tras 15 segundos.

SDL usa posiciones físicas: `a`/south es el botón inferior (Cruz en PlayStation,
B en Nintendo); `b`/east es el derecho; `x`/west el izquierdo; `y`/north el superior.
Las palancas y gatillos mantienen valores analógicos. La zona muerta se aplica a
los ejes. La selección concreta se conserva por GUID y número de serie cuando
está disponible; mandos idénticos sin serie pueden ser ambiguos.

Consulta las asignaciones del esquema nativo en [Controles de PC](PC_CONTROLS.md).

## Sixaxis

SDL3 consulta acelerómetro y giroscopio del dispositivo. Si ambos se pueden
activar y leer, los datos físicos se convierten al informe PS3 de 10 bits.
DS4, DualSense y Switch Pro dependen del transporte/controlador que exponga SDL;
un dispositivo virtual XInput normalmente no ofrece sensores. No se fingen
sensores basándose sólo en el nombre del mando.

Sin lecturas válidas, o al elegir «Palanca R», sus direcciones simulan inclinación
y giro. «Impulso Sixaxis» (R3 en mando, F en teclado por defecto) emite un impulso
de lanzamiento y frenado de 200 ms; mantenerlo pulsado no lo repite. También está
disponible como alternativa manual cuando los sensores están activos.

Al rodar el Bakugan en combate, pulsar **Cruz / A** emite un pulso vertical
Sixaxis instantáneo para saltar en los tres modos (Híbrido, Solo sensores y Solo stick R),
estabilizando el eje Y del giroscopio para evitar saltos accidentales al girar. La casilla
**«Cambiar a presionar una vez para controlar el Bakugan»** (`[Input] ToggleSteerRolling`)
permite alternar la dirección al rodar con un toque de `R2 / RT` (pulsar una vez para
activar y otra para soltar) en lugar de mantenerlo pulsado.

El selector nativo de partidas recibe los botones remapeados del mando, incluyendo
la espera de liberación al salir. Para navegar con teclado y ratón, activa el esquema
nativo de PC antes de abrir el juego.
Al perder el foco se neutralizan botones, palancas, movimiento y captura de ratón.

## Plugins y temas del launcher

La cabecera incluye los selectores **Idioma** y **Tema**. El tema por defecto es
**Bakugan**; los temas y locales adicionales los aportan plugins nativos instalados en
`mods/` sin recompilar el launcher. **Mods** permite instalar, actualizar, activar o
quitar el mod descargable **Temas del launcher** (`themes`), que incluye Tokyo Night y
Tokyo Night Storm. Los cambios se aplican al reiniciar el launcher. Consulta
[Plugins nativos](PLUGINS.md) para el manifiesto y el ABI.

## Pestaña Mods (Banda sonora de Nintendo DS)

La cabecera del launcher incluye las pestañas **Ajustes** y **Mods**. En **Mods** está la casilla **«Usar música de Nintendo DS (desmarcado: banda sonora original de PS3)»**, guardada como `[Audio] DsMusic=0|1` en `player.ini` (y expuesta como `PS3_DS_MUSIC=1|0` al juego y en `recomplauncher.json`).

Para generar el paquete local `mods/ds_music/*.PAST` desde tu propia ROM de Nintendo DS:

```powershell
python tools/build_ds_music_mod.py --rom "<ruta-a-tu-rom.nds>"
```

Si una pista no está presente en `mods/ds_music/`, el juego vuelve automáticamente al `.PAST` original de PS3. Las voces dobladas y los efectos SFX nunca se sobrescriben.

Desde la misma pestaña **Mods** también puedes instalar, abrir y eliminar el **Editor de partidas (Save Editor 1.1)** (`mods/save_editor/`), descargado directamente desde `Mauryln/Bakugan-Battle-Brawlers-PS3-Mods` con verificación SHA-256 vía `BakuganSetup.exe`.

## Configuración y desarrollo

Archivo por usuario `%LOCALAPPDATA%/BakuganRecomp/player.ini`.
Se validan opciones, rangos y asignaciones al cargar. No contiene partidas.
El launcher elimina las variables de autocontrol antes de crear el proceso para
que una grabación anterior no pulse X/Start accidentalmente.

`tools/run.ps1 -WindowMode Fullscreen -Resolution 2160` permite diagnosticar el
render interno en 4K. Para el replay de pruebas consulta
[Defectos e instalador](DEFECTOS_Y_INSTALADOR.md). El formato padrec v1 solo
graba botones y sticks.

```powershell
.\.venv\Scripts\ninja.exe -C bakugan-recomp/build BakuganRecomp BakuganLauncher
.\.venv\Scripts\ninja.exe -C bakugan-recomp/build PlayerInputTest PlayerPadProviderTest
.\bakugan-recomp\build\PlayerInputTest.exe
.\bakugan-recomp\build\PlayerPadProviderTest.exe
```

SDL 3.4.20 se obtiene del paquete oficial x64 VC, con SHA-256 fijado en
`bakugan-recomp/cmake/SDL3.cmake`; `BAKUGAN_SDL3_ROOT` permite una copia local.
No necesita instalación global. Junto a ambos ejecutables se distribuyen
`SDL3.dll`, `licenses/SDL3.txt` y `shaders/fsr1/`. `cmake --install` incluye esos
componentes. El toolkit necesita el proveedor de `patches/0059-title-host-pad-provider.patch`;
no reaplicar el parche sobre el checkout actual, que ya lo contiene.

## Verificación de esta entrega

- Rama `test`, build Release clang-cl; renderer, lifts y assets no modificados.
- Pruebas: persistencia de mapas/opciones, datos inválidos, limpieza de autopress,
  conversión de sensores, NaN/respaldo, impulso, botones/ejes y presión analógica.
- El test de integración compila el `cellPad.c` real y verifica el informe guest
  big-endian, Cruz, gatillo analógico y cuatro palabras de Sixaxis.
- PS4 Controller físico: sensores detectados y lecturas con gravedad y movimiento;
  el usuario confirmó mapeo y movimiento. DualSense/Switch Pro aún no probados físicamente.
- Ventana inspeccionada completa en el monitor; arranque desde «Jugar» a
  `1280x720 -> 1920x1080`; menú completo observado; usuario confirmó audio,
  cinemáticas y mando normales.
- El usuario completó una partida Bakugan con esta build y confirmó su funcionamiento.
- Tema Bakugan inspeccionado en ventana completa y botón Guardar comprobado.
  Tab hasta Jugar + Enter inicia el proceso; los botones dibujados conservan foco y teclado.
- Bootstrap SDL sin copia local e instalación en staging local comprobados.
- Revisión independiente sin defectos importantes. Quedan por ampliar las pruebas
  de reconexión durante gameplay y recorrido completo con teclado/ratón.

Referencias de API: [SDL_UpdateGamepads](https://wiki.libsdl.org/SDL3/SDL_UpdateGamepads),
[sensores](https://wiki.libsdl.org/SDL3/SDL_GetGamepadSensorData),
[paquete oficial](https://github.com/libsdl-org/SDL/releases/tag/release-3.4.20).
Las unidades PS3 siguen la conversión del
[backend SDL de RPCS3](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Input/sdl_pad_handler.cpp).
