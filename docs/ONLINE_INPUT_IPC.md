# 1.5.3 · Fases B y C · Entrada local por IPC

La prueba usa dos procesos Windows, el port y OnlinePadSim. No abre puertos,
instala controladores ni inicia streaming. OnlinePadSim lee el mando de Nintendo o simula un mando con el teclado
numérico. Su consola muestra los niveles de vibración recibidos.
El [cierre de Fase A](MANUAL_LAB.md) recoge las observaciones de Arena y Manual.

## Cierre de Fase B

Validación física confirmada por el usuario en escritorio con `ps4-switch`.
J1 (DualShock 4 por SDL directo) y J2 (Switch Pro por la pipe real) respondieron
por separado, mostraron sus propios iconos y recibieron vibración física.
Esta prueba valida el recorrido local sin streaming ni ViGEmBus.

## Fase C · InputProfile v1

Validación física completada en escritorio con `ps4-switch`. El usuario
confirmó que el DualShock 4 de J1 y el Switch Pro de J2 conservaron sus
ajustes independientes de botones, zona muerta, movimiento e iconos.
J2 pudo intercambiar Y/B, invertir el giro y conmutar ZR. Los archivos
player.ini originales se mantuvieron intactos.

La biblioteca reutilizable InputProfileClient toma la configuración local
del invitado. En el laboratorio se selecciona el directorio absoluto con
BAKUGAN_GUEST_DATA. El archivo se llama player.ini. Si se omite la variable,
la raíz aislada es `%LOCALAPPDATA%\BakuganRecomp\ipc-guest`. Si falta el INI
en la raíz predeterminada se usan valores por defecto. Con una ruta explícita
el archivo es obligatorio. El anfitrión comprueba que la ruta no sea un alias
de su propio archivo. La sala lee ambos perfiles sin migrarlos ni guardarlos.

El cliente resuelve bindings de familia, posición de botones y deadzone.
También envía los dos componentes del stick de agitación con el filtro de
deriva de la ruta local. El host conserva el estado de Sixaxis, los pulsos de
lanzamiento y las asistencias por puerto. El contexto del juego decide cuándo
activar agitación, salto y conmutación de dirección. Al perder el foco o
cambiar de sesión o generación se reinicia el estado. Ningún paquete contiene
el mapa físico, nombres, rutas, seriales ni opciones gráficas.

Para comprobar el remap de J2, añadir antes del arranque en la prueba física

```powershell
$env:BAKUGAN_GUEST_DATA = (Resolve-Path '.\diagnostics\input-profile-j2').Path
```

El perfil temporal de esta prueba intercambia las acciones cruz y cuadrado.
Y del Switch Pro confirma y B ejecuta cuadrado. Giro X invertido, sensibilidad
1,80, deadzone de stick 0,08 y ZR conmutable durante el rodamiento. Los iconos
representan la familia elegida y no cambian de posición con cada remap.
Para repetir la prueba en otro entorno, crear un player.ini independiente
con los siguientes ajustes en la raíz elegida.

```ini
[Player]
Version=1
[Input]
Mode=2
Motion=0
SixaxisProfile=3
Deadzone=0.08
GyroSensitivity=1.80
GyroDeadzone=0.03
SixaxisCurve=0.35
SixaxisSmoothing=0.25
GyroInvertX=1
GyroInvertY=0
ToggleSteerRolling=1
button_prompts=nintendo
[Keyboard]
keymap_version=3
[Gamepad.Nintendo]
14=button:2
15=button:0
```

## Prueba de escritorio PAL con PS4 y Switch Pro

Con ambos mandos conectados, abrir una PowerShell nueva en la raíz.

```powershell
$env:PS3_VERBOSE = '0'
$env:BAKUGAN_IPC_SIM = 'ps4-switch'
$env:BAKUGAN_RUMBLE_TEST = '1'
$env:BAKUGAN_INPUT_TRACE = '1'
.\BakuganBrawlers.cmd
```

El host solo abre mandos PlayStation. El cliente solo abre Nintendo y envía
el primer mando por la pipe de J2. Cada puerto respeta sus propios iconos manuales o usa su familia física
en automático. Se desactiva el teclado de juego durante la sesión. Mantener el juego
en primer plano. Cuando los dos estén listos, la prueba de motores envía un
pulso de 450 ms a J1, espera 450 ms y envía otro de 450 ms a J2 por IPC.
Quitar la variable BAKUGAN_RUMBLE_TEST para omitir los pulsos al iniciar.

