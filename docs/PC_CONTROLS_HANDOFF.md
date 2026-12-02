# Controles de PC — estado y traspaso

La fase 1 quedó validada en el escritorio del usuario. Esta sección recoge el
estado al cierre. Las secciones numeradas conservan el diagnóstico anterior como
referencia histórica. Los controles vigentes están en [PC_CONTROLS.md](PC_CONTROLS.md).

## Cierre de la fase 1

- Espacio y clic central actúan como R2. La rueda en ambas direcciones pulsa L3.
  J1 sigue al ratón y el cursor de Windows se oculta durante las cinemáticas.
- En la bandeja 3D, el getter lineal de `CShootControlBakuganTask` recibe el
  índice de la esfera bajo J1. La vista previa del tiro usa el atributo del
  Bakugan resaltado al alternar ratón y flechas.
- En Shooting Battle, el ratón sintetiza la dirección del stick en el getter
  de `CMiniGame01Task`. El flanco de R2 mantiene el disparo nativo.
- Los cambios de entrada del backend D3D12 se conservan en
  [el parche 0105](../patches/0105-d3d12-pc-mouse-and-cursor.patch).

La fase 2 empieza con las pruebas del usuario con dos mandos distintos.

## 1. Estado durante el diagnóstico inicial

Funciona:

- `Esc` ya no cierra el juego (es "Atrás"); `Alt+F4` sigue cerrando.
- El ratón mueve el puntero interno del juego en todas las fases (el mismo
  movimiento alimenta además el stick en `Aiming`/`Rolling`/`PowerBattle`).
- El esquema de teclado/ratón por fase está activo y es conmutable
  (`[Input] PcControls=0` en `player.ini`).
- El gameplay avanza (se corrigió el congelamiento; ver §5, bug 3).
- Los hooks de fase ya no rompen las tareas del juego.

No funciona / abierto:

- El sprite del cursor del juego (círculo con "J1") solo se dibuja en algunas
  pantallas; en el resto el asset parece vacío. Por eso el cursor de Windows se
  deja visible por defecto.
- **Selección con el ratón en menús/juego (el bloqueo principal):** el usuario
  reporta que el turno del jugador 1 no avanza. El sprite sigue al ratón, pero
  no está confirmado que el *hit-test* de botones coincida (ver §4 y §6).
- `BAKUGAN_PC_POINTER_INVERT="x"` empeora: con solo X invertida el ratón deja
  de funcionar. El valor por defecto `"xy"` es el único que mueve el sprite
  correctamente.

## 2. Archivos tocados

Port (`bakugan-recomp/`):

| Archivo | Cambio |
| --- | --- |
| `input_context.h` / `input_context.cpp` | **nuevo**: `GameInputContext`, publicación por flip con caducidad, `PointerTracker`, `content_to_pointer`, `apply_pc_scheme`, publicación del puntero |
| `input_bridge.cpp` / `.h` | captura de rueda, cursor único (sin captura ni recentrado), esquema por fase, `bakugan_input_pointer*` |
| `stubs.cpp` | todos los hooks guest (§3) |
| `player_config.cpp` / `.h` | `pc_controls` (`[Input] PcControls`, por defecto 1); `START` por defecto pasa de `Enter` a `P` |
| `main.cpp` | `bakugan_install_pc_input()` |
| `CMakeLists.txt` | `input_context.cpp` en `BakuganRecomp` y `PlayerInputTest` |

Toolkit (`ps3recomp-src/`, **ignorado por git**, cambios solo locales):

- `libs/video/rsx_d3d12_backend.c/.h`: `WM_MOUSEWHEEL` acumulado
  (`rsx_d3d12_backend_take_mouse_wheel`), rect 16:9 del contenido
  (`rsx_d3d12_backend_content_rect`), cursor del sistema
  (`rsx_d3d12_backend_set_cursor_visible`) y `Esc` sin diálogo de cierre.

Docs y tests: `docs/PC_CONTROLS.md`, `docs/PROJECT_GUIDE.md`,
`tools/tests/player_input_test.cpp` (25 comprobaciones nuevas).

## 3. Hooks instalados (`bakugan_install_pc_input`)

