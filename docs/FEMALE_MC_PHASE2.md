# Female MC · Fase 2 (BLES00758)

Se generaron las seis donantes sobre los **82 huesos `Bip01*` del MC** y sus
101 nodos PTR principales completos. Los resultados son recursos
de trabajo PAL, candidatos D00 y bancos de color. La aceptación visual en el
juego y la integración de las fases posteriores siguen pendientes.

## Reproducción

Desde la raíz de `test`, con Python, NumPy y Pillow (las mismas dependencias
usadas por las herramientas de texturas del repositorio):

```powershell
python tools/build_female_mc_assets.py
python tools/female_mc_colors.py
python tools/build_female_mc_slots.py
python tools/test_female_mc_assets.py --preview analysis/female_mc/rig_front_comparison.png
python -m compileall -q tools
python tools/test_repository_contract.py
```

Los tres generadores admiten `--actors runo julie` para trabajar solo en las
dos primeras donantes. `build_female_mc_assets.py` usa el disco en lectura y
comprueba que D00[2577] es `player/edit/base.bin`. Las salidas permanecen bajo
la carpeta `mods/` ignorada por Git. El test de poses usa los PMT del disco
como datos y no arranca el juego.

```text
mods/female-mc/work/
  rig_manifest.json
  offline_validation.json
  runo/  julie/  chan_lee/  jewls/  jenny/  alice/
    retargeted.bin             # Modelo nativo completo, materiales y sombras donantes
    parts/                     # Piezas nativas separadas (con contornos)
      body.bin                 # Piel corporal
      head.bin                 # Cabeza y boca
      eyes.bin                 # Iris, párpados y cejas
      hair.bin
      top.bin
      bottom.bin
      shoes.bin
      accessories.bin         # Si el personaje tiene materiales de accesorio propios
    colors/                    # 11 bancos PAR y un PAR combinado pelo/cejas
      manifest.json
      ...
    slots/                     # Archivos candidatos numerados por ID D00 PAL
      2577.bin
      ...
      manifest.json
```

Cada perfil tiene su propia base y bloques de color. Los `slots` de las seis
carpetas comparten algunos índices (2577, cara, iris y boca). Debe elegirse
un perfil de base al preparar el mod final para evitar colisiones. Las
previsualizaciones en `analysis/female_mc/rig_front_comparison*.png` muestran
la pose de referencia mediante proyección plana con color muestreado de las
texturas. Son una ayuda para revisar los recursos offline; el sombreado,
oclusiones y raster real del juego quedan por comprobar.

## Formato de skinning comprobado

Los archivos nativos encontrados son `player/<ID>_<nombre>_2.bin`. El PMD
principal contiene uno o varios PME de superficie, contornos y materiales;
el segundo PMD del personaje contiene sombras. Los modelos Runo y Julie
fueron los primeros en convertir y validar antes de añadir las otras cuatro.

En cada registro PME, la cabecera mide `0xFC` bytes. Los campos relevantes son:

| Offset | Campo |
| --- | --- |
| `+0x30` | Índice de nodo PTR de la malla (repetido al final del registro) |
| `+0x40` | Máscara de formato de vértice |
| `+0x44` | Número de vértices |
| `+0x4C` | Longitud de vértices |
| `+0x50` | Número de índices u16 BE |
| `+0x54`, `+0x58` | Offset y longitud del stream de índices |
| `+0x5C`, `+0x60`, `+0x64` | Cantidad, offset y longitud de descriptores de draw |
| `+0x68`, `+0x6C`, `+0x70` | Cantidad, offset y longitud de paleta de huesos (u32 BE por entrada) |
| `+0x90`, `+0xA0` | Bounds mínimo y máximo del modelo |

Los offsets de datos son relativos al final de la cabecera PME. Cada
descriptor de draw contiene seis u32 BE en orden de ID de material, primer
índice, cantidad de índices, topología, primer vértice y último vértice.
Topología 0 representa triángulos independientes; topología 1, triangle
strips con reinicio `0x7FFF`. Al convertir se conservan las caras y su winding,
se construyen strips por triángulo y se calculan los bounds de salida.

| Formato PME | Stride | Layout |
| --- | ---: | --- |
| `0x187` | 52 | posición 4×f32, normal 4×i16 SNORM, UV 2×f32, pesos 4×f32, índices de paleta 4×u8 |
| `0x181` | 36 | posición 4×f32, pesos 4×f32, índices 4×u8 |
| `0x183` | 44 | posición 4×f32, normal 4×i16 SNORM, pesos 4×f32, índices 4×u8 |