En Arena elegir dos humanos y usar + en el Switch Pro para incorporar J2.
Mover por separado ambos selectores. Comprobar iconos de PlayStation y
Nintendo en los turnos y en el duelo. La consola de J2 indica SDL=1 cuando
SDL acepta la orden de vibración. Desconectar Nintendo con una dirección
pulsada debe dejar J2 neutro sin mover J1. Reiniciar para repetir la sesión.
Con los dos mandos y el juego cerrado se puede verificar la asignación y
las capacidades sin activar motores mediante
` .\bakugan-recomp\build\PlayerPadProviderTest.exe --physical-pair `.

## Prueba de escritorio PAL con teclado

Desde una PowerShell nueva en la raíz del repositorio, con Bloq Num activo y
sin replay ni scripts de entrada, ejecutar

```powershell
$env:PS3_VERBOSE = '0'
$env:BAKUGAN_IPC_SIM = 'nintendo'
.\BakuganBrawlers.cmd
```

1. Mantener el juego en primer plano. J1 usa teclado y ratón. En Arena,
   elegir dos humanos e incorporar a J2 con + del teclado numérico.
   Para usar un mando SDL en J1, conectar antes del arranque y establecer
   `$env:BAKUGAN_IPC_HOST = 'pad'`. Los cambios no se guardan en player.ini.
2. En J2, usar 8/4/5/6 para arriba/izquierda/abajo/derecha y stick izquierdo.
   1/2/3/0 son cruz/círculo/cuadrado/triángulo en posiciones PS3.
   7/9 son L1/R1, dividir y multiplicar son L2/R2, el decimal es Select
   y restar simula agitación. Evitar asignar estas teclas también a J1.
3. Mover ambos selectores y conectar otro mando local. Debe ir a J3.
   Comprobar iconos en turno y duelo y observar «J2 rumble» al vibrar J2.
   Con una dirección mantenida, pulsar F10. La consola se cierra y J2 queda
   neutro, sin ceder su puesto. Cerrar el juego con Alt+F4. Repetir con
   `ps`, `xbox` o `generic` en lugar de `nintendo`. El genérico usa iconos Xbox.
4. Para volver al modo normal, cerrar esa PowerShell o quitar
   `Env:BAKUGAN_IPC_SIM` y `Env:BAKUGAN_IPC_HOST`. Esta prueba usa los datos
   normales del juego. Para probar específicamente los perfiles aislados,
   activar además el laboratorio Manual PAL en modo `ab` antes de arrancar.

## Transporte v1

El host fija la relación sesión/plaza/puerto y la generación antes de instalar
los callbacks. Cada instancia admite un único cliente y una plaza de invitado
(1 a 3, con J1 en 0). El laboratorio abre solo J2. Cada conexión nueva necesita
otra pipe y clave. La reserva persiste hasta cerrar la sala. La reasignación
dinámica y la negociación de reconexión quedan pendientes.

- Pipe de mensajes local, nombre aleatorio por sesión, primera instancia
  exclusiva, DACL protegida para el SID del usuario y PIPE_REJECT_REMOTE_CLIENTS.
  Se comprueban ambos PID. Solo se hereda el extremo de lectura de una pipe
  anónima para recibir sesión u64, generación u32, plaza y puerto u8, PID del
  host u32 y clave aleatoria de 32 bytes. La clave no va en argumentos,
  entorno, logs ni archivos.
- Enteros little-endian. Cabecera de 32 bytes con BKIP, versión u8, tipo u8,
  plaza u8, puerto u8, sesión u64, generación u32, secuencia u64 y longitud
  de carga u32. Una trama por mensaje, máximo 144 bytes. Secuencia consecutiva
  independiente por dirección desde 1. Un mensaje inválido termina la sesión.
- Challenge (1) lleva 32 bytes aleatorios. Proof (2) del cliente y Ready (3)
  del servidor son HMAC-SHA256 del Challenge completo sustituyendo el tipo
  por el de cada respuesta. La autenticación protege la apertura. Los mensajes
  siguientes viajan en la misma pipe privada.
