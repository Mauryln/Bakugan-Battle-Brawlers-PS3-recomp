# Investigación: Hal G y Naga (issue #22)

Fecha: 2026-12-20 · Alcance: solo lectura sobre `game/PS3_GAME/USRDIR/D00.BIN` (5.557 entradas) y `EBOOT.elf` PAL (`BLES00758`).

## 1. Hallazgo clave sobre Hal G (`18_Hal_G`)

Hal G es un **personaje humano (brawler de historia)**, no un Bakugan. Su modelo 3D existe para escenas cinematográficas, pero **no** dispone de animaciones ni metadatos de combate en el disco.

### Inventario en `D00.BIN`

| Índice PAA | Ruta | Tamaño (bytes) | Estado |
| ---: | --- | ---: | --- |
| 955 | `player/18_Hal_G_1.bin` | 64 | Cabecera/stub |
| 956 | `player/18_Hal_G_2.bin` | 766.608 | Modelo 3D completo |
| 957 | `player/18_Hal_G_H_2.bin` | 766.608 | Modelo 3D HD completo |
| 3389 | `player/motion/story/MEV_000_18_HAL_G.bin` | 463.280 | Animación de escena |
| 3429 | `player/motion/story/MEV_019_18_HAL_G.bin` | 320.688 | Animación de escena |
| 3460 | `player/motion/story/MEV_025_18_HAL_G.bin` | 189.584 | Animación de escena |
| 5477 | `player/motion/story/18_Hal_G.bin` | 256 | Stub vacío (vs 243.776 B en Marduk) |

### Comparación frente a un brawler jugable (`17_Marduk`)

| Recurso | `17_Marduk` | `18_Hal_G` |
| --- | --- | --- |
| Modelo 3D (`player/*_2.bin`, `*_H_2.bin`) | Presente (559 KB) | Presente (766 KB) |
| Animaciones de combate (`player/motion/XX/*.bin`) | 31 archivos | **0 archivos** |
| Animaciones faciales (`MoAni/player/XX/*.pen`) | 20 archivos | **0 archivos** |
| Animación de menú (`MENU_XX.bin`) | Presente (564 KB) | **Ausente** |
| Scripts de diálogo (`talk_script/*`) | 5 archivos | **0 archivos** |

> [!NOTE]
> Las entradas `texture/bakugan/18_{FI,WA,EA,LI,DA,WI}.bin` (índices 3724–3729) corresponden al **Bakugan** con ID 18, no a Hal G.

## 2. Estado de Naga (`66_Naga`)

Naga sí está presente en `D00.BIN` (índices 811–816 para modelos `66_Naga_FI_*`, 985–986 para `story_bg/naga_dimension_*`, 3477/3496/5397 para escenas `MEV_*_66_NAGA_*`).

En la rama `test` **ya existe un mod jugable de Naga**:

- `bakugan-recomp/store_patch.h` (`apply_naga_store_patch`): especie `66`, slot `38` de tienda, Darkus, `500 BP`, `470 G`.
- Variantes Silent Naga y White Naga documentadas en [WHITE_NAGA_MOD.md](WHITE_NAGA_MOD.md) con generador `tools/build_white_naga_assets.py` y lanzador `tools/play_naga.ps1`.

## 3. Propuesta técnica (sin implementar)

1. **Hal G jugable como brawler:** viable solo reutilizando (retarget) el esqueleto/animaciones de combate de otro brawler (p. ej. `17_Marduk`) mediante un overlay de `D00` en `player/motion/18_Hal_G/`, más retratos y ranura de selector en `CCharaSelectTask`. No se recomienda usar el parche de tienda de Bakugan porque Hal G no es un Bakugan.
2. **Historia nueva y jefe final:** no existen datos de guion, diálogos ni lógica de jefe para Hal G en el disco. Requeriría diseñar nuevos `talk_script`, secuencias de eventos y IA de combate desde cero. **Pendiente de aprobación explícita del usuario antes de empezar.**
