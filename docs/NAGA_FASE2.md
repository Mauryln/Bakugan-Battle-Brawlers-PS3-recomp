# Naga jugable (BLES00758) — Plan técnico de Fase 2

Este documento recoge todo lo aprendido en la Fase 1 y define el procedimiento técnico para implementar la **Fase 2 de Naga (`species_id = 66 / 0x42`)**:

1. **Construir un modelo 3D propio para la forma esfera** (`66_Naga_FI_P_2.bin` y `66_Naga_FI_P_1.bin`) que sustituya la esfera temporal de Dragonoid retexturizada.
2. **Crear animaciones de ataque propias (y pulir idle/mirada)** sobre el **modelo 3D real de Naga que ya existe en el disco** (`66_Naga_FI_U_2.bin`), sustituyendo los clips reutilizados de Dragonoid.

La infraestructura de runtime creada en Fase 1 (`bakugan-recomp/d00_overlay.h`, `bakugan-recomp/d00_fs_bridge.cpp`, `bakugan-recomp/store_patch.h`) **no necesita cambios en C++** para Fase 2: sirve cualquier reemplazo de hasta 4 MiB por entrada desde `mods/naga/` de forma no destructiva (`PS3_MOD_NAGA=1|0`).

---

## 1. Estado base heredado de Fase 1 (hechos verificados)

### 1.1. Overlay D00 y tablas en RAM
- **Overlay no destructivo (`D00.BIN` / `D00.ARC`):** las entradas de `mods/naga/{811..816,3599,4016}.bin` se mapean en `0x72000000 + slot * 0x00400000` (por encima del final real `0x70BE61B0` de `D00.ARC`).
- **Tablas en RAM (`EBOOT.elf`, BLES00758):**
  - `0x5FB2A0` (`BakuganParam[66]`, 24 B): parcheado a `470G`, stats `[40, 40, 40, 30, 40]`, `avail=DA`, `tier=3`.
  - `0x5FE398` (`ModelTable[66]`, 24 B): ya apunta de fábrica al bloque contiguo `811..816`.
  - `0x603D0A` (`PAS audio[66]`, u16): `5491` (`sound/g_00dra.pas`).
  - `0x6052A8` (`Camera/Scale[66]`, 2×f32): `(1.600f, 4.500f)` (Dragonoid usa `(1.500f, 3.500f)`).
  - `0x624C18` (`StoreBakuganEntry[38]`, 20 B): `sp=66`, `price=500 BP` (precio de pruebas), `base_g=470`, `avail=DA`, `order=38`, desbloqueado vía Regla 7 (`0x681164` / `0x624CBC`).
  - `font/common_*.txb`: ya contiene `"NAGA"` en `BakuganName` (`sp=66`).
- **Retratos 2D (`4016.bin` y `3599.bin`):** `baku2` (`228x300`) y `baku3` (`204x120`) ya usan `360-data/Foto.webp` en DXT5 (`0xA8`, 1 mip). `baku1` (`136x136`) usa aún la esfera de Dragonoid retexturizada a paleta *White One*.

### 1.2. Bloque de 6 archivos de Naga en `D00.BIN`

| Índice D00 | Nombre | Contenido | Tamaño máx. en overlay |
|---|---|---|---|
| `811` | `bakugan/66_Naga_FI_1.bin` | Combinado `_P_1` + `_U_1` (cabecera `0x40`, SEGS) | 4 MiB |
| `812` | `bakugan/66_Naga_FI_2.bin` | Combinado `_P_2` + `_U_2` (cabecera `0x80`, SEGS) | 4 MiB |
| `813` | `bakugan/66_Naga_FI_P_1.bin` | Animación esfera (sin SEGS o SEGS) | 4 MiB |
| `814` | `bakugan/66_Naga_FI_P_2.bin` | Malla + contorno + texturas esfera (SEGS) | 4 MiB |
| `815` | `bakugan/66_Naga_FI_U_1.bin` | 13 clips `PMT\x01` de combate del monstruo (SEGS) | 4 MiB |
| `816` | `bakugan/66_Naga_FI_U_2.bin` | Modelo 3D real del monstruo Naga (SEGS, `0x1776B0` B descomprimido) | 4 MiB |

