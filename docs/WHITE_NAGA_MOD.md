# White Naga — mod local PAL

White Naga usa la especie 66, la ranura 38 de la tienda y el atributo Darkus
del mod Naga existente. Su esfera tiene malla, retrato y apertura mecánica
propios. El precio de la tienda es 500 BP y el G-Power inicial es 470.

## Jugar y cambiar de variante

Cierra el juego normalmente antes de cambiar de variante, y desde el
repositorio abre uno de estos accesos:

- White Naga: `mods/white-naga/Probar White Naga.cmd`.
- Silent Naga: `mods/silent-naga/Probar Silent Naga.cmd`.
- Juego base: `powershell -NoProfile -ExecutionPolicy Bypass -File tools/play_naga.ps1 -Variant vanilla`.

Los dos mods usan la misma especie jugable. Selecciona una variante al
arrancar, entra a la tienda y compra Naga (Darkus), o usa el Naga que ya
tengas en tu mazo. La selección se aplica durante esa ejecución. El
acceso inicia el port 1.5.2.9 existente con sus ajustes y partidas habituales.

La compatibilidad de Silent se genera a partir de `mods/naga-phase2`.
El D00 de PAL tiene 5.557 entradas, y los archivos experimentales 5557
y 5558 de esa carpeta están fuera de la tabla. El paquete compatible
usa las ocho entradas soportadas. Los archivos fuente de Silent se conservan.

## Regenerar los paquetes

Se necesitan el dump propio **BLES00758**, los archivos locales de
`mods/naga-phase2`, Python con Pillow y NumPy, y los archivos exportados
desde el modelo V5:

- `360-data/Whithe Naga References/work/white_naga_sphere_v5.blend`
- `360-data/Whithe Naga References/work/white_naga_export.json`
- `360-data/Whithe Naga References/work/white_naga_icon.png`

Desde la raíz:

```powershell
python tools/build_white_naga_assets.py
powershell -NoProfile -ExecutionPolicy Bypass -File tools/play_naga.ps1 -Variant white -CheckOnly
```

El generador comprueba los índices y nombres del D00, el tamaño de cada
entrada, la correspondencia entre contenedores combinados y separados,
y registra SHA-256 en ambos manifiestos. El paquete se genera localmente.
La geometría base sigue acreditada a NoShayminFeeding, *Infinity Dragonoid
V2 - Bakugan*, CC BY-NC 4.0. Los archivos del juego proceden del dump local.

## Modelo y animaciones

La revisión V5 conserva el original V4. Las bisagras de las patas se
desplazaron 1,05 mm hacia atrás y 0,35 mm hacia abajo. El talón y la punta
se redondearon y se rebajó la pared interior para alojar la parte alta de
las patas. La forma interior y la holgura son interpretaciones de las fotos.
La esfera cerrada mide 31,996 × 31,873 × 31,970 mm. La malla de juego tiene
12.658 triángulos antes del pase de contorno. Las patas quedan libres del
cuerpo en los fotogramas 30 y 40. Hay contactos durante el plegado que
requieren revisión visual en el motor.

La esfera exportada conserva los ocho grupos rígidos y la apertura PMT,
con el rig de colisión esférica de la plantilla. Las animaciones de
presentación y victoria son curvas propias para el esqueleto jugable
de Naga. Ocupan los slots 1 y 11 del contenedor `815.bin` y están también
en el contenedor combinado `811.bin`. Mantienen la ventana temporal y
el encuadre que el juego selecciona para esos eventos.

La forma de combate conserva el modelo de Naga del paquete base. Las
secuencias de presentación (111 muestras) y victoria (55 muestras) usan
el esqueleto de esa forma. Los vídeos `white_naga_intro_preview.mp4` y
`white_naga_victory_preview.mp4` en la carpeta `work` son estudios de
cámara de la esfera en Blender. El juego reproduce las curvas nativas.

## Comprobaciones

```powershell
python tools/test_white_naga_codec.py --model "360-data/Whithe Naga References/work/white_naga_export.json" --template mods/naga-phase2
python tools/test_white_naga_cinematics.py
python -m compileall -q tools
python tools/test_repository_contract.py
./bakugan-recomp/build/PlayerInputTest.exe
```

El fixture nativo `tools/tests/white_naga_overlay_test.cpp` debe compilarse
en el entorno Visual Studio x64 con clang-cl. Comprueba el D00 real y
el parche de la tienda en una copia en memoria de las tablas del ELF.

La revisión interactiva debe hacerse con el acceso del mod en el escritorio
físico. Comprueba el aviso de guardado con audio, todo el menú, la tienda y
modelos del mazo, la presentación de Naga, una batalla con la apertura,
los ataques y la victoria. Revisa que las sombras, las cartas, el HUD y
los efectos de otros Bakugan sigan apareciendo. Conserva el registro
`%LOCALAPPDATA%/BakuganRecomp/BakuganRecomp.out.log` con las líneas
`[naga]` para atribuir una prueba al paquete seleccionado.

Tras cerrar el juego y antes de volver a iniciarlo, este comando confirma
en el último registro la ruta del paquete y la activación de la tienda.
La comprobación visual de los dos eventos se hace durante la partida.

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools/play_naga.ps1 -Variant white -CheckLog
```