El índice u8 de un vértice selecciona una entrada en la paleta local PME,
que a su vez contiene un índice PTR absoluto. Se preserva la parte UV
byte a byte para cada triángulo de la superficie donante. Tras el remapeo se
fusionan influencias duplicadas y se normalizan los pesos (cuatro por
vértice). Los índices locales se reconstruyen a partir de los nombres de
hueso asignados del MC.

PTR tiene una matriz inverse-bind de 16 f32 BE en `+0xCC`, almacenada con
vectores fila. Se verificó contra la composición jerárquica TRS de los
huesos ponderados, ignorando el nodo raíz sintético de índice 0. Algunos
nodos no usados por la paleta de la malla traen matrices inválidas para
skinning. Solo se reconstruyen las inverse-bind de los huesos que se usan
en el recurso de salida, desde la pose de referencia del MC.

Se aplica para cada influencia de geometría la transformación
`world_mc * inverse(world_donor)` y se combinan las posiciones y normales
ponderadas. Para las cadenas secundarias (pelo, falda, prendas y adornos) se
usa la transformación de un ancestro anatómico común para preservar la
silueta de reposo, y se asignan sus pesos a huesos disponibles del MC.
En el remapeo principal:

- Los twists `L/R_ForeTwist`, `L/R_UpArmTwist` y variantes se traducen a
  `Bip01_twist_forearmL/R` y `Bip01_twist_upperarmL/R`.
- Las dos coletas de Runo se adaptan a `Bip01_hair_L/R`, colapsando los
  segmentos secundarios de cada lado. Su falda central se ancla a pelvis.
- Los extremos de cabello de Julie se asignan a los huesos `hair_L/R`,
  `hair_front`, `Ponytail_1` disponibles.
- Los segmentos de falda de Chan Lee y Jewls y las prendas de Jenny/Alice
  se asignan a huesos `wear_bottom_L/R`, `wear_L/R` y `wear_back`, o a un
  ancestro cuando la articulación no tiene equivalente.
- Los extremos de pie `Bip01_*_Toe0Nub` se asignan a los `Bip02` equivalentes.

La matriz almacenada de `Bip01_L_Toe0Nub` de Runo tiene una base reflejada;
los cinco nodos de cabello de Chan Lee y dos nodos secundarios del PMD de
sombra de Jenny tienen bases con escala o cizalla. Los pivotes concuerdan
con su jerarquía (error menor de 0,003 unidades). El conversor permite esa
diferencia para los nodos con un ancestro geométrico identificado y usa
la transformación de dicho ancestro. Una discrepancia de pivote sigue
produciendo un error de conversión.

Se limita localmente la distorsión de aristas en pose de referencia con seis
iteraciones de corrección sobre el grafo de vértices coincidentes, conservando
los pesos y limitando el desplazamiento correctivo a 0,9 unidades frente a la
posición remapeada y soldada. Esto reduce concentraciones de estiramiento en
cuello, muñecas y tobillos y conserva costuras UV coincidentes. Aún existen
aristas fuera del objetivo de longitud relativa 0,67–1,5, que se registran en
la validación.

## Piezas resultantes

| Donante | Modelo PAL | Influencias originales mapeadas | Triángulos de superficie | Piezas |
| --- | ---: | ---: | ---: | --- |
| Runo | 911 | 50 | 14.242 | cuerpo, cabeza, ojos, pelo, superior, inferior, zapatos, accesorios |
| Julie | 920 | 38 | 14.156 | cuerpo, cabeza, ojos, pelo, superior, inferior, zapatos, accesorios |
| Chan Lee | 932 | 55 | 15.092 | cuerpo, cabeza, ojos, pelo, superior, inferior, zapatos, accesorios |
| Jewls | 947 | 54 | 16.080 | cuerpo, cabeza, ojos, pelo, superior, inferior, zapatos, accesorios |
| Jenny | 950 | 51 | 14.592 | cuerpo, cabeza, ojos, pelo, superior, inferior, zapatos, accesorios |
| Alice | 961 | 37 | 15.176 | cuerpo, cabeza, ojos, pelo, superior, inferior, zapatos |

