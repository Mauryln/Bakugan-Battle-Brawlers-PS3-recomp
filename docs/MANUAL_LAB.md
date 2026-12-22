# 1.5.3 · Fase A · Laboratorio Manual

## Cierre de Fase A en PAL

El usuario confirmó en escritorio dos Manual distintos en `ab` y solo J2 con
perfil en `b-only`. Los hashes de Historia se conservaron en ambas sesiones.
Referencias locales en `diagnostics/manual-<id>/manual.log` con identificadores
`8fa8181c60ad415fb5e71971b01d4f6a` y `7ee3d7cc6d6d479c8c4ca943d273f9ba`,
respectivamente.

- **Fase E.** Ambas trazas muestran MenuCount 5, MenuCursor 0 → 1,
  MenuChoice −1 → 1 y MenuDispatch 1 antes del selector. Arena es la
  segunda fila. Conservar la transición original por 0x192830.
- **Fase F.** LoadCtor registra puerto/plaza 0/0 y 1/0. La plaza observada
  no identifica al dueño. En `ab` ambas solicitudes ListLoad2 dieron 1
  con resultado 0. En `b-only` J1 dio 0 con resultado CANCEL (1) sin copia
  BKN y J2 dio 1 con resultado 0.
- Las tres cargas aceptadas verificaron BKNCheck y BKNBody en estado 1
  (0x3670 y 0x3660 bytes). Reutilizan el banco 1 en 0x104D6B00. Bank pasa
  de 0 a 2 al cargarlo y BankAccess confirma el destino. El banco 0 queda
  en 2 en `ab` y 0 en `b-only`. Los bancos 2 y 3 quedan en 0. Sin eventos
  BankPublish, no se puede deducir una residencia permanente por jugador.
  Solo se observó BattleTurn de J1. Queda por seguir la vida del mazo y
  del modelo de cada jugador a través de los turnos y de la revancha.

## Repetición local sin red

En PowerShell nueva desde la raíz del repositorio, conecta los dos controles
antes del arranque y deja los puestos en orden. Con un solo mando físico y
teclado comprueba primero quién controla J1. Para PAL se usa BLES00758.
Para BLUS30356 establece además `$env:BAKUGAN_MANUAL_REGION='US'` antes de
arrancar, con el dump US en `game` y la build Release en `build-us`.

```powershell
$env:PS3_VERBOSE = '0'
$env:BAKUGAN_MANUAL_TRACE = '1'
```

1. Si ya están preparadas las copias en `%LOCALAPPDATA%\BakuganRecomp\manual-lab\profiles`,
   el laboratorio usa `A\<título>-PLAYER-DATA-00` y `B\<título>-PLAYER-DATA-01`.
   Pasa directamente a `ab`. Si falta una de las dos, la prueba que la necesita
   se detiene. El modo `b-only` no copia A.
2. Sin copias importadas, A se lee del slot 00 de Historia de la instalación
   independiente y B de `manual-lab\<título>-PLAYER-DATA-00`. En ese caso puedes
   crear B con `$env:BAKUGAN_MANUAL_MODE='create-b'` y `.\BakuganBrawlers.cmd`.
   Guarda en Historia y cierra normalmente. Durante esa sesión J1 usa el
   selector de la raíz temporal y al cierre se conserva el último slot. Para usar
   otros slots propios asigna `BAKUGAN_MANUAL_A` y/o `BAKUGAN_MANUAL_B` a la
   carpeta completa de cada slot antes de la prueba. Solo usa guardados propios
   compatibles. Se verifican región por nombre de slot, presencia de PARAM.SFO,
   firma BKN, versión 5 y tamaños real y declarado.
   No se validan todos los campos internos de un archivo de terceros.

```powershell
$env:BAKUGAN_MANUAL_MODE = 'ab'
.\BakuganBrawlers.cmd
```

3. Recorre las cinco filas una por una, vuelve a Arena de batalla y confirma.
   En opciones del jugador cambia CPU2 por J2. Elige Manual con J1 y después
   con J2. Cada elección carga automáticamente el único slot de su propietario,
   sin abrir el overlay. Compara retratos, apariencia, nombre, mazo, partner,
   cartas y G-Power en el selector, en combate y en la revancha. Regresa al
   menú y cierra con Alt+F4. Si falla, conserva igualmente la traza.

```powershell
$env:BAKUGAN_MANUAL_MODE = 'b-only'
.\BakuganBrawlers.cmd
```

4. J1 no tiene fuente Manual. Prueba Manual con J1 antes y después de cargar B
   con J2, volviendo atrás si es necesario. J1 no debe ver B ni poder cargarlo.
   Si Arena está bloqueada, anótalo. No se fuerza ninguna transición ni se
   modifican los indicadores de disponibilidad del juego.

Al salir se comparan hashes de los originales y se retiran las copias de trabajo.
Tras una interrupción pueden quedar copias privadas en la carpeta de sesión.
Comparte solo `diagnostics/manual-<id>/manual.log` de cada prueba y el modo.
Los logs normales del runner en esa misma carpeta pueden contener datos privados.
Para volver al modo normal cierra esa PowerShell o elimina las variables
`BAKUGAN_MANUAL_*` de su entorno.

## Lectura de la traza

Máximo de 2048 líneas por ejecución. Los índices empiezan en cero, −1 indica
dato desconocido o no aplicable. Solo se anotan direcciones guest. La tabla
de despacho se modifica al activar el laboratorio. Para las llamadas directas
el generador extrae variantes privadas en el directorio de build, incluidos
los saltos de cola. Los lifts de ambas regiones se mantienen intactos.

- `MenuCount` lee +0x9C, `MenuCursor` +0x88 y `MenuChoice` +0x1C. Contrastar
  con las pulsaciones y con `MenuDispatch` al entrar en 0x192830. En los ítems
  el estado 0–4 identifica la fila al insertarla y 10–14 la fila en los
  métodos virtuales candidatos.
- `SelectAction` lee +0x2CD. Los índices candidatos son +0x2CE y
  +0x24 + 10 × índice. `LoadCtor` comprueba r8 y r6 contra +0xCC y +0xC8.
  `CharaIcon` observa el propietario +0x118. `BattleTurn` usa el registro
  de combate real y su estado indica CPU. La correspondencia entre puerto y
  plaza debe comprobarse con los controles físicos.
- `ManualLab` distingue `ab` (1), `b-only` (0) y `create-b` (2).
- `ListLoad2` requiere tarea activa en estado 1, operación 5, solicitud y
  callbacks correspondientes. Estado 1 admite la fuente privada, 0 indica
  ausencia de perfil, −1 tarea o TOC inválidos, −2 operación distinta,
  −3 solicitud o callbacks no reconocidos, −4 propietario fuera del ensayo o
  índices cambiados desde el constructor. El puerto identifica la fuente y la
  plaza puede diferir. Una denegación pasa una lista vacía a `funcList` y sigue
  la ruta CANCEL del selector. `ListLoad2Result` indica éxito (0) o cancelación (1).
- `BKNCheck` y `BKNBody` distinguen cabecera válida y coincidencia inmediata
  con el cuerpo copiado. `Bank` codifica en bits 0 y 1 los indicadores no nulos
  +0x2A y +0x362E. `BankAccess` registra el retorno del accesor. `BankPublish`
  comprueba cada referencia contra banco +0xB4 si se ejecuta 0x20C8D8.
  En los callbacks de copia, estado 1 significa hacia el bloque indexado y
  0 hacia el búfer. El destino de una copia temporal no demuestra por sí solo
  que los mazos se conserven en batalla.
