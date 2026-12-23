# Female MC · Fase 1 (BLES00758)

**Estado:** auditoría estática PAL. Se confirma un conflicto de rig y pose de
referencia entre el MC editable y los seis personajes femeninos examinados.
Hace falta decidir la estrategia de adaptación antes de modificar recursos.

## Reproducción y alcance

Desde la raíz de `test`:

```powershell
python tools/audit_female_mc.py --save 360-data/save/BLES00758-PLAYER-DATA-00/PLAYER.BIN --save 360-data/save-pristine/BLES00758-PLAYER-DATA-00/PLAYER.BIN
```

El script usa el disco local en lectura y genera `analysis/female_mc/phase1.json`.
Contiene índice D00, nombre, posición y tamaño en ARC, formato, tamaños
descomprimidos, hashes de recursos y píxeles, secciones PMD, bindings PTE,
jerarquía PTR y transformaciones locales de las piezas, así como los selectores
de las copias de partida solicitadas. El JSON queda fuera de Git.

| Entrada | Identificación PAL |
| --- | --- |
| EBOOT.elf | SHA-256 `2bfd1732128fa58cfbc2f1c76b46f78dfc97c0ac9bc87a2f9176bf005a06aba1` |
| D00.BIN | SHA-256 `5abde47cb80aed8b17b0f99196aa009585e4f0244b4e899fd9cb65a55340988b` |
| D00.ARC | 1.891.525.040 bytes, 5.557 entradas PAA |
| ELF | ELF64 PowerPC big-endian, VA = offset de archivo + `0x10000` en ambos PT_LOAD del dump PAL |

El directorio local `360-data/USA` está vacío. Las VA norteamericanas del
informe son la aplicación de `port_va()` según `port_region.h` y el estudio
previo [NTSCU_BLUS30356.md](NTSCU_BLUS30356.md). Los índices D00 y los bytes del
ELF americano requieren comprobación contra el dump BLUS30356. El script
admite `--usrdir <USRDIR> --region NTSC-U` para contrastar la tabla con su PAA.

## 1. Tablas y flujo de carga del MC

El ID de modelo editable en `CPlayerModel` es **17 (`0x11`)**. La función PAL
`0x576C0` compara explícitamente `r4` con `0x11` y llama a `0x5BA1C` para crear
el modelo por piezas. En D00 usa el nombre de recurso **`20_Edit`**. La
posición 17 de la tabla de movimientos de presentación (`0x5FE594`) apunta a
3338. Estas identidades son independientes del índice del participante o del
ID del mazo en arena.

| VA PAL | VA NTSC-U por `port_va()` | Evidencia |
| --- | --- | --- |
| `0x5FE594` | `0x5FE524` | 18 u32 BE de movimiento de presentación por ID de modelo, `[17] = 3338` |
| `0x5FE5E0` | `0x5FE570` | 24 i32 BE, IDs base D00 de los slots. `-1` indica ausencia de carga de archivo independiente |
| `0x5FE640` | `0x5FE5D0` | 12 triples u8 de destino de textura, 6 por parte superior/inferior de ropa |
| `0x5FE668` | `0x5FE5F8` | 24 u8 con cantidad de alternativas por slot |
| `0x60BF38` | `0x60BEC8` | Tabla u8 usada por edición aleatoria, incluyendo relaciones entre selectores |
| `0x681010` | `0x681010` | Punteros a listas usadas por la edición aleatoria, primeras listas PAL `0x60C1A8`, `0x60C1B0` |
| `0x6B86A4` | `0x6B86A4` | Puntero TOC a la tabla de IDs, leído por `0x5B590` |
| `0x6BEFEC` | `0x6BEFEC` | Puntero TOC a la tabla de cantidades, leído por `0x1FC3D8` |
| `0x683638` | `0x683638` | Vtable de `App::Comn::CPlayerModel`, RTTI en `0x683720` |
| `0x576C0` | `0x576C0` | Selección del camino de carga del modelo, caso 17 |
| `0x5BA1C` | `0x5BA1C` | Inicialización del MC, llama a `0x5B588` para los slots 0, 5, 4, 7, 6, 13–18, 8, 11, 21, 22, 19, 2 |
| `0x5B588` | `0x5B588` | Resuelve ID base + variante y solicita carga mediante `0x278910` |
| `0x5BBAC` | `0x5BBAC` | Recorre 24 selectores con cambio pendiente, dependencias de malla y textura |
| `0x5C6B0` | `0x5C6B0` | Construcción/integración de piezas cargadas |
| `0x5D7D4` | `0x5D7D4` | Integración y selección de texturas de slots dependientes |
| `0x5E4A0` | `0x5E4A0` | Despacha incorporación de recursos según tipo de slot |
| `0x41AE50` | `0x41ADE0` | Getter de selector (vtable `+0xAC`) |
| `0x5AD64` | `0x5AD64` | Setter de selector (vtable `+0xB0`), marca cambio pendiente |
| `0x1FC36C` | `0x1FC36C` | Randomización del editor por el número de alternativas; `0x1FC428` llama al setter |
| `0x1FCF74`, `0x1FEE6C`, `0x1FF620` | mismas VA | Selección de alternativas desde el editor |
| `0x68BE50` | `0x68BE50` | Vtable `CCharacterEditTask`, RTTI `0x68BE6C`, nombre `0x63EBF0` |

