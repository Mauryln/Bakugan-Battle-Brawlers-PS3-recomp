# Laboratorio LAN de Fase D

La validación de la Fase D se hará en **un PC con dos mandos**. La consola sustituye
temporalmente al menú de Fase E. El modelo admite J2 a J4 y la prueba utiliza
un invitado J2. No hay descubrimiento, WAN, UPnP ni cambios automáticos del firewall.

## Fase D · Prueba de aceptación en un PC

**Estado** — Modo de escritorio implementado. Falta la prueba física del usuario.
La comprobación automática no arranca el juego ni captura vídeo o audio.

Conectar el DualShock 4 y el Switch Pro. Desde la raíz del port en PowerShell

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\tools\lan\desktop.ps1
```

Usar `-CheckOnly` para comprobar los archivos locales, la compilación de shaders DirectX, la admisión TLS, la pipe,
la cola de vibración y los dos forks sin iniciar una partida. El script utiliza
el perfil de Fase C en `diagnostics/input-profile-j2/player.ini`, comprueba
los hashes de los dos perfiles al terminar la partida y abre el juego mediante
`BakuganBrawlers.cmd` en ventana. Solo hay una instancia del juego.

### Procedimiento físico

1. En la consola de J1 copiar la línea completa que empieza por `BKL1-`. Pegarla
   en la consola de J2 (entrada oculta), pulsar Intro, escribir `Invitado2` y
   pulsar Intro. No publicar la invitación ni fotografiarla.
2. Para probar rechazo, pulsar N en J1. Comprobar que no aparece J2 y que el
   código consumido ya no funciona. En la consola J2 usar R e Intro para
   reintentar con el código nuevo. Comparar ambas huellas y pulsar A en J1.
3. Mantener visibles el juego y Moonlight. Para ponerlos lado a lado, ajustar
   el juego con Win+Izquierda antes de aprobar y Moonlight con Win+Derecha
   cuando aparezca. Volver a una de esas ventanas tras utilizar una consola.
   J1 y J2 deben vibrar brevemente, en ese orden, al activar el mando remoto.
4. Confirmar que Moonlight muestra el juego en movimiento. Cuando haya sonido,
   buscar en la consola de J2 `Audio J2: Opus decodificado con senal`. El cliente
   detecta muestras no silenciosas tras decodificar y entrega silencio al
   dispositivo. Solo se oye el juego original, sin eco. El aviso verifica que
   llegó señal al decodificador, no mide fidelidad ni sincronización.
5. En Arena elegir dos humanos. Pulsar + en el Switch Pro cuando se solicite.
   Mover ambos cursores, comprobar iconos por plaza, intercambio Y/B, giro
   invertido y ZR conmutable para J2. Cambiar a otra aplicación y comprobar
   que se neutralizan ambos mandos y cesa la vibración.
6. En J1, S marca selección, P partida y R revancha. T interrumpe la sesión
   para probar la reconexión. Confirmar la misma huella con A dentro de 30 s.
   X cierra la sala. Salir del juego con Alt+F4 y comprobar el resultado
   SHA-256 en PowerShell. En J2 pulsar Intro para salir. Verificar después
   el arranque offline normal desde una consola nueva.

### Aislamiento del escritorio

El script habilita `BAKUGAN_LAN_DESKTOP=1` en los procesos de prueba y
`BAKUGAN_LAN_HOST=127.0.0.1` solo en J1. El modo local admite exclusivamente
127.0.0.1 y el puerto de admisión 49040. El modo LAN normal sigue rechazando
loopback. La prueba automática usa una opción independiente del proceso hijo.
El host filtra mandos PlayStation y el cliente Nintendo antes de abrirlos.
El host comprueba la ruta de Moonlight y conserva el proceso verificado durante
la sesión. El cliente recibe la ventana del juego por el canal autenticado.

Registrar la prueba como validada en un PC únicamente después de las
comprobaciones físicas. El firewall entre equipos, el rendimiento en redes
reales y la conectividad WAN quedan fuera del alcance.

### Si la sala se cierra al aprobar

En modo de escritorio se conserva un resumen de la última ejecución de cada
hijo después de borrar la caché temporal. Revisar la hora de modificación,
porque un fallo anterior a lanzar Moonlight puede dejar un resumen previo.

- J1 guarda `cache/online/last-host.log` bajo el directorio de datos del juego
  (por defecto `%LOCALAPPDATA%\BakuganRecomp`).
- J2 guarda `diagnostics/input-profile-j2/cache/online/last-guest.log`.
- Los resúmenes contienen códigos de salida y etiquetas de etapa fijas.
  El código 7 de Moonlight agrupa varios errores del adaptador. La etapa de
  entrada permite distinguir perfil, SDL3, detección, desconexión y envío.
  Cuando aparezca el aviso de espera, activar el Switch Pro antes de 20 s.
- La prueba `-CheckOnly` también ejecuta la CLI de Moonlight en modo lista
  y comprueba que encuentra Bakugan. No inicia la interfaz de streaming.

### Diagnóstico del encoder de Sunshine

La compilación Ninja copia los 25 HLSL y sus dependencias a
`Sunshine/cmake-build-bakugan/assets/shaders/directx`. Sunshine busca esa
carpeta junto al ejecutable, aunque trabaje desde la caché privada de sesión.
Si la inicialización DXGI falla, termina con código 20 antes de probar
encoders. El código 21 indica que no encontró un encoder funcional.
Los hitos de inicio, disponibilidad de Sunshine y activación del perfil
se registran con `[LAN]` en `%LOCALAPPDATA%\BakuganRecomp\BakuganRecomp.log`.
No compartir códigos de invitación ni certificados.

Para comprobar la regresión sin iniciar el juego, ejecutar desde la raíz

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\tools\lan\test-sunshine-shaders.ps1
```