### 1.3. Por qué Fase 1 necesita Fase 2
- **Forma esfera:** `814.bin` es la geometría y apertura de Dragonoid recoloreada; la esfera real de Naga (*White One*, ver referencias en `360-data/`) tiene cuerno dorsal articulado azul acero, cabeza serpentina con ojos rojos triangulares y alas/patas distintas.
- **Animación de ataque:** los clips reutilizados de Dragonoid (`00_Dragonoid_FI_U_1.bin`) no coinciden con las proporciones reales de Naga (envergadura de alas `Bip01_L/R_Finger0Nub = 138.66` frente a `84.19` en Dragonoid; segmentos de cola más largos más dos huesos extra `Bip01_Tail6` y `Bip01_Tail7`), ni con la escena de ataque/encuadre de cámara propios de Naga.

---

## 2. Especificación binaria de los contenedores a producir

Todos los enteros y flotantes son **big-endian** (PS3 PPU), salvo los bloques DXT1/DXT5 internos de los `.gtf` que son **little-endian**.

### 2.1. Contenedor de animaciones `*_1.bin` (cabecera `0x40`)
- `0x00`: `u32 = 0x0C` (6 pares `(offset, size)` a partir de `0x04`).
- **Slots 0 y 1** (`+0x04`, `+0x0C`): animaciones `PMT\x01` de la esfera (`_P_1.bin`):
  - Slot 0: pose cerrada / rodado.
  - Slot 1: apertura (*pop-out*).
- **Slot 4** (`+0x24`): subcontenedor de animaciones del monstruo (`_U_1.bin`).
  - Empieza con `u32 = 0x1A` (13 pares `(offset, size)` relativos al inicio del subcontenedor):
    - `clip[0]`: idle en batalla.
    - `clip[1]`: pop-out / rugido al abrirse.
    - `clip[2..5]`: ataque 1 (cuerpo a cuerpo / embestida; los 4 slots pueden apuntar al mismo offset).
    - `clip[6..9]`: ataque 2 (ataque especial / energía; los 4 slots pueden apuntar al mismo offset).
    - `clip[10]`: daño recibido (hit).
    - `clip[11]`: victoria.
    - `clip[12]`: derrota.

### 2.2. Contenedor de modelos `*_2.bin` (cabecera `0x80`)
- `0x00`: `u32 = 0x18` (12 pares `(offset, size)` a partir de `0x04`).
- **Esfera (`_P_2.bin`, slots 0..2):**
  - Slot 0 (`+0x04`): malla `PMD\x01` de la esfera articulada.
  - Slot 1 (`+0x0C`): malla de contorno cel-shading `PMD\x01` (`*_line`).
  - Slot 2 (`+0x14`): archivo `PAR\x02` con 2 `.gtf` (difusa DXT1 `0x86` con mips + normal map).
- **Monstruo (`_U_2.bin`, slots 6..8 — ya existe en `816.bin`):**
  - Slot 6 (`+0x34`): `PMD\x01` `Naga_U_Mesh` (`0x84550` B).
  - Slot 7 (`+0x3C`): `PMD\x01` `Naga_U_line` (`0x1D450` B).
  - Slot 8 (`+0x44`): `PAR\x02` (`0xD5C70` B) con 5 `.gtf` (`66_Naga_U_01..04_FI.gtf` DXT1 `512x512` 10 mips + `ramp_FI.gtf` `128x4`).

### 2.3. Formato `PMT\x01` (clips de animación) y gotcha crítico del nodo `naga`
- Cabecera `PMT\x01` (`0x24` B): magic `PMT\x01`, flags, duración inicio/fin en segundos (`float32` BE a 30 fps), seguido del bloque `PCG\x01`.
- Tabla de nodos destino: nombres de 32 B terminados en `\0`.
- Tabla de canales (stride `0x70` + datos de keyframes):
  - Nombre de canal (`<nodo>_<atributo>`, 32 B) + nombre de atributo (`32 B`: `translateX/Y/Z`, `rotateX/Y/Z`, `scaleX/Y/Z`, `visibility`).
  - `fmt=2`: valor constante (p. ej. `visibility`, `scale`, rotaciones estáticas).
  - `fmt=3`: array de `float32` BE por frame (`translateX/Y/Z`).
  - `fmt=4`: array de `int16` BE cuantizado por frame (`rotateX/Y/Z` en Euler XYZ = `Rz * Ry * Rx`).