Layout parcial de `CPlayerModel`, probado por las instrucciones de getter,
setter y cargador:

```text
model + 0xB0                 i32 ID de modelo
model + 0xBF                 u8 indicador del camino editable
model + 0xD0 + slot * 0x2C   registro de componente (24 entradas)
  +0x14                      puntero a recurso de textura/material
  +0x24                      puntero de recurso gestionado por callback
  +0x28                      i16 valor elegido
  +0x2A                      u8 marca de cambio pendiente
  +0x2B                      u8 indicador de carga (puesto a 1 en 0x5B634)
```

Los registros son objetos guest big-endian. Los campos no descritos siguen
siendo privados del juego. `0x5B5B8` lee la tabla base, `0x5B5E8` lee el
selector. La solicitud D00 contiene el índice en i16, por lo que se debe
preservar ese contrato si se asignan índices virtuales nuevos.

## 2. Inventario de las piezas y selectores de color

Las **241 entradas** `player/edit/` cubren D00[2577..2817], suman 35.416.816
bytes almacenados e incluyen 87 contenedores `segs` de modelo y 154 archivos
PAR sin compresión. Todas las tablas de miembros y de texturas se pudieron
leer sin salir de los buffers. Se encontraron 158 miembros PMD.

La columna de selector es la posición en el array persistido de 24 i16. Todas
las cantidades salen directamente de `0x5FE668`. Los nombres funcionales se
deducen del cargador y los bindings PTE. El destino exacto de un segundo
material de las gafas necesita comprobarse en el editor.