| Dirección | Original | Wrapper | Notas |
| --- | --- | --- | --- |
| `0x002A6AA0` | `CHidManagerWii::Update` | `pointer_hid_update` | llama al original y reescribe la posición (el original suma stick×20) |
| `0x002B4100` | wrapper que llama `PointerManager::Update` (`0x002B7458`) | `pointer_manager_frame` | pone `mgr+0x12=1`, `mgr+0x14=0` e inyecta posición antes del original |
| `0x002A64AC` | `CHidManagerWii::SetPointerEnabled` | `ctx_pointer_enabled` | si la fase es `Menu`/`ArenaCardSelect`, publica arena/menú según el flag |
| `0x0017E270` | `CMiniGame01Task::Update` | `shoot_battle_frame` | publica `ShootingBattle`, elige icono por cursor en `this+0x28`, llama al original |
| `0x000F2EC4` | `CShootControlHoukouTask` | `ctx_aiming` | `Aiming` + original |
| `0x000E0484` | `CShootControlTask` | `ctx_rolling` | `Rolling` + original |
| `0x000E8C68` | `CShootControlBakuganTask` | `ctx_throw` | `PowerAndThrow` + original |
| `0x0017A0B4` | `CMiniGame00Task` | `ctx_power` | `PowerBattle` + original |
| `0x00186100` | `CMiniGame02Task` | `ctx_sync` | `SyncBattle` + original |
| `0x004439C8` | `CardSetLocal::CHumanVI` | `ctx_arena` | `ArenaCardSelect` + original |

**Regla que ya costó un bug grave:** un wrapper que no llama al original
sustituye la función del juego. Todos los de la tabla llaman al original.

Solo se pueden hookear funciones que el juego despacha por la tabla
(`ppu_register_function` no intercepta `bl` directo). Antes de añadir un hook,
comprobar que no haya llamadas directas:

```powershell
Select-String -Path bakugan-recomp/recompiled/ppu_recomp_*.cpp -Pattern "func_XXXXXXXX\(ctx\)" | Measure-Object
```

## 4. Memoria guest verificada en `EBOOT.elf`

TOC del módulo: **`0x006BF858`**. Todos los `TOCFIX` del lift usan ese valor;
validar `ctx->gpr[2] == 0x006BF858` antes de derivar cualquier puntero (una
lectura mala devuelve 0, pero una escritura mala congela el juego).

| Qué | Cómo se obtiene |
| --- | --- |
| `CHidManagerWii*` | `vm_read32(vm_read32(TOC - 0x3810))` (holder `0x006EFEA8`) |
| `PointerManager*` | `vm_read32(vm_read32(TOC + 0x25DC))` (holder `0x006F1700`) |
| App manager | `vm_read32(vm_read32(TOC - 0x2084))` |
| Tabla de iconos de atributo | `vm_read32(TOC - 0x25C4)` |

Campos:

- `CHidManagerWii`: `+0x441C` float x, `+0x4420` float y,
  `+0x447C` byte enabled (puerto 0; offset `+port*8`), `+0x4490` contador.
- `PointerManager`: `+0x00/+0x04` norm xy, `+0x08/+0x0C` ui xy,
  `+0x12` enabled, `+0x13` is_valid, `+0x14` saltar refresco, `+0x15` dibujar.
- App manager: `+0x1C20` = número de iconos activos del Shooting Battle (≤ 8).
- Tabla de iconos: pares float en `+0x10 + 8*i`.
- `CMiniGame01Task`: índice de icono actual en `this + 0x28 + player`.

Conversiones (asm de `func_002A6104` y `func_002A6A2C`):

```text
GetPointerNormXY : norm_x = (x/1280 - 0.5) * 2
                   norm_y = (y/720  - 0.5) * 2      (y crece hacia abajo)
GetPointerPixelXY: ui_x = origen_x - x
                   ui_y = origen_y - y              (AMBOS ejes invertidos)
origen = int16 en (*(TOC + 0x220C)) -> +0x5398 -> +0x160 / +0x162
```

Constantes TOC útiles: `+0x2200`=1280, `+0x2204`=0.5, `+0x2208`=720,
`+0x2210`=25, `+0x2214`=1255, `+0x2218`=220, `+0x221C`=1060, `+0x2220`=695,
`+0x222C`=640, `+0x2230`=360, `+0x224C`=20.0.