- ControllerAttached (4) lleva familia 0 PS, 1 Xbox, 2 Nintendo o 3 genérico
  y máscara de capacidades (bit 0 sensores, bit 1 vibración), ambos u8.
  ControllerState (5) lleva botones PS3 u16, LX/LY/RX/RY/L2/R2 u8 y cuatro
  float32 finitos XYZG entre 0 y 1023 en unidades PS3. ControllerDetached (6)
  no tiene carga. Rumble (7) lleva dos u16, baja y alta frecuencia.
- El modo físico exige InputSettings (8) tras la llegada y rechaza
  ControllerState, que se conserva para la prueba de teclado de Fase B.
  Los 22 bytes de ajustes llevan seis u8 (perfil de protocolo 1, mapa 3,
  modo de movimiento, perfil Sixaxis, bits invertir X/Y y toggle R2, iconos
  0 automático o 1 a 4 según ButtonPromptStyle + 1). Siguen cuatro float32
  de sensibilidad, umbral de giro, curva y suavizado.
- Cada muestra se publica al completar MotionSample (10) y ActionState (9).
  MotionSample lleva 29 bytes con tiempo relativo creciente en ms u32,
  validez u8, aceleración XYZ en m/s² (±200) y giro XYZ en rad/s (±100).
  ActionState lleva 112 bytes con máscara u32 de acciones 0 a 16, los 25
  valores float32 entre 0 y 1 en orden de BindingMap y shake XY entre −1 y 1.
  Se valida la máscara contra el umbral 0,25 y se rechazan valores no finitos.
- Límite de 128 mensajes por ventana de 250 ms. El servidor conserva el
  último estado y acumula flancos de pulsación hasta el muestreo del worker.
  El proveedor guest lee una copia atómica acotada. SDL conserva sus puestos
  por ID de instancia durante la sala. Se descarta el estado remoto al perder
  foco o consumir entrada en los diálogos del host.
- Tras 300 ms sin entrada, al desconectar o al cerrar, el servidor neutraliza
  y trata de enviar cero. Si el canal ya está roto, el cliente debe detener
  los motores localmente. El servidor renueva el feedback cada 100 ms.
  Queda pendiente la prueba de vibración a través de Sunshine y Moonlight.

## Bases externas y punto de integración

Copias parciales en `C:\Users\Varelis\Proyects\bakugan-ipc-upstream`, rama
local `codex/bakugan-ipc`. Los árboles externos permanecen sin modificaciones.

| Proyecto | Revisión |
| --- | --- |
| LizardByte/Sunshine | `30662b32a06664afcef4a06b81cb0cbc7593e9d7` |
| moonlight-stream/moonlight-qt | `1217353479202acfb12f33d4021fa7beea32ac8a` |
| moonlight-common-c según el gitlink de Qt | `bf0fe07b3df9b1250c9627bbebe18c30c7b5118b` |

Contrato para el futuro adaptador de Sunshine en `src/input.cpp`

1. Al recibir PSS_CONTROLLER_ARRIVAL_PACKET (1442), asociar controllerNumber
   dentro de la sesión autorizada y emitir ControllerAttached antes de
   alloc_gamepad. Nunca asignar el puerto a partir de controllerNumber.
2. Combinar movimiento (1629) y PNV_MULTI_CONTROLLER_PACKET (1692) por
   sesión y generación. Emitir estado al cambiar y heartbeat periódico.
   Interceptar antes de la asignación implícita (1715) y gamepad_update.
   Evitar doble remapeo de botones y rechazar entradas ajenas al mando.
   Esta ruta debe omitir los dispositivos virtuales y la inyección al escritorio.
3. Al liberar el mando o reiniciar la sesión emitir ControllerDetached.
   Devolver Rumble al índice local correcto mediante la cola gamepad_feedback
   (2520), con cero al perder el enlace. Mantener ejecutables y licencias
   independientes. El adaptador y la captura audiovisual aún no están activos.

## Validación sin juego

```powershell
ninja -C bakugan-recomp/build BakuganRecomp PlayerInputTest PlayerPadProviderTest OnlineInputTest
.\bakugan-recomp\build\PlayerInputTest.exe
.\bakugan-recomp\build\PlayerPadProviderTest.exe
.\bakugan-recomp\build\OnlineInputTest.exe
```

OnlineInputTest incluye un proceso hijo en modo de prueba sin teclado.
Ese proceso acusa la recepción de los niveles 123 y 456 cambiando su reporte
de botones. PlayerPadProviderTest usa cellPad real con un cliente de prueba.