La prueba requiere el fork y el port en el mismo volumen NTFS. Ejecuta un
enlace físico temporal al binario sin los shaders, verifica el código 20 y
repite la prueba desde la ruta normal. No mueve los recursos del fork.

## Referencia técnica del modo LAN convencional

Los siguientes comandos documentan la interfaz existente. Quedan fuera del
procedimiento de aceptación en un PC. No ejecutarlos para la prueba local.

Usar dos PowerShell nuevos, relojes sincronizados y la misma red privada.
J1 necesita el juego local, una ventana visible, captura WGC y audio por proceso
(se recomienda Windows 11). Usar Ethernet si es posible. Para J2 basta el cliente,
su mando y las dependencias indicadas abajo. El cliente usa su propio player.ini
en %LOCALAPPDATA%\BakuganRecomp o en RECOMPLAUNCHER_DATA si está definido.
Si falta el archivo, se usan valores predeterminados. No se transfieren INI ni saves.

### J1

```powershell
Set-Location C:\Users\Varelis\Proyects\ps3recomp-performance
$env:PS3_VERBOSE = '0'
$env:BAKUGAN_LAN_HOST = (Get-NetIPAddress -InterfaceAlias 'Ethernet' -AddressFamily IPv4 -AddressState Preferred | Select-Object -First 1).IPAddress
if (!$env:BAKUGAN_LAN_HOST) { throw 'Selecciona la interfaz de red privada' }
.\BakuganBrawlers.cmd
```

En este equipo Ethernet tenía 192.168.1.10 y Wi-Fi 192.168.1.18. Elegir una
sola interfaz. Evitar WSL y los adaptadores virtuales. Conectar el DualShock 4.
No combinar con BAKUGAN_IPC_SIM ni con el laboratorio Manual. Al aparecer la
ventana del juego, copiar la línea BKL1- completa de la consola de control
y compartirla en privado. Evitar capturas y registros de esa consola.

### J2

Desde la raíz del árbol de desarrollo en el segundo PC, con el Switch Pro conectado

```powershell
$env:PS3_VERBOSE = '0'
$env:BAKUGAN_FORK_ROOT = (Resolve-Path ..\bakugan-ipc-upstream).Path
.\bakugan-recomp\build\BakuganLan.exe
```

Pegar la invitación cuando lo pida el cliente (no se muestra al escribir),
pulsar Intro y escribir una etiqueta de 1 a 24 caracteres ASCII, por ejemplo
Invitado2. Se admiten letras, números, espacios interiores, guion y guion bajo.