Clamps de `IsPointerValid`: 16:9 `x∈[25,1255] y∈[25,695]`, 4:3 `x∈[220,1060]`.
`SetPointerEnabled(this,port,enable)` escribe `this+0x447C+port*8` y al activar
centra el puntero en `(640,360)`.

Botones del juego confirmados con asm (`rlwinm rX,rX,0,MB,MB` ⇒ máscara
`1<<(31-MB)`):

- Shooting Battle dispara con **R2 = 0x80** (`0x0017CCA0`, máscara `0x18`).
- Apuntado fija con **CROSS = 0x4** (`0x000F2780`, máscara `0x1d`).
- `CMiniGame02Task` solo lee **CROSS (0x4)**, **TRIANGLE (0x2)** y el par
  **R1|L1 (0x1a..0x1b)**; no lee Square/Circle/R2/L2.
- Carta de arena en minijuegos: **TRIANGLE = 0x2**.

## 5. Bugs reportados durante el diagnóstico inicial

1. **Ratón invertido** — corregido escribiendo `1280−x`, `720−y`
   (`GetPointerPixelXY` invierte ambos ejes). Con `BAKUGAN_PC_POINTER_INVERT="x"`
   el ratón deja de funcionar; `"xy"` (por defecto) es el valor bueno para el
   sprite.
2. **El cursor del juego no sustituye al ratón** — el sprite solo se dibuja en
   algunas pantallas; el asset parece vacío en el resto. Se dejó visible el
   cursor de Windows (`BAKUGAN_PC_OS_CURSOR=0` lo oculta para probar).
3. **Gameplay congelado** — causa raíz encontrada: los wrappers de fase
   sustituían las tareas del juego sin llamar al original. Corregido. Queda
   abierto el "no puedo avanzar" del turno del jugador 1 (ver §6).

## 6. Hipótesis durante el diagnóstico inicial

El sprite del puntero usa `GetPointerNormXY`; el hit-test de botones usa
`GetPointerPixelXY`, que invierte **ambos** ejes. Con la posición escrita como
`(1280−x, 720−y)` el sprite sigue al ratón, pero `ui` queda en
`(x, y)` con y desde arriba: si la UI espera y hacia arriba, el resaltado cae
en el botón opuesto y no se puede seleccionar nada.

Para cerrarlo sin adivinar:

1. Instrumentar `CPtCursorMgr::Update` (`0x0003D2C0`, sin llamadas directas, se
   puede hookear) o `HitTest` (`0x002A0594`) e imprimir `(ui_x, ui_y)` y el
   resultado, junto con la posición publicada por el host.
2. Comparar con la posición real en pantalla (el sprite) para deducir si `ui`
   va en y-arriba o y-abajo.
3. Si el conflicto es real (sprite y hit-test con orientaciones distintas),
   mantener dos representaciones: escribir en `+0x441C/+0x4420` lo que necesita
   `GetPointerNormXY` y corregir `ui` en el hook de `PointerManager`, o al revés.
4. Verificar después la fase de colocar carta: `CShootMainTask`
   (`0x00107CE0`, `0x00108040`, `0x0010838C`) **sí** tiene llamadas directas, así
   que no se puede hookear por tabla; hay que encontrar su despachador.

Traza disponible: `BAKUGAN_INPUT_TRACE=1` imprime transiciones de fase,
`[input] ptr ... mgr12= mgr13= mgr15= hid447C= pos=` una vez por segundo y la
selección de icono del Shooting Battle.

## 7. Build y verificación

```powershell
ninja -C bakugan-recomp/build BakuganRecomp BakuganLauncher PlayerInputTest PlayerPadProviderTest
.\bakugan-recomp\build\PlayerInputTest.exe
.\bakugan-recomp\build\PlayerPadProviderTest.exe
python -m compileall -q tools
python tools/test_repository_contract.py
```

Reglas del repositorio: no editar `bakugan-recomp/recompiled/` ni
`bakugan-recomp/spu/`; no ejecutar el juego en `WinSta0` ni en segundo plano
(el usuario lo lanza en su escritorio); `PS3_VERBOSE=0` al redirigir logs.