- **Invariante obligatorio del rig real de Naga (`66_Naga_FI_U_2.bin`):**
  - En `Naga_U_2`, el nodo `naga` tiene en bind-pose **`rotate = (-90°, 0°, 0°)`** (`-1.571 rad`) y `Bip01` tiene `T = (0, 0, 74.51)`, `R = (0°, 0°, -90°)`.
  - En `Drago_U_2`, `dragonoid` tiene `rotate = (0°, 0°, 0°)` y `Bip01` tiene `T = (0, 84.78, 0)`, `R = (-90°, -90°, 0°)`.
  - Aunque su matriz mundial `M_world(Bip01)` coincide, **todo clip `PMT\x01` debe respetar un único espacio de coordenadas**:
    - Si animas en espacio Y-up (como Dragonoid), cada clip debe incluir explícitamente el nodo `naga` (sin guión bajo final) con `naga_rotateX/Y/Z = 0` y `naga_scale = 1`.
    - Si animas en el espacio nativo importado desde `Naga_U_2`, deja `naga_rotateX = -pi/2` (o no sobrescribas `naga`) y exporta `Bip01` en su espacio local Z-up.
  - Mezclar ambos espacios gira a Naga `-90°` y manda desplazamientos en Z directo bajo el suelo (la causa exacta de la desaparición que vimos en `clip[2..9]` en Fase 1).

---

## 3. Parte A — Construir la esfera 3D propia de Naga (`813.bin` + `814.bin`)

### Paso A.1. Decodificador/codificador `PMD\x01` (validado sobre `00_Dragonoid_FI_P_2.bin`)
1. Usar `00_Dragonoid_FI_P_2.bin` (`idx 46`, malla de solo `0x13D40` B y contorno de `0x5EA0` B) como referencia mínima para documentar el layout binario completo de `PMD\x01`:
   - Tabla de nodos/huesos (stride `0x11C`, padre/hijo/hermano, TRS local, matrices inverse-bind).
   - Tabla de materiales y enlaces a nombres `.gtf` del `PAR\x02`.
   - Bloques de submallas: stream de vértices (posición, normal, UV, pesos/índices de hueso) y tri-strips/índices.
2. Implementar `tools/pmd_codec.py` (lectura a glTF 2.0 + escritura desde glTF 2.0) y verificar **round-trip** re-exportando `00_Dragonoid_FI_P_2.bin` sin cambios y confirmando que se renderiza idéntico en tienda y arena.

### Paso A.2. Modelado y rigging en Blender de la esfera real de Naga
1. Importar el glTF extraído de `00_Dragonoid_FI_P_2.bin` en Blender solo como **plantilla de escala, pivote y diámetro exacto de esfera** (para no alterar colisiones, altura sobre el suelo ni sombras proyectadas).
2. Modelar la esfera de Naga según las referencias en `360-data/` (`images (1).jpg`, `BK_CD_Naga_2.webp`):
   - **Cuerpo esférico base:** blanco marfil/hueso (`#E8E5DC`) con relieves mecánicos y bisagras plateadas.
   - **Cuerno dorsal articulado:** azul acero oscuro (`#3F506B`), plegado sobre el lomo en modo bola y desplegado hacia arriba al abrirse.
   - **Cabeza y cuello serpentinos:** articulados desde el núcleo central, con ojos triangulares rojo carmesí (`#D61C1C`) en los laterales.
   - **Alas laterales y patas inferiores:** dos paneles laterales desplegables con bordes dentados y pies inferiores con marcas azul pizarra.
3. Mantener un presupuesto geométrico similar al de las esferas PS3 del juego (~1,500–3,000 triángulos), UV en una sola hoja `1024x1024` (o `512x512`) y normal map horneado para las ranuras mecánicas.
4. Generar la malla de contorno (`slot 1`, `*_line`) automáticamente desde script (duplicar malla con normales invertidas / extrusión ligera según el grosor observado en `00_Dragonoid_FI_P_2.bin` slot 1).