| Slot | Campo | Nº | Índices D00 | Recurso o cálculo |
| ---: | --- | ---: | --- | --- |
| 0 | Base del MC | 1 | 2577 | `base.bin`, PMD + PAR |
| 1 | Tono de piel | 5 | — | Selección de texturas en el modelo base y piezas dependientes |
| 2 | Peinado | 8 | 2770–2817 | `hair_%02d_off/c%02d.bin`, `2770 + 6*peinado + slot11` (variante para gorra) |
| 3 | Color de pelo/cejas | 6 | — | Selecciona texturas internas del peinado |
| 4 | Forma de ojos | 4 | 2582–2585 | `eye_shape_%02d.bin`, PAR |
| 5 | Color de ojos | 6 | 2578–2581 | `eye_%02d.bin` elegido por slot 4, selección interna por slot 5 |
| 6 | Boca | 2 | 2591–2592 | `mouth_%02d.bin`, PAR |
| 7 | Cara | 5 | 2586–2590 | `face_%02d.bin`, PMD + PAR |
| 8 | Gafas (incluye sin gafas) | 5 | 2749–2752 | 0 = ausente, `2749 + valor - 1` para 1..4 |
| 9 | Color/material de gafas A | 4 | — | PAR interno de la malla del slot 8 |
| 10 | Color/material de gafas B | 5 | — | Segundo PAR interno de la malla del slot 8 |
| 11 | Gorra (incluye sin gorra) | 6 | 2753–2757 | 0 = ausente, `2753 + valor - 1` |
| 12 | Color de gorra | 6 | — | Selección de textura del slot 11 |
| 13 | Parte superior | 6 | 2593–2598 | `top_%02d.bin`, PMD + PAR |
| 14 | Color base superior | 6 | 2599–2634 | `top_%02d_b%02d.bin`, `2599 + 6*slot13 + slot14` |
| 15 | Color secundario superior | 6 | 2635–2670 | `top_%02d_e%02d.bin`, `2635 + 6*slot13 + slot15` |
| 16 | Parte inferior | 6 | 2671–2676 | `bottom_%02d.bin`, PMD + PAR |
| 17 | Color base inferior | 6 | 2677–2712 | `bottom_%02d_b%02d.bin`, `2677 + 6*slot16 + slot17` |
| 18 | Color secundario inferior | 6 | 2713–2748 | `bottom_%02d_e%02d.bin`, `2713 + 6*slot16 + slot18` |
| 19 | Zapatos | 6 | 2764–2769 | `shoes_%02d.bin`, PMD + PAR |
| 20 | Color de zapatos | 6 | — | Selección de textura del slot 19 |
| 21 | Guantes (incluye sin guantes) | 6 | 2758–2762 | 0 = ausente, `2758 + valor - 1` |
| 22 | Dispositivo móvil | 1 | 2763 | `mobile.bin`, PMD + PAR |
| 23 | Color del dispositivo | 6 | — | Selección de textura del slot 22 |

Para el slot 2, la fórmula está implementada en `0x5B708..0x5B75C`. El
valor `model+0x2DC` es el slot 11 (gorra), pues `0xD0 + 11*0x2C + 0x28`
es `0x2DC`. El color de pelo es el slot 3 y selecciona texturas internas.
Para el slot 5, `0x5B794`
consulta el selector 4. Los slots 14–15 usan el selector 13 mediante
`0x5B7D0`, mientras 17–18 usan 16 mediante `0x5B824`. Los slots 8, 11 y 21
comprueban el valor cero y aplican `base + valor - 1` en `0x5B834`.

### Formatos de los miembros

- PAA (`D00.BIN`): firma `PAA\0`, cantidad u32 en `+8`, puntero de tabla en
  `+0xC` y tabla de offsets ARC en `+0x10`; entrada de 16 bytes con puntero
  a nombre y longitud, seguida de campos privados. El offset ARC es u32 BE.
- SEGS: firma `segs`, número de bloques u16 en `+6`, longitud descomprimida
  u32 en `+8`, tabla de bloques de 8 bytes desde `+0x10`. Bit 0 indica
  DEFLATE raw, bloques de hasta 64 KiB. Se usa el parser del generador Naga.
- Contenedor de modelo: u32 BE que expresa la cantidad de palabras de la
  tabla, luego pares `(offset, tamaño)` u32 BE desde `+4`. El MC base tiene
  14 palabras (7 pares), del que los slots 0, 4, 5 y 6 contienen PMD/PAR/PMD/PAR.
  82 paquetes de 12 palabras contienen PMD, PAR y 66 de ellos un segundo PMD.
  Las cuatro gafas tienen 16 palabras y tres PAR. Los miembros vacíos se
  conservan. El segundo PMD es otra representación (incluye malla/rig), su
  uso preciso por distancia/pase requiere un seguimiento visual.
- PMD `01`: secciones PTR (nodos), PME (malla), PMA (materiales), PTE
  (bindings de textura), PBL/PLO/PMU/PCO/PCM/PBT. Las tablas internas
  tienen offset y longitud por registro, relativos a su bloque de datos.
- PTR `01`, dentro del PMD en `+0x10`: cantidad de nodos en `PMD+0x20`.
  Tabla de offsets en `PMD+0x30`, tabla de tamaños después y registros a
  partir de `PMD+0x30+8*count`. Cada registro incluye nombre de 32 bytes en
  `+0x0C`, padre i32 en `+0x2C`, traslación 3 f32 en `+0x3C`, rotación
  3 f32 en `+0x4C`, escala 3 f32 en `+0x58`.