1. Comparar por voz los 16 dígitos hexadecimales de la huella del invitado.
   J1 pulsa A para aprobar o N para rechazar en la consola de control. Al
   rechazar se necesita un código nuevo. No se introduce ningún PIN de cuatro cifras.
2. Esperar a que Moonlight muestre la ventana y a que la consola indique J2 activo.
   Mantener el juego en primer plano en J1 y Moonlight en J2. Confirmar imagen,
   audio y ausencia de otras ventanas y sonidos del escritorio. No minimizar el juego.
3. Entrar en Arena de batalla y elegir dos humanos. Usar Start o + en J2 cuando
   lo pida el selector. Probar cursores e iconos separados, movimiento y vibración.
   S marca selección, P partida y R vuelta a selección en la consola del host.
   Estas teclas solo actualizan la sala. Devolver el foco al juego después de usarlas.
4. X en la consola termina la sesión. Comprobar que J2 deja de responder.
   Para probar reconexión, interrumpir brevemente la red con ambos programas
   abiertos y aprobar de nuevo la misma huella dentro de la reserva de 30 s.
   Cerrar el juego con Alt+F4. Quitar la variable de la sesión con
   `Remove-Item Env:BAKUGAN_LAN_HOST` antes de volver al modo local.

Si el firewall bloquea la prueba, revisar las reglas entrantes en J1 solo para
la subred privada. Admisión TCP 49040, Sunshine TCP 49055, 49060 y 49081,
UDP 49069, 49070 y 49071. No publicar puertos en el router.

## Aislamiento y límites

- La invitación BKL1 codifica versión, hasta cuatro IPv4 privadas (la CLI
  emite una), puerto, huella SHA-256 del certificado del host, secreto de
  256 bits y caducidad de cinco minutos. Cinco intentos por código. Una
  solicitud válida consume el código y J1 dispone de hasta 60 s para decidir.
- TLS 1.3 comprueba la posesión de las claves. El cliente fija la identidad
  del host antes de enviar el secreto. La aprobación vincula certificado,
  solicitud, sesión y generación. El host provisiona solo ese certificado
  en el estado temporal de Sunshine. Moonlight recibe el certificado del
  host y usa HTTPS. Se omite el emparejamiento interactivo de GameStream.
- Los hijos privados usan `{data}/cache/online/<id>` con permisos restringidos,
  limpieza al salir y supervisión mediante un Job de Windows. El vídeo se toma
  del HWND del juego y el audio de su árbol de procesos. Los dos modos de cifrado
  de Sunshine valen 2. La única aplicación es Bakugan. No utilizar builds de
  stock. El fork omite bandeja, panel web, ViGEmBus e inyección global.
- El adaptador local SDL3 envía InputProfile v1 mediante el canal GameStream.
  Sunshine autentica la pipe con un ticket heredado por el hijo, ligado al PID.
  Solo se habilita J2 después de recibir el perfil. Al perder la conexión se
  revoca la sesión y se admite una nueva generación con la misma identidad
  y una credencial temporal. X cierra la sala y libera J2 para uso local.
- Sin BAKUGAN_LAN_HOST el juego no abre el listener ni arranca los forks.
  El invitado inicia expresamente BakuganLan.exe. El laboratorio no instala
  servicios ni modifica el estado de una instalación global de Sunshine.

## Árbol de desarrollo y compilación

El directorio hermano bakugan-ipc-upstream contiene las revisiones de
[ONLINE_INPUT_IPC.md](ONLINE_INPUT_IPC.md). BAKUGAN_FORK_ROOT permite
cambiar ese directorio en ejecución. No se incluyen binarios en el repositorio.
El cliente requiere las versiones de desarrollo compatibles de BakuganLan.exe,
BakuganInput.dll, SDL3.dll, libssl-3-x64.dll y libcrypto-3-x64.dll juntos.
Conservar las carpetas relativas del cliente en el árbol hermano

- moonbuild/app/release y moonbuild/AntiHooking/release
- moonlight-qt/libs/windows/lib/x64
- Qt/6.12.1/msvc2022_64 con bin, plugins y qml

