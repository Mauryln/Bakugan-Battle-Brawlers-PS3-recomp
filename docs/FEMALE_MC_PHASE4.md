# Female MC · Fase 4 (BLES00758)

Fase 4 adapta las animaciones del MC sobre su rig de 82 huesos `Bip01*`,
conserva la respuesta de color de las prendas y completa ojos, boca y peinados
con/sin gorra. Los archivos originales del disco no se modifican y los
candidatos quedan bajo `mods/female-mc/work`.

## Reproducción

```powershell
python tools/build_female_mc_assets.py
python tools/female_mc_colors.py
python tools/build_female_mc_slots.py
python tools/build_female_mc_animations.py
python tools/test_female_mc_animations.py
python tools/test_female_mc_phase4.py
python tools/test_female_mc_assets.py
python -m compileall -q tools
python tools/test_repository_contract.py
```

Salidas nuevas o actualizadas:

```text
mods/female-mc/work/
  animations/
    motion/<d00_id>.bin            # 36 PMT candidatos
    manifest.json
  <actor>/slots/
    2577.bin ...                   # 55 entradas (runo/julie), 49 (resto)
    manifest.json
  offline_validation.json
```

## 1. Animaciones adaptadas

Se procesaron **36 archivos PMT** (34 movimientos de combate de
`player/motion/20_Edit/`, `MENU_20_EDIT.bin` y `20_Edit_1.bin`). Las curvas se
modifican **in-place** sobre el PMT original: no cambian tamaños, ventanas,
timelines, canales `translate`/`scale`, root motion, PCG ni PCU.

| Tipo | D00 / archivos | Tratamiento |
| --- | --- | --- |
| **Lanzamiento (base MC intacta)** | `edit_04_E` (3346) y `edit_04_A` (3347–3352, 6 copias) | Cero cambios en cuerpo, brazos, manos y dedos. Solo movimiento secundario de pelo/faldas. |
| **Ajuste sutil** | `edit_13_A/B`, `edit_14_A/B`, `edit_17_A/B`, `edit_19_A/B`, `edit_19` (3361–3364, 3367–3370, 5459) | Deltas de postura máximos de 0.05 rad (≈2.9°) en espalda, cuello, clavículas y hombros; sin tocar brazos inferiores, manos ni dedos. |
| **Postura retargeteada** | `edit_01/02/03*`, `edit_05..11`, `edit_15/16/18`, `20_Edit_1.bin` y `MENU_20_EDIT.bin` | Mezcla de deltas femeninos Runo (0.62) y Julie (0.38) por nombre de hueso, con límites de 0.14–0.20 rad y envolvente suave de entrada/salida. |

- Los donantes de postura son Runo (D00 911) y Julie (D00 920), emparejados por
  nombre de archivo (`edit_XX` ↔ `runo_XX`/`julie_XX`). Si falta el clip
  equivalente se usa `runo_01`/`julie_01` como referencia de postura.
- Se preservan `Bip01_translate*`, `Bip01_Pelvis_translate*`,
  `_Edit_root_translate*` y los canales de manos/dedos. En los clips de
  lanzamiento la posición mundial de `Bip01_L/R_Hand` y `Bip01_L/R_Finger1`
  coincide exactamente con el original (error < 1e-6).
- **Movimiento secundario:** 45 canales de rotación por clip sobre
  `hair_L/R/back/front`, `Ponytail_1/2`, `wear_L/R/back`, `wear_eri_L/R`,
  `wear_bottom_L/R`, `himo` y `himo02`, con amplitud máxima 0.05 rad,
  envolvente `sin²(πu)` y valor nulo en los extremos para no romper enlaces
  de bucle. Esto reduce el clipping de coletas y faldas durante gestos e idle.
- Los **26 PEN** de `MoAni/player/20_Edit/*.pen` se revisaron y son únicamente
  cámaras (46 canales `root_cam*`, sin huesos `Bip01`); se dejan intactos.
  Las cinemáticas `MEV_*_20_EDIT.bin` no se modifican en esta fase.

