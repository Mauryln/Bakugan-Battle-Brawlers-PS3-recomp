# Female MC · Fases 1–5 (BLES00758)

Mod de **Protagonista Femenina** integrado para la pestaña **Mods** de
`BakuganLauncher.exe` v1.5.3. El paquete no sobrescribe `D00.ARC`, `D00.BIN`,
`PLAYER.BIN` ni ningún archivo original: el runtime monta un overlay en memoria
y desactivar el mod devuelve inmediatamente al protagonista original.

## Resumen de las cinco fases

| Fase | Resultado |
| --- | --- |
| 1 | Inventario D00/EBOOT del modelo editable 17, 241 recursos `player/edit/`, 24 selectores, tablas `0x5FE5E0`/`0x5FE668`, bloque de apariencia `PLAYER.BIN+0x31BC` (48 bytes) y conflicto de rigs. |
| 2 | Seis donantes adaptadas al rig MC de 82 huesos `Bip01*`: Runo, Julie, Chan Lee, Jewls, Jenny y Alice; 306 candidatos de slot en total (55 Runo, 55 Julie, 49 en las otras cuatro) con materiales PMA/PTE originales. |
| 3 | 7 bancos `gv_hero.pas` procesados (28 clips) con PSOLA, hasta `+2.8` semitonos, formantes `×1.06`, techo `-1 dBFS`, duración exacta y cabeceras/offsets originales. |
| 4 | 36 animaciones adaptadas (20 postura, 9 ajuste sutil, 7 lanzamiento con cuerpo intacto), ojos/boca completos, 8 peinados con las 6 variantes sin/con gorra y auditoría de accesorios. |
| 5 | Overlay D00 unificado (modelos + animaciones + voces), entrada en catálogo Mods/RecompStore, configuración de activación/desactivación, paquete con checksums y pruebas de instalación/desinstalación limpia. |

## Parámetros de voz

La conversión usa Praat PSOLA. El desplazamiento máximo de `--pitch-semitones 2.8` se reduce según la F0 mediana de cada clip hasta +1,34 semitonos a partir de 350 Hz. El ajuste independiente de formantes es `--formant-ratio 1.06`. El techo de pico tras decodificar es −1 dBFS. Se procesan cuatro frases de batalla por idioma. Las pistas VCM*.PAST permanecen intactas. El montaje del overlay por sí solo no demuestra la reproducción de cada frase.

Para regenerar desde la raíz en PowerShell con Python 3.12

```powershell
py -3.12 -m pip install --target analysis/female_mc/praat --only-binary=:all: praat-parselmouth==0.4.7 numpy
$env:PYTHONPATH='analysis/female_mc/praat'
py -3.12 tools/build_female_mc_voices.py
Remove-Item Env:PYTHONPATH
```

Los WAV `*_after.wav` de `analysis/female_mc/voices/` se decodifican del ADPCM reconstruido.

- Códec: PS-ADPCM/SNDP mono; inglés 44100 Hz y los otros seis idiomas 32000 Hz.
- Bancos: `mods/female-mc/work/voices/<idioma>/gv_hero.pas` y copias en el
  paquete `voices/<idioma>/gv_hero.pas`; cada idioma conserva su propio índice
  D00 (`2131, 2149, 2167, 2185, 2203, 2221, 2239`).

## Estado por personaje, pieza y atributo

| Perfil | Slots | Estado |
| --- | ---: | --- |
| Runo (perfil activo del paquete) | 55 | Válido; pelo, faldas y lanzamiento revisados offline. |
| Julie | 55 | Válido; hombros, tirantes y coletas en revisión visual. |
| Chan Lee | 49 | Válido; lanzamiento con deformación de hombros/brazos a revisar en juego. |
| Jewls | 49 | Válido; faldón reducido a dos huesos MC. |
| Jenny | 49 | Válido; faldón, twists y dedos revisados offline. |
| Alice | 49 | Válido; dedos reducidos y vestido largo a revisar en lanzamiento. |

- **Ojos:** 4 formas (`2582–2585`) y 4 bancos de iris (`2578–2581`) con atlas
  de la donante y paletas MC.
- **Boca:** `2591–2592` con los 5 tonos de piel y `toontex2`.
- **Pelo:** 8 estilos (0–5 donantes, 6 Runo, 7 Julie), 6 variantes por estilo
  (`off` + `c00..c04` con 40 variantes ajustadas a la gorra).
- **Accesorios:** props fijos de la donante (`item`, `shooter`, `porch`,
  `buckle`) auditados y conservados solo en el modelo completo de
  previsualización; no se fuerzan en las ranuras MC de gafas, gorra, guantes y
  móvil para no mezclar bindings/atlas incompatibles.