- PAR `02`: cantidad de GTF en `+8`, offsets GTF u32 desde `+0x10`.
  Cada descriptor GTF incluye offset y bytes de píxeles en `+0x10/0x14`,
  formato byte `+0x18`, ancho/alto u16 en `+0x20/+0x22`.

### Personalización de materiales verificada

Los recursos materializan los colores. La base D00[2577] tiene 8 materiales
PMA y 8 bindings PTE, entre ellos `eye_color`, `skin_color`, `eye_shape_color`,
`eyebrow_color`, `mouth_color`, asociados a nombres `edit_eye`,
`edit_skin_02`, `edit_face_L`, `edit_face_R`, `edit_mouth`. Los modelos de
ropa contienen `top`, `top_e`, `bottom`, `bottom_e`; el pelo contiene `hair`.
Los registros PTE de ejemplo guardan el nombre de textura de 32 bytes en
`+0x0C` y el nombre del binding de 32 bytes en `+0x2C`.

| Ejemplo | Texturas encontradas |
| --- | --- |
| 2577, base | 5 texturas DXT1 8×8 y una 128×4; otro PAR con 5 DXT5 256×256 y una 128×4 |
| 2578, ojos | 6 DXT1 128×128 |
| 2582, forma de ojos | 5 DXT5 512×256 |
| 2591, boca | 5 DXT3 512×256 y una DXT1 128×4 |
| 2593, ropa superior | 2 DXT1 8×8, completadas por los recursos `_b` y `_e` |
| 2599 / 2635 | 1 DXT1 512×512 / 1 DXT1 256×256 |
| 2770 y 2771, pelo | 12 DXT5 512×256 y una DXT1 128×4 |

Los hashes de píxeles de 2599 y 2600 difieren, al igual que 2635 y 2636;
por tanto los colores de la ropa usan variantes de textura reales del disco.
La tabla `0x5FE640` selecciona índices de binding de ropa de acuerdo con el
modelo. Ejemplos de selección en `0x5DB28..0x5DBA0` y
`0x5DAD0..0x5DAF4`. También se observan sustituciones internas de textura con
índice de piel (`0x5BCCC`), pelo (`0x5C254`), gafas (`0x5C158`, `0x5C0EC`),
gorra (`0x5C060`), zapatos (`0x5BFA4`) y móvil (`0x5BF1C`).

Los GTF 128×4 son candidatos a rampas de sombreado. Las secciones PMA llevan
parámetros de material y existen los shaders D00[5483..5490]; queda pendiente
demostrar qué parámetros RGB, si alguno, cambia el editor y cómo se combinan
con esas rampas. La evidencia estática confirma que el reemplazo debe respetar
los selectores de textura, bindings, número de variantes y UVs.

## 3. `CBACharacterLoadTask` y `PLAYER.BIN`

| VA PAL | VA NTSC-U | Transición observada en código |
| --- | --- | --- |
| `0x68C5B8` | misma | Vtable de `CBACharacterLoadTask` |
| `0x20D6C4` | misma | Constructor, `+0xC8` plaza y `+0xCC` puerto de mando |
| `0x20CEA4` | misma | Update, `+0x14` estado 0..6 |
| `0x20CB00` | misma | Recupera banco 1 por `0x1A220`, consulta `+0x362E` y llama a `0x19F158` con banco+`0xB4` |
| `0x20D118` | misma | Rama de update que publica el mismo subbloque tras carga válida |
| `0x19F158` | misma | Copia `0x3142` bytes de perfil a la representación que usa el modelo |
| `0x1A0290` | misma | Carga de modelo editable desde perfil, bucle en `0x1A04F8..0x1A0544` |
| `0x20E8A0` | misma | Copia los 24 valores de perfil a `+0x1CC..+0x1FA` del registro de arena |
| `0x200024` | misma | Guarda 24 selectores del modelo en perfil+`0x30F8` |
| `0x221934` | misma | Escribe los 24 selectores en bloque de guardado global+`0x3550` |
| `0x47DF28` | `0x47DEB8` | Callback de copia `0x35F0`, stride de banco `0x3660` |
| `0x47E118` | `0x47E0A8` | Callback de copia en sentido inverso |
| `0x1C56C`, `0x1D9A8` | mismas | Inicialización de 48 bytes de apariencia en imagen BKN+`0x31BC` |
| `0x62B048` | `0x62AFD8` | Cadena `PLAYER.BIN` |