### Paso A.3. Animación de esfera (`813.bin`) e icono 2D (`baku1`)
1. Animar en Blender sobre la armadura de la esfera:
   - **Slot 0 (`_P_1`):** pose cerrada compacta (todos los paneles plegados formando la bola perfecta).
   - **Slot 1 (`_P_1`):** secuencia de apertura (*pop-out*) con la misma duración y curva de tiempo que `00_Dragonoid_FI_P_1.bin` (`idx 45`), desplegando patas → alas → cuello/cabeza → cuerno dorsal.
2. Exportar `_P_1.bin` (`813.bin`) y `_P_2.bin` (`814.bin`) vía `tools/pmd_codec.py` + `tools/pmt_codec.py`.
3. Renderizar desde Blender en cámara ortográfica/isométrica (igual ángulo que `baku1_00_FI.gtf`) un PNG transparente `136x136` de la esfera abierta de Naga y sustituir `baku1_66_DA.gtf` en `4016.bin` y `3599.bin` (DXT5 `0xA8`, 1 mip).

---

## 4. Parte B — Crear la animación de ataque propia sobre el modelo 3D real de Naga (`815.bin`)

### Paso B.1. Importar el modelo real `66_Naga_FI_U_2.bin` a Blender
1. Con `tools/pmd_codec.py`, convertir `66_Naga_FI_U_2.bin` (`idx 816`) a glTF 2.0 preservando intactos:
   - Los **43 huesos `Bip01*`** (incluyendo `Bip01_Tail6` y `Bip01_Tail7`).
   - Los **4 nodos de efectos** (`effect00`, `effect01`, `effect02`, `effect03`, hijos del nodo `naga`).
   - Las **4 texturas difusas originales** (`66_Naga_U_01..04_FI.gtf`) y el mesh real `Naga_U_Mesh`.
2. Usar este glTF como escena base de animación en Blender: así cada frame se previsualiza con la silueta, alas y cabeza reales de Naga.

### Paso B.2. Decodificador/codificador `PMT\x01` (`tools/pmt_codec.py`)
1. Completar el mapeo exacto de curvas `PMT\x01` verificándolo contra `00_Dragonoid_FI_U_1.bin`:
   - Confirmar escala exacta de `fmt=4` (`int16` → radianes) comparando el frame 0 de `clip[0]` con la pose real vista en juego.
   - Confirmar codificación de `fmt=2` (constantes `0x0800` = `1.0`, `0x0000` = `0.0`).
   - Soportar exportación de todos los 43 huesos `Bip01*` (incluyendo `Bip01_Tail6` y `Bip01_Tail7`) + `naga` + `_66_Naga_root` + `effect00..03`.
2. Validar el encoder con un **round-trip de `clip[0]`**: decodificar `clip[0]` de Dragonoid → volver a codificar con `pmt_codec.py` → comprobar en juego que idle se comporta idéntico.

### Paso B.3. Autoría de las animaciones propias de Naga en Blender
Conviene conservar inicialmente los clips que ya funcionen bien (`clip[10]` hit, `clip[11]` victoria, `clip[12]` derrota) como base editable e ir sustituyendo de forma incremental:

1. **Ataque 1 (`clip[2..5]` — embestida / golpe físico):**
   - Duración objetivo: ~87 frames a 30 fps (`~2.9 s`, igual que `clip[2]` de Dragonoid para cuadrar con la lógica de turnos y cámara de batalla).
   - Mantener `Bip01_translateZ` dentro del alcance real de arena (referencia Dragonoid: avance hasta `-365` y retorno limpio al origen `0` en el último frame).
   - Animar despliegue amplio de alas (`Bip01_L/R_UpperArm..Finger0`), latigazo de cola usando `Bip01_Tail..Bip01_Tail7` y mordida/cabezazo con `Bip01_Neck..Bip01_Head`.
   - Mantener `visibility = 1.0` y `scale = (1, 1, 1)` en `_66_Naga_root`, `naga` y `Bip01` durante todo el clip.
2. **Ataque 2 (`clip[6..9]` — ataque especial / rayo Silent Core):**
   - Duración objetivo: ~121 frames a 30 fps (`~4.0 s`, igual que `clip[6]` de Dragonoid).
   - Pose icónica de Naga: elevar el torso, abrir alas hacia atrás, arquear cuello y cabeza hacia el rival y proyectar ráfaga desde la boca.
   - Animar `effect00..effect03` (`translateX/Y/Z` alineados con la boca de Naga en los frames de disparo, y `visibility` activa solo durante la ventana de impacto) para que las partículas del motor salgan exactamente desde la cabeza de Naga.