- **Color por atributo inicial:** los atributos Pyrus, Aquos, Ventus,
  Subterra, Haos y Darkus siguen usando los mismos selectores 14/15/17/18 y
  bindings del modelo 17. Los bancos femeninos replican exactamente el orden de
  opciones MC `0..5` y sus PMA/PTE son byte a byte los originales; el mod no
  cambia `0x5FE5E0`, `0x5FE668` ni `PLAYER.BIN+0x31BC`.
- **Animaciones:** 34 movimientos de combate, `MENU_20_EDIT.bin`,
  `20_Edit_1.bin` y 26 PEN de cámara revisados. `edit_04_A/E` conservan la
  posición de manos/dedos del MC; `edit_13/14/17/19` usan ajuste sutil; el resto
  recibe postura combinada Runo/Julie y movimiento secundario de pelo/faldas.

## Paquete y rutas exactas

```text
C:\Users\Varelis\Proyects\ps3recomp-performance\mods\female-mc\package\female_mc\
  mod.json
  manifest.json
  checksums.sha256
  README.txt
  d00\<id>.bin              # 226 slots fusionados + 36 animaciones + 8 atlas edit2 = 270 reemplazos activos
  voices\<idioma>\gv_hero.pas  # 7 bancos de voz
  profiles\<actor>\slots\...   # 306 candidatos de los 6 perfiles
  profiles\<actor>\colors\manifest.json

C:\Users\Varelis\Proyects\ps3recomp-performance\dist\mods\bakugan-female-mc-1.0.zip
C:\Users\Varelis\Proyects\ps3recomp-performance\dist\mods\bakugan-female-mc-1.0.zip.sha256
C:\Users\Varelis\Proyects\ps3recomp-performance\bakugan-recomp\build\bundled_mods\female_mc\
```

El paquete activo monta **277 entradas D00** (270 reemplazos + 7 voces) en
**12 blobs virtuales**; el runtime amplió su capacidad para convivir con White
Naga y Alice/Hal-G. La copia en `build/bundled_mods/female_mc` es la que usa el
launcher de desarrollo para mostrar el mod ya instalado; en una release se
genera con `python tools/package_female_mc.py --payload <payload>` (también
integrado en `installer/build.ps1`).

Reproducción completa:

```powershell
python tools/build_female_mc_assets.py
python tools/female_mc_colors.py
python tools/build_female_mc_slots.py
python tools/build_female_mc_animations.py
python tools/build_female_mc_voices.py
python tools/package_female_mc.py --stage bakugan-recomp/build/bundled_mods/female_mc
python tools/test_female_mc_assets.py
python tools/test_female_mc_animations.py
python tools/test_female_mc_phase4.py
python tools/test_female_mc_voices.py
python tools/test_female_mc_phase5.py
python tools/test_female_mc_render.py
python tools/test_player_boot.py
python -m compileall -q tools
python tools/test_repository_contract.py
```

## Validación ejecutada

- `python -m compileall -q tools` → PASS.
- `python tools/test_female_mc_voices.py` → PASS (28 clips, 7 bancos, 56 WAV).
- `python tools/test_female_mc_assets.py` → PASS (6 perfiles, 306 slots).
- `python tools/test_female_mc_animations.py` → PASS (36 animaciones, manos de
  lanzamiento preservadas).
- `python tools/test_female_mc_phase4.py` → PASS (ojos, boca, pelo/gorra y
  orden de los 6 colores).
- `python tools/test_female_mc_phase5.py` → PASS (checksums, ZIP, 277 entradas
  del overlay, activación/desactivación por `player.ini`, `PLAYER.BIN` intacto
  e instalación/desinstalación limpia en perfil temporal).
- `python tools/test_repository_contract.py` → PASS.
- `python tools/test_player_boot.py` → PASS.
- `ModCatalogTest.exe` → PASS; `FemaleMcOverlayTest.exe` → PASS (277 entradas en
  12 blobs, lectura exacta y `D00.BIN` intacto).

## Auditoría del ZIP PAL y correcciones

El registro local de las 19:01 indica que el juego montó la carpeta
`bakugan-recomp/build/bundled_mods/female_mc` con 269 entradas y 11 bloques.
El ZIP anterior (`68657d39…`, copia local `analysis/female_mc/before-68657.zip`)
coincidía en sus 593 archivos con la carpeta montada y el paquete. La prueba
nativa recuperó las 269 entradas byte a byte. El límite de 48 corresponde a
bloques de 4 MiB. Se revisaron las 5557 rutas de D00.BIN sin hallar otras
entradas directas face.gtf, body.bin, top_*, bottom_* ni shoes_* fuera del
rango del editor. face.gtf es un miembro de PAR. Los ocho edit2.dat idénticos
de D00[2401..2408] sí contienen el atlas del carrusel de ropa.