Validación offline: 36 archivos, 1013 ediciones de canales de postura y 1138
ediciones secundarias; todos los bytes fuera de valores de curvas de rotación
permanecen idénticos; las poses muestreadas son finitas y el estrés de malla
P99 no empeora más del 8 % en los clips comprobados.

## 2. Color por atributo inicial

La ropa del protagonista usa las **6 alternativas de textura** de los
selectores 14/15/17/18 (`top`/`bottom` base y acento) y los bindings de
material del modelo 17. El mod mantiene:

- las tablas `0x5FE5E0` y `0x5FE668` sin cambios;
- el bloque de apariencia `PLAYER.BIN+0x31BC` (24 enteros i16 BE) sin cambios;
- los PMA/PTE de cada slot byte a byte iguales a los del MC, con los mismos
  nombres de binding (`top`, `top_e`, `bottom`, `bottom_e`, `outline`);
- el mismo orden de opción `0..5` en los bancos femeninos.

Por tanto, el atributo elegido al inicio de la historia (Pyrus, Aquos, Ventus,
Subterra, Haos o Darkus) que el EBOOT aplique a esos selectores/materiales del
modelo 17 produce exactamente la misma selección de color que en el MC; no se
introduce ningún tinte ni selector específico del mod.

Paletas de referencia conservadas (índice 0..5):

| Canal | Opciones RGB |
| --- | --- |
| Base superior/inferior/zapatos | `(172,57,57)`, `(61,62,61)`, `(41,64,127)`, `(216,194,84)`, `(216,215,216)`, `(76,52,38)` |
| Acento superior | `(139,24,24)`, `(29,44,115)`, `(158,52,16)`, `(172,172,172)`, `(32,33,32)`, `(24,127,131)` |
| Acento inferior | `(191,32,38)`, `(54,94,161)`, `(82,34,21)`, `(213,216,219)`, `(40,40,40)`, `(49,135,136)` |

Los seis bancos de color de cada perfil tienen 6 texturas distintas y
verificadas por hash; `test_female_mc_phase4.py` comprueba además que el orden
de opciones coincide exactamente con el de las variantes MC.

## 3. Ojos, boca, pelo con gorra y accesorios

- **Ojos:** las 4 formas (`2582–2585`) y los 4 bancos de iris (`2578–2581`) se
  reemplazan por el atlas de cara/ojo de la donante con los 6 colores de iris
  y 5 tonos de piel del MC. Se eliminan las texturas MC mezcladas en las
  formas 01–03.
- **Boca:** `2591` y `2592` usan el atlas de boca de la donante con los 5 tonos
  de piel y `toontex2` original.
- **Pelo con gorra:** los 8 peinados del MC quedan con pelo femenino: estilos
  0–5 con las seis donantes, estilo 6 duplicado de Runo y estilo 7 de Julie.
  Cada peinado tiene las 6 variantes (`off` + `c00..c04` = sin gorra + 5
  gorras), con las 40 variantes con gorra comprimidas dentro del volumen de
  la gorra correspondiente. `test_female_mc_phase4.py` comprueba que no
  sobresalen de la corona de la gorra en el espacio de reposo.
- **Accesorios donantes:** se revisaron los props fijos (`item`, `shooter`,
  `porch`, `buckle`). Permanecen en el modelo completo `retargeted.bin` de
  previsualización, pero no se fuerzan en las ranuras opcionales del MC
  (gafas, gorra, guantes, móvil) porque sus bindings/atlas no corresponden a
  las plantillas de esas ranuras; las ranuras opcionales del MC conservan sus
  recursos originales. El manifiesto de cada perfil registra bindings y
  triángulos de los accesorios para trazabilidad.

## Estado pendiente

Validación visual en `BakuganLauncher.exe`/`BakuganRecomp.exe`, prueba de las
26 cámaras PEN en el juego, comprobación de clips `MEV_*` de historia y
contraste NTSC-U con `BLUS30356` quedan pendientes de la Fase 5.
