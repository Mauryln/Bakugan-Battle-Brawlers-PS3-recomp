# Controles de PC (teclado + ratón + cursor)

Esquema nativo de PC para el port Windows x64. Sustituye la idea de "mapear
teclas a botones del mando" por enrutamiento por **fase de juego**: la misma
entrada física produce botones distintos según lo que el juego esté haciendo.

## Cómo se decide la fase

`bakugan-recomp/input_context.h` define `GameInputContext`. Los hooks de
`stubs.cpp` publican la fase desde la propia actualización de cada tarea:

| Fase | Hook (dirección guest) |
| --- | --- |
| `Menu` | por defecto, y menú de pausa abierto (`func_00114CB4` con estado >= 2) |
| `ArenaCardSelect` | `CardSetLocal::CHumanVI` (`0x004439C8`) |
| `Aiming` | `CShootControlHoukouTask` (`0x000F2EC4`) |
| `BakuganTray` | `CShootControlBakuganTask` (`0x000E8C68`), estados 4 y 5 |
| `PowerAndThrow` | `CShootControlBakuganTask` (`0x000E8C68`), demás estados |
| `Rolling` | `CShootControlTask` (`0x000E0484`) |
| `PowerBattle` | `CMiniGame00Task` (`0x0017A0B4`) |
| `ShootingBattle` | `CMiniGame01Task` (`0x0017E270`) |
| `SyncBattle` | `CMiniGame02Task` (`0x00186100`) |

La fase caduca sola: si su tarea deja de ejecutarse durante 12 frames
(`cellGcm_flip_request_count`) se vuelve a `Menu`.

`BAKUGAN_INPUT_TRACE=1` imprime las transiciones y la selección de icono del
Shooting Battle.

## Controles unificados (PcControls=1)

Activa **Usar teclado y ratón como control** en el launcher para habilitar
el mapa nativo de PC y su puntero. La casilla está desmarcada por defecto
y el launcher guarda la elección como `[Input] PcControls` en `player.ini`.

Los botones del mando se mantienen consistentes en todas las pantallas para no
romper menús, selección de Bakugan ni minijuegos:

| Entrada | Botón PS3 / acción |
| --- | --- |
| Clic izquierdo (`LMB`) | `Cross` (X) |
| Clic derecho (`RMB`) / `Esc` | `Circle` (O) |
| Rueda arriba / abajo | `L3` |
| Espacio | R2 (mantener para cargar, pulsar para disparar) |
| `WASD` / Flechas | D-pad (`Arriba` / `Izquierda` / `Abajo` / `Derecha`) |
| `Enter` | `Start` |
| `Backspace` | `Select` |
| `Q` | `Square` (Cuadrado) |
| `E` | `Triangle` (Triángulo) |
| `1` / `2` / `3` | `L1` (anterior) / `R1` (siguiente) / `L2` |
| Mover ratón | Puntero J1; en combate (`Aiming`, `PowerAndThrow`, `Rolling`, `PowerBattle`, `SyncBattle`) también alimenta el stick izquierdo y Sixaxis |
| Agitar ratón | Sacudida Sixaxis (lanzamiento de Bakugan tras cargar con `R2` y minijuego de potencia) |

En listas con puntero y D-pad (`CPtCursorMgr`, `CGameBakuganTask` y `CNextBakuganSelectTask`), pasar el ratón selecciona el Bakugan bajo J1 y pulsar `WASD`/flechas cede la navegación al D-pad hasta que se vuelva a mover el ratón.

En la bandeja 3D, el marco de selección sigue a J1 según las posiciones
proyectadas de los Bakugan. El clic izquierdo actúa como X para elegir el
Bakugan resaltado y aceptar el lanzamiento.
En Shooting Battle, acercar J1 a un icono del anillo apunta a ese icono.
Pulsa Espacio para disparar.

## Iconos de teclado y ratón

Con **Iconos de botones → Automático**, los menús y la pausa muestran los
iconos del dispositivo que ocupa J1. Al conectar o desconectar un mando,
los iconos siguen la nueva asignación. Durante el turno de un jugador
local, los avisos de batalla siguen el dispositivo de ese jugador.
En las pantallas de cartas de inicio, cartas de habilidades y minijuegos de
duelo, los avisos de cada lado corresponden a su participante.
La guía compartida de la parte inferior muestra ambos iconos en el orden
de los retratos si usan dispositivos distintos.
El estilo de teclado y ratón corresponde al mapa nativo de PC, que se
activa con **Usar teclado y ratón como control** en el launcher o con
**Use keyboard and mouse as a controller** en RecompLauncher. En el launcher,
activa esa opción para editar el mapa de teclado. Desde la 1.5.2.5, al desactivarla
se conserva el mapa guardado y el juego recibe entrada de mandos físicos, incluso
si se desconecta el último mando. El selector de partidas aplica el mismo ajuste.

La primera carga de un `player.ini` antiguo restablece el mapa editable y
guarda `keymap_version=2` en `[Keyboard]`. En ese mapa las flechas controlan
el D-pad, WASD controla el stick izquierdo y T corresponde a Triángulo.

En el launcher, elige **Iconos de botones → Teclado y ratón**. Los avisos
2D usan los atlas del esquema PC, incluida la tecla Espacio para R2 y el
desplazamiento de rueda para L3. Las indicaciones de sacudida muestran
el ratón con marcas de movimiento. La selección de los iconos se guarda como
`button_prompts=keyboard_mouse` en `player.ini`.

