# Bakugan Battle Brawlers Recomp 1.5.2.5

## Corrección de controles

- **Usar teclado y ratón como control** habilita ambas entradas en el juego y en
  el selector de partidas. Con la casilla desmarcada se usan mandos físicos,
  incluso después de desconectar y reconectar un mando. F11, F12 y Alt+F4
  siguen disponibles para la ventana y el diagnóstico.

## Pantalla y resolución de salida

- **Pantalla completa** usa una ventana sin bordes del tamaño del monitor. La
  imagen 16:9 se centra con bandas cuando el formato del monitor lo requiere.
  El estirado por HDMI se reportó con la ruta anterior de DXGI exclusivo. Puedes
  recuperar esa ruta para diagnóstico con `PS3_EXCLUSIVE=1` y el modo **Pantalla
  completa**.
- **Resolución interna** permite elegir 720p (original), 1080p, 1440p y 2160p.
  **1080p es el valor predeterminado**. Los modos de pantalla completa ocupan
  el monitor y encajan la imagen en 16:9. F12 muestra la resolución interna
  y el tamaño real de presentación. [Reporte #15](https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-recomp/issues/15)
- La presentación conserva SMAA y usa el fotograma generado a la resolución
  elegida. FSR 1.0 y su ajuste de nitidez se retiraron. FSR 3.1 Frame Generation
  está disponible a 720p en combates compatibles.

## Validación en el escritorio físico

Abre `BakuganBrawlers.cmd` o `bakugan-recomp/build/BakuganLauncher.exe` para las
pruebas interactivas. Conecta la TV como monitor principal y conserva una captura
del escritorio completo de cada modo. F12 muestra `render interno → presentación`
y el modo de presentación efectivo.

| Caso | Comprueba |
| --- | --- |
| TV por HDMI o pantalla 21:9 | Pantalla completa y Sin bordes ocupan el mismo monitor y centran la imagen en 16:9. |
| Pantalla 16:9 | Pantalla completa y Sin bordes llenan el monitor. Prueba F11 y Alt+Tab. |
| Resoluciones internas | Recorre 720p, 1080p, 1440p y 2160p en modo ventana y pantalla completa. Compara las dos dimensiones de F12. |
| Entrada | Con el ajuste desactivado, prueba teclas, clics, rueda y movimiento del ratón en el título, selector de partidas y combate, con y sin mando. Reactiva el ajuste y repite con teclado y ratón como J1. |
| Fidelidad | Comprueba el aviso de guardado con audio, el menú completo, la primera cinemática con imagen y audio, el HUD, las cartas, las sombras y los efectos en combate. Comprueba también SMAA y Frame Generation a 720p. |

Para capturar logs desde PowerShell en el escritorio físico, ejecuta cada comando
por separado y cierra el juego normalmente entre casos. El script establece
`PS3_VERBOSE=0` al redirigir logs a `diagnostics/run-*/stderr.log`.

```powershell
.\tools\run.ps1 -WindowMode Fullscreen -Resolution 2160
.\tools\run.ps1 -WindowMode Borderless -Resolution 2160
$env:PS3_EXCLUSIVE = '1'
.\tools\run.ps1 -WindowMode Fullscreen -Resolution 2160
Remove-Item Env:PS3_EXCLUSIVE
Select-String -Path diagnostics\run-*\stderr.log -Pattern '\[WINDOW\]|\[OUTPUT\]|\[SCALE\]'
```

En la ruta exclusiva compara el modo activo, el cliente, el backbuffer y el
rectángulo de contenido. Si el monitor recibe el mismo tamaño pero la TV sigue
estirando, anota los ajustes de zoom, overscan o PBP y repite en modo PC o Just Scan.

## Superficies y HUD

D3D12 escala los destinos de color y profundidad que forman la imagen, incluidos
la escena, sus pases de posprocesado, las sombras, los reflejos y la composición
del HUD. El juego conserva sus coordenadas de 720p. Los búferes de datos en
coma flotante, las superficies diminutas de consulta y las que exceden el límite
del tamaño de las superficies conservan sus dimensiones guest.

Los sprites del HUD con muestreo lineal que se amplían conservan el detalle de
sus bordes mediante un filtro que ajusta los pesos dentro de la misma huella
de muestreo. Las texturas, los vídeos y el arte del HUD conservan el detalle
disponible en sus fuentes.

El pack local de **Texturas HD** amplía a 2× los retratos de personajes del HUD
de combate. El atlas de 2048×2048 conserva las posiciones de los sprites y usa
la transparencia original ampliada por separado. El recurso puede generarse
desde un volcado propio siguiendo la guía del [pack HD](HD_PACK.md).

Compara la misma arena y cámara a las cuatro resoluciones con `RSX_CAP` y
`VPCHK=1`. Usa `PERF=1` después de comprobar el aviso de guardado, el menú, la
cinemática, las sombras, los efectos y el HUD. El replay de referencia está en
[Defectos e instalador](DEFECTOS_Y_INSTALADOR.md).

En la prueba del 5 de diciembre de 2026, el usuario confirmó que la escena de
combate en su TV 4K se veía comparable a la referencia de RPCS3. El log mostró
la escena a 3360×1752 y el render y la presentación a 3840×2160. En la captura
de apuntado, F12 mostró 30 FPS nativos y presentados, con FSR 1.0 desactivado.
El retrato y algunos elementos del HUD se ven más suaves que la geometría. Esa
captura documenta el momento de apuntado. Queda pendiente medir una partida
completa y revisar el HUD en otras arenas.

## English summary

- Turning off **Use keyboard and mouse as a controller** leaves gameplay and the
  save picker on physical controllers. F11, F12 and Alt+F4 remain available.
- **Internal resolution** offers 720p, 1080p, 1440p, and 2160p. It defaults to
  1080p. Fullscreen and Borderless fit the rendered image to the monitor.
  F12 shows internal and presentation sizes. Frame generation is available at
  720p. Use `PS3_EXCLUSIVE=1` to diagnose the old DXGI path.