Las seis conversiones completas conservan exactamente el número de triángulos
por material, normales de vértice transformadas y las UV de cada triángulo.
Se conservan los contornos y la geometría de sombra originales remapeados en
el modelo completo `retargeted.bin`. La separación clasifica por los bindings
donantes (piel, ojos, cara, cejas, boca, pelo, prendas y accesorios); dentro
de una textura de ropa que abarca todo el cuerpo, las caras se dividen por
altura relativa a cuello/cintura/tobillo. Los contornos se distribuyen por
la superficie más próxima. Todas las caras tienen una asignación. Las
costuras de una donante encajan por construcción en su propia pose de
referencia, aunque la mezcla de prendas de donantes distintas requiere
comprobar las uniones y el orden de visibilidad.

## Integración de materiales y selectores

`build_female_mc_slots.py` usa los PMD de los slots del MC como plantilla.
Los PMA y PTE resultantes **coinciden byte por byte con los originales del
slot destino**. Cambian geometría, paletas y matrices inverse-bind; se respeta
el orden y la jerarquía PTR del destino. Para preservar el rig base del MC,
se alinean las pequeñas diferencias TRS que traían algunas variantes de
ropa (por ejemplo los tobillos de `bottom_01`). En los zapatos se respeta
el PTR parcial de 27 nodos original, subconjunto compatible del rig global.

Cada perfil produce **37 candidatos D00 PAL** (222 archivos en total):

| Destino | Reemplazo generado |
| --- | --- |
| 2577 | base femenina de piel, ojos, cejas, párpados y boca, 5 tonos de piel |
| 2586–2590 | las 5 opciones de nariz, transferidas por diferencia de profundidad del MC con el borde de corte fijo |
| 2578, 2582, 2591 | bancos de iris 00 (6 colores), párpado 00 y boca 00 (5 tonos de piel) |
| `2770 + 6*estilo` | pelo sin gorra, 6 colores de pelo y cejas |
| `2593 + estilo`, `2671 + estilo` | ropa superior e inferior con los materiales base/secundario originales |
| `2599 + 6*estilo + color`, `2635 + ...` | 6 colores base y 6 secundarios de la parte superior |
| `2677 + 6*estilo + color`, `2713 + ...` | 6 colores base y 6 secundarios de la parte inferior |
| `2764 + estilo` | zapatos del perfil con 6 colores |

`estilo` es 0 Runo, 1 Julie, 2 Chan Lee, 3 Jewls, 4 Jenny y 5 Alice. Las cinco
narices de cada perfil tienen distinta profundidad geométrica y el borde de
unión entre base y cara conserva sus coordenadas. La sombra de cada candidato
de slot se construye a partir de la superficie adaptada, con el tipo de vértice
0x183 y el rig de sombra original del MC; su calidad y coste se deben comprobar
en el juego frente a las sombras simplificadas del modelo completo.

Los candidatos de ropa mantienen `top`, `top_e`, `bottom`, `bottom_e` al
seleccionar materiales. Se usa una clasificación cromática del centro UV de
cada triángulo del atlas donante para identificar material base o secundario.
Los dos selectores reciben bancos separados con las UV idénticas. Ejemplo de
superficies asignadas a cada control:

| Donante | Superior base / secundario | Inferior base / secundario |
| --- | ---: | ---: |
| Runo | 1.316 / 1.800 | 997 / 279 |
| Julie | 3.823 / 324 | 877 / 16 |
| Chan Lee | 2.917 / 251 | 1.984 / 22 |
| Jewls | 2.685 / 656 | 1.681 / 977 |
| Jenny | 2.110 / 3.452 | 1.713 / 290 |
| Alice | 1.142 / 822 | 1.770 / 242 |

La clasificación cromática requiere revisión de costuras y detalles. Por
ejemplo la parte inferior de Julie/Chan Lee tiene muy pocos triángulos del
material secundario. Conviene revisar sus máscaras UV y ampliar el área
coloreable si el cambio apenas se aprecia en pantalla.

Se obtienen las paletas desde las variantes MC reales. Para ropa y zapatos
se muestrea la región que efectivamente cambia entre las seis alternativas,
evitando confundir un detalle fijo con el color seleccionado. La recoloración
opera sobre endpoints RGB565 de BC1/BC2/BC3, preserva los bloques alfa y el
modo de transparencia. Las texturas donantes mantienen su UV, dimensiones,
formato y niveles mip. Los nombres PAR/GTF coinciden con los de cada banco
MC, y cada banco tiene alternativas distintas verificadas por hash. El
sombreado `toontex2.gtf` se conserva. Se mantienen las tablas de selección
`0x5FE5E0`, `0x5FE668` y el bloque `PLAYER.BIN+0x31BC` sin intervención.