3. **Idle y pop-out (`clip[0]`, `clip[1]` — corrección definitiva de postura y mirada):**
   - Calibrar los ángulos de `Bip01_Neck`, `Bip01_Neck1`, `Bip01_Neck2` y `Bip01_Head` para que Naga mire directamente al oponente en combate (esto permite quitar el parche de desplazamiento de bloques DXT1 en `66_Naga_U_03_FI.gtf` si la textura original queda mejor alineada con la nueva pose de cabeza).
   - Añadir movimiento suave a `Bip01_Tail6` y `Bip01_Tail7` (actualmente congelados en bind-pose porque Dragonoid solo llega hasta `Tail5`).

### Paso B.4. Ajustes opcionales de pulido en `EBOOT.elf` (vía `store_patch.h`)
- **Cámara/altura de batalla (`0x6052A8`):** ajustar `(1.600f, 4.500f)` si durante la nueva animación de ataque la cámara corta las alas o queda demasiado lejos.
- **Audio PAS (`0x603D0A`):** probar `5529` (`sound/g_641st.pas`, banco de Vladitor) frente al actual `5491` (`sound/g_00dra.pas`) si se prefiere un timbre más grave/Darkus; verificar primero que los IDs de eventos de sonido disparados por los ataques existen en ese banco.
- **Precio final en tienda (`0x624C18`):** cuando Fase 2 esté validada, cambiar `500 BP` (precio de pruebas) por un precio acorde al tier de jefe final (p. ej. `100000 BP`, igual que Battle Ax Vladitor).

---

## 5. Integración en el pipeline existente

Una vez exportados los binarios de Blender (guardando los `.blend` o scripts generadores fuera de `game/` y los `.bin` resultantes bajo `mods/naga/`):

1. `tools/build_naga_assets.py` integrará las entradas generadas:
   - `813.bin` (`_P_1` propio) y `814.bin` (`_P_2` propio, comprimido en SEGS).
   - `815.bin` (`_U_1` con los nuevos `PMT\x01`, comprimido en SEGS).
   - `816.bin` (`_U_2` original del disco, sin retoques destructivos).
   - `811.bin` = `compress_segs(build_combined_1(813, 815))`.
   - `812.bin` = `compress_segs(build_combined_2(814, 816))`.
   - `4016.bin` y `3599.bin` con el nuevo `baku1` de la esfera real + `baku2`/`baku3` desde `Foto.webp`.
2. Comprobar que cada archivo en `mods/naga/` pesa **≤ 4 MiB** (`D00Overlay::kVirtualStride = 0x00400000`) y pasa verificación round-trip SEGS.
3. No se requiere recompilar `BakuganRecomp.exe` salvo que se modifiquen valores en `store_patch.h` (cámara, audio PAS o precio).

---

## 6. Plan de ejecución recomendado (orden y criterios de aceptación)

| Hito | Entregable | Criterio de salida (validación) |
|---|---|---|
| **H1. Codecs** | `tools/pmd_codec.py` + `tools/pmt_codec.py` | Round-trip binario/visual de `00_Dragonoid_FI_P_2.bin` y `00_Dragonoid_FI_U_1.bin` sin artefactos en el juego. |
| **H2. Ataque Naga** | Nuevos `clip[2..9]` (y ajuste `clip[0..1]`) en `815.bin` + `811.bin` | Naga visible durante todo el ataque 1 y ataque 2, sin atravesar el suelo, con `Tail6/7` animados, `effect00..03` saliendo de la boca y mirada alineada al frente. |
| **H3. Esfera Naga** | Malla + contorno + texturas (`814.bin`) + apertura (`813.bin`) + `baku1` | Tienda (vista 3D rotatoria), mazo, lanzamiento por arena (colisiones y física normales), apertura *pop-out* limpia y guardado/carga intactos. |
| **H4. Cierre** | Ajuste final de precio/cámara/audio y tests (`PlayerInputTest`, `test_repository_contract.py`) | Validación completa con `PS3_MOD_NAGA=1` y regreso limpio a vanilla con `PS3_MOD_NAGA=0`. |