Se confirma el bloque de apariencia en el archivo de 13.936 (`0x3670`)
bytes con firma `BKN\0`:

```cpp
// Layout persistido, los campos se codifican big-endian en el disco.
// No copiar este struct de host sin conversión de endianness.
struct Appearance {
    int16_t choice[24];
};
// PLAYER.BIN + 0x31BC ... +0x31EB (48 bytes)
```

Evidencias independientes:

1. `0x200114` escribe vía el getter virtual `+0xAC`, 24 iteraciones i16,
   desde perfil+`0x30F8`. En `0x1A0628`, `0x1A051C` se lee el mismo array y
   se pasa a `+0xB0`, antes de cargar el modelo 17.
2. `0x221A10..0x221A5C` exporta el array en bloque global+`0x3550`. La misma
   rutina copia el comienzo de perfil a global+`0x458`. La diferencia
   `0x3550 - 0x458 = 0x30F8` coincide.
3. `0x1C56C..0x1C574` inicializa exactamente `0x30` bytes desde BKN+`0x31BC`;
   `0xC4 + 0x30F8 = 0x31BC` con el encabezado de archivo incluido.
4. `0x20ED04` lee el campo de perfil `+0x30F8` y `0x20EC34..0x20ECF8`
   carga los 24 valores a la representación de arena. Los apuntadores de
   perfil están condicionados por el banco cargado.
5. 40 archivos BKN locales de diagnóstico/referencia, todos del mismo
   perfil de apariencia, contienen una secuencia de 24 valores dentro de los
   límites del editor en `0x31BC`. Los dos archivos de `360-data/save*`
   pueden comprobarse con `--save`. Esta comparación no demuestra todos
   los estados de selección posibles; haría falta cambiar una opción por
   vez en una copia interactiva para confirmar las etiquetas del menú.

El mod debe mantener estos 24 índices y sus rangos, incluidos los estados
de accesorio ausente. La estrategia de reemplazo puede seleccionar recursos
en el overlay D00 y conservar el bloque de `PLAYER.BIN` tal cual. Se evita
introducir un campo género en el save existente.

## 4. Recursos de movimiento y UI localizados en la auditoría

| IDs D00 PAL | Rutas / formato |
| --- | --- |
| 958, 959 | `player/20_Edit_1.bin` (7 firmas PMT), `player/20_Edit_2.bin` (contenedor vacío de 32 bytes) |
| 3338–3370, 5459 | 34 `player/motion/20_Edit/*.bin` de tipo PMT 01 |
| 1876–1889, 1969–1973, 1991, 2009, 2026–2029, 5452 | 26 `MoAni/player/20_Edit/*.pen` de tipo PEN 01, con PMT embebido para cámara |
| 3388 | `player/motion/story/MENU_20_EDIT.bin` |
| 3393–5478, discontinuos | 24 paquetes `MEV_*_20_EDIT.bin` de cinemática, IDs exactos en el JSON |
| 2305–2312 | `spani/my_room/my_room*.dat` |
| 2401–2408, 5549 | `spani/edit2/edit2.dat`, `spani/edit/edit.dat` |
| 2425–2432 | `spani/story_make/story_make.dat` |
| 2131, 2149, 2167, 2185, 2203, 2221, 2239 | `sound/<idioma>/gv_hero.pas` (inglés, alemán, francés, español, italiano, neerlandés y sueco) |

Hay nombres repetidos dentro del PAA. El índice y el contexto solicitado son
necesarios para distinguirlos. Se conserva el listado individual completo en
el JSON, incluyendo los 42 `talk_script` que contienen `Hero` en el nombre.
Los IDs de gestos específicos, voces dentro del banco, cámaras e instrucciones
de cinemática todavía necesitan correspondencia por evento en las fases 3/4.
No se han procesado muestras de voz ni intercambiado movimientos.

## 5. Conflicto de rig comprobado