Los atlas se generan localmente desde el volcado del juego con
`python tools/build_button_prompts.py --styles keyboard_mouse`.
La compilación copia los atlas a la carpeta de salida.

## Puntero: espejo, cursor y activación

`GetPointerPixelXY` (`0x002A6A2C`) devuelve `origen - coordenada` en **ambos**
ejes, así que la posición se escribe espejada. Si hiciera falta ajustarlo:

```powershell
$env:BAKUGAN_PC_POINTER_INVERT="xy"   # por defecto; "x", "y", "none"
```

La posición del ratón se publica en todas las fases. Con `PcControls=1`, la
flecha de Windows cede el paso a J1 cuando `CPointerDraw` lo dibuja dentro del
área de juego y también se oculta durante las cinemáticas. La flecha vuelve en
pantallas sin J1, fuera de la imagen y en el selector de guardado. El aviso
inicial de autoguardado usa el mismo sprite J1 que el menú. En fases de
combate (`Aiming`, `PowerAndThrow`, `Rolling`, `PowerBattle`, `SyncBattle`), el
movimiento también alimenta el stick izquierdo y el acelerómetro Sixaxis.

```powershell
$env:BAKUGAN_PC_OS_CURSOR="1"   # Forzar la flecha en el área de juego. "0" la oculta.
```

Quitar la variable restaura el comportamiento automático.

`CHidManagerWii::SetPointerEnabled` (`0x002A64AC`) se sigue para que las
pantallas que piden puntero (resaltado de arena, botón Volver) entren solas en
el flujo correcto.

## Sacudida Sixaxis en los minijuegos

El juego compara la aceleración entre muestras consecutivas por eje (1.0G en X,
1.2G en Y, 1.5G en Z) y clasifica la dirección, así que el pulso sigue al eje
dominante del gesto. El ratón solo aporta X e Y: el eje Z se sintetiza aparte y
se mantiene siempre activo. El eje no dominante conserva amplitud suficiente
para no romper las comprobaciones que exigen los tres deltas.

La ventana de sacudida se abre al leer el getter XYZ del juego (`0x0017B878` en
Power Battle y `0x00186EF4` en Sync Battle) y también por contexto
(`PowerBattle`/`SyncBattle`), que se publica incluso sin teclado/ratón para que
un jugador solo con mando la tenga activa. En el minijuego de ritmo esto es lo
que evitaba depender del tilt virtual, mucho menos sensible. Durante la sacudida
el cursor vuelve al centro al acercarse a un borde: esas fases solo leen
movimiento y así el gesto no se queda sin recorrido.

Los mandos sin giroscopio, y el modo **Solo stick R**, usan la palanca R como
sustituto del Sixaxis. Para la sacudida se lee la palanca **sin zona muerta ni
curva** (solo un guardia de deriva de 0.03), de modo que un meneo pequeño cuenta
igual que un movimiento del ratón. Ese muestreo crudo **solo alimenta el
minijuego**: el valor con zona muerta sigue siendo el que se envía como stick
derecho y el que genera el tilt, así que no cambia el movimiento del Bakugan.
En modo híbrido con giroscopio se mantiene la prioridad del movimiento físico.

```powershell
$env:BAKUGAN_SHAKE_TRACE="1"        # traza [shake]: sensores enviados, XYZ decodificado y eje
$env:SIXAXIS_SHAKE_AXIS_MODE="1"    # solo se mueve el eje dominante (0: ambos, por defecto)
$env:SIXAXIS_SHAKE_AMP="4.0"        # pico del eje dominante en G (3.5 por defecto)
$env:SIXAXIS_SHAKE_CROSS_AMP="2.0"  # pico del otro eje del ratón en G
$env:SIXAXIS_SHAKE_Z_AMP="3.0"      # pico del eje Z sintético en G
$env:SIXAXIS_SHAKE_HALF_MS="72"     # semiperiodo de la alternancia
$env:SIXAXIS_STICK_SPEED="12"       # unidades/s de la palanca R que saturan la fuerza
$env:SIXAXIS_SHAKE_CONTEXT="0"      # desactiva la ventana de sacudida por contexto
```

El juego decodifica `(sensor - 512) / 113` y satura en ±3.07G. El reposo de Y es
399 (-1G), así que su excursión positiva decodificada queda en ~2.6G mientras
la negativa llega al tope.

## Compatibilidad

- Con la casilla desmarcada y un mando conectado en modo automático, el
  teclado y el ratón no ocupan un puerto y el cursor se oculta dentro de la
  imagen del juego. El selector de partidas mantiene su entrada de escritorio.
- Si no hay un mando conectado en modo automático, queda disponible el mapa
  editable de teclado y ratón, sin el puntero del esquema nativo de PC.
- `Esc` ya no abre el diálogo de cierre (es "Atrás"); `Alt+F4` sigue cerrando.

## Pendiente de validación en el juego

Estos puntos necesitan una pasada interactiva (ver checklist del issue):

1. Verificar J1 en el aviso inicial y en Historia, y la flecha de Windows al
   mover el ratón a la barra de título o abrir el selector de guardado.
2. Confirmar los bits de Zoom, Detalles y los tres botones de Sync con
   `BAKUGAN_INPUT_TRACE=1`.
3. Confirmar la orientación de ejes del puntero (si se cruzan, basta invertir
   las dos escrituras en `write_pointer_position`).

El estado detallado, los hooks, la memoria guest verificada y los pasos
siguientes están en [PC_CONTROLS_HANDOFF.md](PC_CONTROLS_HANDOFF.md).