Corrección de la auditoría de Fase 1: la variante de malla del pelo `off` /
`c00..c04` depende del slot 11 (gorra), leído en `model+0x2DC`, mientras el
slot 3 es el color interno. Las variantes de pelo con gorra de cada donante
necesitan ajuste manual contra el volumen de las cinco gorras MC.

## Verificación offline y casos de ajuste manual

Pasaron `test_female_mc_assets.py` (222 candidatos D00), `compileall` y
`test_repository_contract.py`. El test compara la topología por material y
las UV de todos los triángulos del modelo completo, paletas válidas, pesos
normalizados, pose de referencia, jerarquía, matrices inverse-bind, tablas
PMA/PTE, miembros del contenedor y bancos PAR/GTF. Además reconstruye 27
poses por personaje, muestreando nueve instantes en cada PMT original del
MC D00[3338, 3347, 3359]. Es una aplicación de las curvas PMT a la jerarquía
en Python, no una captura del estado del renderer ni del sistema de juego.
No se alteró ninguna animación.

Peor percentil 99 de la razón de longitud de aristas en esas tres muestras
de animación, comparado con el vértice del modelo en reposo:

| Modelo | P99 peor (×) | Revisión prioritaria |
| --- | ---: | --- |
| MC original | 1,41 | Referencia de deformación de las mallas originales |
| Runo | 1,42 | Cuello y muñecas, coletas laterales, cintura y ganchos de falda |
| Julie | 1,46 | Dedos y tobillos, tirantes/hombros, cola y ajuste de la ropa superior |
| Chan Lee | 1,84 | Cabello con matrices especiales, cintas de los brazos y falda |
| Jewls | 1,46 | Ocho articulaciones de faldón reducidas a dos, axilas y muñecas |
| Jenny | 1,55 | Cadera y faldón, twists del brazo, cabello y dedos |
| Alice | 1,83 | Segmentos ausentes de dedos, largo del vestido y cabello |

Las posiciones evaluadas son finitas. Runo y Julie son las candidatas
iniciales por su proximidad al comportamiento de la malla de referencia.
No se ha medido colisión física de manos, ropa o pelo, y una razón de arista
aceptable no demuestra por sí sola ausencia de clipping.

Puntos pendientes para convertir estos candidatos en un mod visualmente
aceptado:

- Los accesorios donantes tienen mallas remapeadas en `parts/accessories.bin`
  y permanecen en el modelo completo. Aún falta integrarlos en los slots
  opcionales existentes (gafas, gorras, guantes y móvil), reconciliar sus atlas
  y comprobar el anclaje a ropa/mano. Los accesorios originales conservan sus
  recursos y todos sus selectores.
- Las tres formas alternativas de ojos (1–3) y la segunda forma de boca
  mantienen sus texturas originales. Sus UV son parecidas a las donantes,
  pero queda comprobar el contorno de párpados, cejas y sincronía facial si se
  combinan con la geometría femenina. No se han reemplazado por copias de una
  sola forma.
- Cada perfil aporta las seis variantes de color de su peinado sin gorra.
  Las cinco variantes geométricas para usar gorra requieren recortar/adaptar
  su pelo al accesorio. Se conservan las demás entradas del editor.
- La separación de prendas y piel respeta la geometría donante de su perfil
  en reposo. Para combinar prendas de perfiles distintos o con las variantes
  masculinas remanentes, revisar cuello, hombros, muñecas, tobillos y bajo de
  pantalón/falda. Las piezas de piel pueden carecer de superficies ocultas
  bajo la ropa original donante.
- Revisar visualmente las sombras de candidatos y la posición de la mano al
  soltar la esfera. El rig y las matrices de anclaje son los del MC, pero la
  prueba offline no simula la unión real al Bakugan ni las colisiones.
- La prueba de BLUS30356 requiere su D00/ELF local. Se mantienen las VA de
  `port_va()` de la [Fase 1](FEMALE_MC_PHASE1.md) y todavía se necesitan los
  índices de recursos regionales confirmados.

Los archivos están listos para la revisión de la Fase 2. La fase de voces,
animaciones femeninas específicas, integración del launcher y empaquetado se
abordará siguiendo el orden acordado.
