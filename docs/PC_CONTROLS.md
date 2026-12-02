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

Los botones del mando se mantienen consistentes en todas las pantallas para no
romper menús, selección de Bakugan ni minijuegos:

| Entrada | Botón PS3 / acción |
| --- | --- |
| Clic izquierdo (`LMB`) | `Cross` (X) |
| Clic derecho (`RMB`) / `Esc` | `Circle` (O) |
| Clic en rueda (`MMB`) | `R2` |
| Rueda arriba / abajo | `L3` |
| `Espacio` | `R2` (mantenido, igual que `MMB`) |
| `WASD` / Flechas | D-pad (`Arriba` / `Izquierda` / `Abajo` / `Derecha`) |
| `Enter` | `Start` |
| `Backspace` | `Select` |
| `Q` | `Square` (Cuadrado) |
| `E` | `Triangle` (Triángulo) |
| `1` / `2` / `3` | `R1` / `L1` / `L2` |
| Mover ratón | Puntero J1; en combate (`Aiming`, `PowerAndThrow`, `Rolling`, `PowerBattle`, `SyncBattle`) también alimenta el stick izquierdo y Sixaxis |
| Agitar ratón | Sacudida Sixaxis (lanzamiento de Bakugan tras cargar con `R2` y minijuego de potencia) |

En listas con puntero y D-pad (`CPtCursorMgr`, `CGameBakuganTask` y `CNextBakuganSelectTask`), pasar el ratón selecciona el Bakugan bajo J1 y pulsar `WASD`/flechas cede la navegación al D-pad hasta que se vuelva a mover el ratón.

En la bandeja 3D, el marco de selección sigue a J1 según las posiciones
proyectadas de los Bakugan. El clic izquierdo actúa como X para elegir el
Bakugan resaltado y aceptar el lanzamiento.
En Shooting Battle, acercar J1 a un icono del anillo apunta a ese icono.
`Espacio` y el clic central disparan al pulsarlos.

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

## Compatibilidad

- `[Input] PcControls=0` en `player.ini` desactiva todo el esquema; vuelve el
  comportamiento anterior (solo mapeo de teclas a botones).
- Si el puerto 0 lo ocupa un mando físico, el puente **no** inyecta el puntero
  ni el esquema, así que Sixaxis, rumble, `PAD_REPLAY` y `MOUSE_SCRIPT` siguen
  igual.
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