Para reproducir los forks, desde el directorio hermano con Git, Node.js,
MSVC x64, uv y las herramientas de compilación del proyecto

```powershell
git clone https://github.com/LizardByte/Sunshine.git
git -C Sunshine checkout --detach 30662b32a06664afcef4a06b81cb0cbc7593e9d7
git -C Sunshine submodule update --init --depth 1 third-party/lizardbyte-common
git clone https://github.com/moonlight-stream/moonlight-qt.git
git -C moonlight-qt checkout --detach 1217353479202acfb12f33d4021fa7beea32ac8a
git -C moonlight-qt submodule update --init --recursive --depth 1
powershell -NoProfile -ExecutionPolicy Bypass -File ..\ps3recomp-performance\tools\lan\apply-forks.ps1
curl.exe -fsSL https://github.com/moonlight-stream/moonlight-qt-deps/releases/download/v25/windows-x64.zip -o win.zip
New-Item -ItemType Directory -Force moonlight-qt\libs\windows,moonbuild
tar.exe -xf win.zip -C moonlight-qt/libs/windows
uv venv --python 3.12 .venv
uv pip install "git+https://github.com/miurahr/aqtinstall.git@073e34d7c2ab4ae6961ed7cca690b3abd5ba5a7e"
.\.venv\Scripts\aqt.exe install-qt windows desktop 6.12.1 win64_msvc2022_64 -O Qt --archives qtbase qtdeclarative qtsvg qttranslations qttools
$env:Path="$(Get-Location)\Qt\6.12.1\msvc2022_64\bin;$env:Path"
Push-Location moonbuild
cmd.exe /d /c 'call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" && qmake ../moonlight-qt/moonlight-qt.pro && nmake /NOLOGO release'
Pop-Location
```

Para Sunshine se utilizó MSYS2 UCRT64 portátil en msys64. Desde el mismo
directorio hermano, con la instalación de MSYS2 inicializada

```powershell
.\msys64\msys2_shell.cmd -defterm -here -no-start -ucrt64 -c "pacman -Sy --needed --noconfirm git mingw-w64-ucrt-x86_64-{boost,cmake,cppwinrt,curl-winssl,gcc,miniupnpc,nlohmann-json,onevpl,openssl,opus,MinHook,ninja,qt6-base}"
.\msys64\msys2_shell.cmd -defterm -here -no-start -ucrt64 -c "cd Sunshine && export PATH='/c/Program Files/nodejs':/ucrt64/bin:/usr/bin && cmake -S . -B cmake-build-bakugan -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTS=OFF -DBUILD_DOCS=OFF -DSUNSHINE_ENABLE_TRAY=OFF -DSUNSHINE_USE_STATIC_QT=OFF -DSUNSHINE_ASSETS_DIR=assets -DCMAKE_CXX_FLAGS_RELEASE='-O2 -DNDEBUG' && ninja -C cmake-build-bakugan -j 6 sunshine"
```

En la raíz del port, usar el build Release clang-cl ya configurado. El SDK
BAKUGAN_LAN_SDK apunta por defecto a moonlight-qt/libs/windows del árbol
hermano. Sin el SDK solo se compilan el modelo y las pruebas sin transporte.
Con el SDK disponible, regenerar la configuración CMake y comprobar

```powershell
$env:PS3_VERBOSE = '0'
powershell -NoProfile -ExecutionPolicy Bypass -File tools\lan\apply-forks.ps1 -CheckOnly
cmake -S bakugan-recomp -B bakugan-recomp/build
ninja -C bakugan-recomp/build BakuganRecomp BakuganLan OnlineLobbyTest
.\bakugan-recomp\build\OnlineLobbyTest.exe --fork-check
```

La prueba de loopback inicia los dos forks en modo de verificación sin juego.
Prueba invitación local, admisión TLS, HTTPS, PairStatus, la lista de apps y una muestra sintética en input.cpp
hasta la pipe y la cola de vibración. No valida el canal RTSP, la captura
audiovisual en vivo, el mando físico ni la partida entre dos equipos.