- **Cara.** La base anterior eliminaba 202 triángulos de piel y 251 de
  contorno de Runo. Al omitir la pieza externa en el rasterizador aparece
  exactamente la U. El material 0 de 2586 usa skin_color y el 1 es contorno.
  Las UV de superficie de 2586 abarcan U 0,317–0,370 y V 0,622–0,689.
  face.gtf es BC3 (0x88) y la boca BC2 (0x87), ambos con alfa 255 y remap
  0xAAE4. La piel BC1 también es opaca. El atlas de párpados tiene transparencia
  intencionada. El cambio anterior de textura dejaba el hueco en la base.
  Ahora 2577 conserva el centro del rostro con un retranqueo interior de 0,18
  y borde fijo. Se mantienen las cinco variantes y se corrige el signo de
  las normales de contorno 0x183. Sin una captura de draws no se distingue
  entre ausencia del draw, problema de binding o profundidad del adjunto.
- **Piel.** Los 1080 vértices añadidos al PME 0x187 anterior tenían W cero,
  frente a W uno en el original. El test anterior contaba triángulos y la
  prueba de poses reconstruía W como uno. Las traslaciones se perdían al usar
  el dato real. Los tubos compartían material, nodo y caja con la piel visible,
  con winding horario. No había una bandera independiente por tubo.
  En la revisión posterior se sustituyeron los puentes de hombro, guantes
  y medias por brazos del MC con sus manos y pesos de torsión, torso y piernas
  modelados por secciones. Se mantiene la altura del rig para proteger el
  lanzamiento. La cintura y las pantorrillas tienen más volumen.
- **Confección.** Los cortes entre tela y ribete interpolan posición, UV y
  pesos de las aristas. Antes se escogía el acento según el color de un téxel
  por triángulo. Las mangas 03 y 05 se ajustan a la superficie del brazo y
  el cálculo de separación usa la pose inicial de 3338. Para reproducirla,
  genera el movimiento antes de ejecutar `tools/build_female_mc_slots.py`.
  Se recuperaron las seis prendas inferiores y los zapatos de las donantes.
  Las piezas de vestido se separan a la altura de la cintura. El ajuste de las
  cañas conserva el contorno de los tacones y las suelas originales.
- **Cuello.** La soldadura de 24 puntos comparte posición, normal y pesos
  iguales de cuello y cabeza. Se suavizan las filas vecinas y se reconstruye
  el contorno a partir de los triángulos finales.
- **Ojos y labios.** El selector 4 indexa 2578–2581 y 2582–2585. Los cuatro
  pares repetían el mismo contenido. Ahora cada forma transforma las celdas
  de expresión con su alfa y sus mipmaps. El selector 5 mantiene seis iris.
  2577 y 2591 conservan la boca natural. Solo 2592 lleva carmín rojo. Se mantiene BC2.
- **Calzado.** La plantilla 2764 agrupa superficies y luego contornos.
  2765–2769 los intercalan por pie. El lado se obtiene de la posición de la
  plantilla para evitar dos superficies izquierdas y dos contornos derechos.
- **Editor.** Los 18 iconos se renderizan con las prendas convertidas en rojo
  y se actualizan los mipmaps BC3. Son miniaturas estáticas. La prueba
  compara píxeles de seis colores por prenda y estilo conservando los índices
  PMA/PTE. Las columnas de palette.png son índices 0–5 con base y acento al
  mismo valor. La selección inicial por atributo requiere prueba interactiva.

El ZIP regenerado tiene SHA-256
`3c28b5d74fcf8f557ccafc536467ea5409ea4ecaff8cbebab4b5e914a0939741`.
El test de render lee solo el ZIP. En `analysis/female_mc/final/` quedan
face.png (con y sin adjunto), body.png, mixed.png, styles.png, icons.png,
palette.png, los PNG de los atlas y channels.json. Se usa pose PMT 3338,
paletas PME, profundidad, culling, UV y recorte alfa con sombreado aproximado.
La cara se muestra en reposo. No se simulan todas las expresiones, los
accesorios, la iluminación RSX ni los estados de mezcla de D3D12. Las vistas editor.png y rear.png comparan
los seis conjuntos con colores base 0 y secundario 1. Queda verificar el
ajuste en movimiento, sobre todo las sisas, las faldas y los accesorios.
Los nombres de prendas en los textos siguen siendo los originales.

## Cómo instalarlo y probarlo en escritorio