El primer PMD de `player/edit/base.bin` tiene 101 nodos y **82 nombres
`Bip01*`**; incluye huesos compartidos por peinados, ropa, guantes, dedos,
accesorios, twists y puntos `sphere01`/`sphere02` de la esfera. Los PMD
de las piezas usan el mismo conjunto de nombres principales con orden
variable y registros específicos de malla. Por ejemplo el PMD principal
de `face_00` tiene 101 nodos pero únicamente 3 índices coincidentes con el
de base al comparar nombre e índice. Esto exige trabajar por nombre y
comprobar la jerarquía, así como las referencias numéricas de las mallas.

Comparación de los PMD principales candidatos con el base 2577:

| Personaje | ID D00 | Nodos totales | Bip01 | Nombres comunes | Mismo índice | Mismo padre por nombre | Misma traslación local¹ |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Runo | 911 | 78 | 65 | 44 | 9 | 41 | 1 |
| Julie | 920 | 76 | 61 | 42 | 8 | 40 | 6 |
| Chan Lee | 932 | 82 | 70 | 43 | 0 | 40 | 1 |
| Jewls | 947 | 80 | 68 | 42 | 0 | 41 | 1 |
| Jenny | 950 | 74 | 64 | 40 | 8 | 39 | 9 |
| Alice | 961/962² | 67 | 56 | 35 | 9 | 32 | 1 |

¹ Tolerancia euclídea `1e-4` sobre el vector local, para los nombres comunes.
² Dos entradas con nombre duplicado. También existe variante H en D00[5453].

Parte de las diferencias de traslación (unidades locales del modelo):

| Hueso | MC | Runo | Julie | Jenny | Alice |
| --- | --- | --- | --- | --- | --- |
| `Bip01_Neck` | 9.02, -1.66, 0 | 7.50, -1.09, 0 | 9.20, -1.66, 0 | 11.43, 0.98, 0 | 18.33, -0.42, 0 |
| `Bip01_L_Clavicle` | 5.19, -1.80, 6.19 | 4.60, -1.66, 3.91 | 5.89, -1.80, 4.02 | 7.81, -0.18, 5.30 | 13.25, -1.11, 2.93 |
| `Bip01_R_Hand` | 18.70, 0, 0 | 18.05, 0, 0 | 17.70, 0, 0 | 18.70, 0, 0 | 17.93, 0, 0 |

Alice carece de varios segmentos de dedos del MC, incluyendo
`Bip01_R_Finger01`, `Bip01_R_Finger11`, `Bip01_R_Finger21` y
`Bip01_R_Finger31`. Los donantes tienen huesos de cabello/ropa propios. La
coincidencia nominal parcial tampoco garantiza coincidencia de orientación,
pesos, pose de descanso, escala o anclajes de la esfera.

El intercambio de contenedores completos no conserva las interfaces de las
piezas personalizables. Por ejemplo el PMD de Runo tiene 7 registros PME y
12 PMA/PTE, incluyendo bindings `01_Runo_wear`, `01_Runo_hair`,
`01_Runo_eye`, `01_Runo_skin`, `01_Runo_face`, mientras la base MC tiene 2
PME y 8 PMA/PTE. La separación de mallas y reconciliación de bindings, UVs y
pesos es parte de la siguiente fase.

### Decisión pendiente antes de los parches definitivos

La vía propuesta es conservar el rig del MC (incluidos sus 24 selectores y
sus puntos de anclaje) y adaptar las mallas femeninas a ese rig. Debe hacerse
por pieza, con remapeo explícito de huesos/weights, comprobación de pose de
reposo y UVs, y reajuste de las proporciones para evitar cortes en cuello,
hombros y ropa. Se pueden reutilizar las utilidades de PMD/PTR y adaptación
de curvas desarrolladas para Alice/Hal-G, tras verificar los formatos de
skinning de las mallas del MC. Los PMT de acción conservarán temporalmente
su versión MC hasta que la adaptación femenina demuestre la posición de la
mano, lanzamiento de esfera y root motion.

El bloqueo es técnico y está documentado con la comparación de jerarquías.
La adaptación, las voces, el mapeo de animaciones por acción, la comprobación
NTSC-U con su disco y la validación visual quedan pendientes de las siguientes
fases. No hay evidencia aún de compatibilidad visual de un intercambio.

