# Bakugan Battle Brawlers Recomp 1.5.2.7

## Audio en las cinemáticas

- **Las paradas del host ya no desincronizan el sonido.** Mientras el hilo de
  presentación compila shaders o pipelines, inicializa el contexto de FSR 3.1,
  activa o desactiva Frame Generation o redimensiona la swap chain, el runtime
  retiene el consumo de audio del guest (`cellAudioHostStallBegin` /
  `cellAudioHostStallEnd`) y lo reanuda en el mismo bloque. Antes, una parada de
  30–120 ms dejaba la cinemática 3D con imagen y voz desfasadas.
- El bloqueo es reentrante, se limita a 10 s para no congelar el audio si el
  host falla y no afecta a la reproducción normal.
- Prueba: primera cinemática con imagen **y** audio, con Frame Generation
  desactivado y activado, y al cambiar de resolución interna después.

## Sombras

- **Sesgo de profundidad limitado en los pases de sombra.** Los triángulos a
  contraluz (pelo, cuello, golas) ya no atraviesan el suelo ni abren huecos
  brillantes dentro de la sombra del personaje. El límite se escala con el ancho
  del shadow map, así que 720p, 1080p y 4K siguen sin acné.
- **Muestreo correcto de profundidad y sombras.** El color y la profundidad en
  crudo usan filtro punto, anisotropía 1 y LOD bias 0, porque el juego aplica su
  propio PCF 2×2 tras comparar profundidad por texel. El filtrado lineal
  promediaba profundidades antes de compararlas.
- **Pases sin color.** Un pase de profundidad declara cero RTV en la PSO en vez
  de un RGBA8 fantasma, lo que elimina el halo que aparecía con la resolución
  interna alta.
- Prueba: arena Pyrus y Ventus a 720p, 1080p y 2160p, con personajes de pelo
  largo y sombras proyectadas sobre el suelo.

## Bakugan de todos los atributos

- **Las 38 ranuras de la tienda aceptan los seis atributos.** Dragonoid,
  Hydranoid, Tigrerra, Preyas y el resto de especies jugables se pueden comprar,
  subir de nivel y evolucionar en Fi/Agua/Tierra/Luz/Oscuridad/Viento.
- **Preyas, Angelo y Diablo** siguen vendiéndose solo en Aquos, pero conservan
  sus atributos nativos de combate (Preyas rueda Agua/Tierra/Oscuridad, Angelo
  Agua/Luz y Diablo Agua/Fuego).
- **Retratos sin huecos ni picos.** El bridge de `D00.ARC` reescribe los
  retratos por atributo a nivel de archivo antes de que el juego los cargue, de
  modo que la caché de texturas del guest no comparte la misma imagen entre
  variantes.
- **Geometría completa.** La tabla de modelos redirige las especies 70..82 a las
  filas de los compañeros para que Dragonoid, Delta Dragonoid, Hydranoid y
  Dual Hydranoid conserven cuernos y accesorios al cambiar de atributo.

## Minijuegos

- **Attribute Roulette de Preyas.** El cargador de seis retratos solo precargaba
  los slots extra cuando Preyas empezaba en Aquos; con otro atributo, o al girar
  la ruleta, el slot quedaba vacío (carta en blanco y pico en pantalla). Ahora se
  encolan los seis slots al completar el primer pack y la ruleta recibe siempre
  tres atributos distintos, con el actual a la izquierda.
- **Sacudida sin giroscopio.** Un mando sin sensores de movimiento agita con la
  lectura cruda del stick derecho (sin zona muerta ni curva). Esa lectura solo
  alimenta el minijuego: el stick que ve el juego sigue usando la zona muerta
  configurada.
- Prueba: Shake Battle y Power Battle con mando, con teclado y ratón, y con
  Preyas empezando en cada atributo.

## Texturas HD

- **Presupuesto del pack `.hdp`.** El empaquetado respeta el límite por modelo,
  mejora el empaquetado de niveles de detalle y registra tamaño y SHA-256 de cada
  `.hdp` en el manifiesto del release.
- **Prompts localizados.** Los atlas de botones (PlayStation, Xbox, Nintendo y
  teclado/ratón) se generan desde `tools/build_button_prompts.py` y el pack HD
  localiza los textos de la interfaz.
- Prueba: tienda, HUD de combate, cartas de habilidad y selector de partidas con
  el pack activado y desactivado.

## Launcher

- **Aviso de actualización.** `BakuganLauncher.exe` consulta la última release
  del repositorio al abrirse, compara la versión con la del ejecutable y, si hay
  una más nueva, muestra el aviso y un botón para abrir la página de descarga.
  La consulta no bloquea la interfaz, tiene un tiempo máximo de 3 s y se omite
  cuando el launcher lo gestiona RecompLauncher.
- Prueba: el aviso solo aparece cuando la release publicada es más nueva que el
  ejecutable; hasta publicar `v1.5.2.7` la consulta no muestra nada.

## Validación antes de publicar

| Caso | Comprueba |
| --- | --- |
| Aviso de guardado | Audio presente y sin cortes. |
| Menú completo y primera cinemática | Imagen y audio sincronizados, sin silencios de 5–32 ms. |
| HUD, cartas y efectos | Sin halo, sin sombras agujereadas y sin parpadeo. |
| Batalla con atributos nuevos | Compra y combate con un Bakugan de atributo distinto al original. |
| Preyas | Atributo Roulette con Preyas empezando en Agua, Fuego y Oscuridad. |
| Minijuegos | Shake, Power y Shooting con mando y con teclado y ratón. |
| Texturas HD | Tienda, HUD y retratos con el pack activado y desactivado. |

## English summary

- **Cutscene audio stays in sync.** The runtime holds guest audio consumption
  while the host blocks on shader/PSO compilation, FSR 3.1 context setup, frame
  generation toggles or swap-chain resizes, then resumes it on the same block.
- **Shadow fixes.** Depth-only passes clamp the depth bias with the shadow map
  width so back-lit triangles stop punching holes in character shadows. Raw
  depth and shadow textures use point sampling and zero LOD bias because the
  game performs its own 2x2 PCF. Depth-only PSOs no longer declare a phantom
  colour target.
- **Every attribute for every Bakugan.** All 38 shop slots accept the six
  attributes while Preyas, Angelo and Diablo stay Aquos-only in the shop with
  their native battle attributes. The `D00.ARC` bridge rewrites attribute
  portraits at file level and the model table keeps complete geometry.
- **Minigame fixes.** Preyas's six portrait slots are always preloaded and the
  Attribute Roulette receives three distinct attributes. Pads without a gyro
  shake with the raw right stick without disturbing the mapped stick.
- **HD textures and prompts.** The `.hdp` pack respects the per-model budget and
  publishes size and SHA-256; the prompt atlases are generated locally.
- **Launcher update notice.** The launcher checks the latest GitHub release,
  compares it with its own version and offers the download page. RecompLauncher
  mode skips the check.