1. Abre `bakugan-recomp\build\BakuganLauncher.exe` (o el launcher instalado).
2. Entra en la pestaña **Mods** y selecciona **Protagonista femenina /
   Female Protagonist** (kind `female_mc`, v1.0). Si no aparece instalado,
   ejecuta `python tools/package_female_mc.py --stage bakugan-recomp/build/bundled_mods/female_mc`
   y reabre el launcher; en una release el paquete viaja en `bundled_mods/`.
3. Marca **Activar este mod**, pulsa **Guardar** (o **Jugar**). El launcher
   escribe `[Mods] FemaleMC=1` en
   `%LOCALAPPDATA%\BakuganRecomp\player.ini` y exporta
   `PS3_MOD_FEMALE_MC=1` y `PS3_MOD_FEMALE_MC_DIR`.
4. Cierra el juego si estaba abierto y ejecuta **`BakuganBrawlers.cmd`** desde
   la raíz del repositorio para iniciar en tu escritorio.
5. Comprobaciones concretas:
   1. **Editor de personaje:** cambia peinado, color de pelo, ojos, boca,
      gorra, ropa superior/inferior y zapatos; las 24 opciones deben verse como
      la protagonista femenina y no mezclar piezas MC.
   2. **Color por atributo inicial:** empieza una historia nueva con cada uno de
      los seis atributos y confirma que la ropa cambia igual que con el MC
      original (mismos 6 órdenes de paleta); el guardado `PLAYER.BIN` debe
      seguir cargando sin avisos.
   3. **Voces en batalla:** entra en combate y comprueba las frases propias del
      protagonista en el idioma activo (`gv_hero.pas`). Para afinar la voz:
      ```powershell
      $env:PYTHONPATH='analysis/female_mc/praat'
      py -3.12 tools/build_female_mc_voices.py --pitch-semitones 2.8 --formant-ratio 1.06
      Remove-Item Env:PYTHONPATH
      python tools/package_female_mc.py --stage bakugan-recomp/build/bundled_mods/female_mc
      ```
      Vuelve a activar/reiniciar y escucha las muestras
      `analysis/female_mc/voices/*_after.wav`. Si cambias parámetros, actualiza
      el `sha256`/`size_mb` de la entrada `female_mc` en
      `tools/mods_catalog.json` y `bakugan-recomp/mod_catalog.h` antes de
      ejecutar `test_female_mc_phase5.py` y `ModCatalogTest.exe`.
   4. **Animaciones y colisiones:** prueba lanzamiento del Bakugan (la mano y
      los dedos deben conservar la posición del MC), victoria/derrota, idle y
      gestos de menú; revisa coletas, faldas y pelo con cada gorra en combate.
      Las colisiones finales de malla requieren esta comprobación visual en el
      juego.
6. Para volver al protagonista original: desmarca **Activar este mod** y pulsa
   **Guardar**; opcionalmente pulsa **Quitar** para eliminar la copia instalada
   de `female_mc`. Los archivos originales y `PLAYER.BIN` no se modifican.

## Límites conocidos

- El paquete está marcado `pal_only` para `BLES00758`; la verificación con
  `BLUS30356` y sus índices D00 queda pendiente.
- La validación visual/audio en el motor gráfico y de audio real queda en manos
  de la prueba interactiva en escritorio; las pruebas de esta fase son
  offline/estructurales y de arranque con ELF ausente.

## Coletas y separación de manos

`python tools/test_female_mc_polish.py` lee el ZIP y compara triángulos de manos y dedos con los seis tops y las seis prendas inferiores. También comprueba el contacto entre las coletas y el pelo de la cabeza. Muestrea 21 instantes por cada uno de los 18 clips de 3338, 958 y 3388. La prueba cubre reposo y menús. Quedan fuera los instantes intermedios y el combate. Los siete archivos de lanzamiento 3346–3352 se conservaron byte a byte respecto al ZIP f635c1d5.

## Diagnósticos del vestuario

`python tools/test_female_mc_render.py` lee el ZIP y genera en
`analysis/female_mc/final/` las vistas frontal, lateral y posterior de
`tops.png`, `bottoms.png` y `boots.png`. En `eyes.png` cada fila representa
una forma y cada columna un color. `neck.png` compara las dos bocas.

`python tools/test_female_mc_polish.py` comprueba las intersecciones entre la
piel y las doce prendas, y entre los 36 pares superior/inferior, al inicio
de 3338. La prueba de manos y coletas cubre las 378 poses. La rasterización
offline no reproduce los shaders, el filtrado ni la precisión de profundidad
del dispositivo. Quedan pendientes la comprobación del editor y del combate
en el escritorio.

La hoja conjunta se genera con `python tools/female_mc_contact.py` desde el ZIP final y se guarda en `analysis/female_mc/final/vestuario.png`.
