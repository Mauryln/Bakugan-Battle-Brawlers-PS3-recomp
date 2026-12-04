# Soporte NTSC-U (BLUS30356)

> **Estado:** implementación en curso en la rama `feat/ntscu-blus30356`. La
> Fase 0 (análisis del dump americano) está terminada y verificada contra
> `360-data/USA`. No edites a mano `bakugan-recomp/recompiled*/` ni
> `bakugan-recomp/spu/`; no commitees `360-data/`, `game/`, `analysis/`,
> `diagnostics/` ni artefactos de build.

## 0. Objetivo

Añadir soporte para el disco **NTSC-U `BLUS30356` v01.01** sin romper
`BLES00758` (PAL):

- El instalador acepta ISO o carpeta de cualquiera de las dos regiones.
- Se instala el ejecutable compilado para la región detectada.
- El launcher del proyecto solo ofrece los idiomas que el disco tiene.
- Partidas y trofeos usan el título correcto (`BLUS30356-…` / `BLES00758-…`).
- Un ejecutable de una región se niega a arrancar con el ELF de la otra, con
  mensaje claro en vez de ejecutar direcciones equivocadas.

**No-objetivos:** no se parchea el ELF americano para convertirlo en europeo,
no se distribuye código del juego, no se toca `PS3_INTERNAL=720`, no se cambia
el renderer ni el pipeline de audio.

## 1. Evidencia verificada (Fase 0)

Dump revisado: `360-data/USA/PS3_GAME` (2.476 ficheros, 3,82 GB extraídos;
ISO de 4.092.592.128 B). Incluye `PARAM.SFO`, `TROPDIR/NPWR00874_00`,
`USRDIR/{d00.arc, d00.bin, movie, sound, system, EBOOT.BIN, EBOOT.ELF}`.

| Comprobación | EU `BLES00758` | US `BLUS30356` |
|---|---|---|
| SHA-256 del ELF | `2bfd1732128fa58cfbc2f1c76b46f78dfc97c0ac9bc87a2f9176bf005a06aba1` | `3abd5a7dab25d154a719fd56c99f6bb7824469e0231275b0ee9f0e83dcee257c` |
| Tamaño ELF | 7.144.736 B | 7.144.736 B |
| `e_entry` / OPD / TOC | `0x692218` / `0x10230` / `0x6BF858` | idénticos |
| `.text` | `0x544234` (fin VA `0x554464`) | `0x5441C4` (fin VA `0x5543F4`) |
| Funciones detectadas | 14.247 | 14.247 |
| Imports | 14 libs / 195 NIDs | idénticos (solo cambian las VAs `stub`) |
| SPU embebidas | 5 ELF | las 5 **byte a byte idénticas** |
| Set de trofeos | `NPWR00874_00` | `NPWR00874_00` |
| `PARAM.SFO` | `VERSION 01.02`, `APP_VER 01.00`, `RESOLUTION 7` | `VERSION 01.01`, `APP_VER 01.00`, `RESOLUTION 5` |
| `sound/` | `dutch english french german italian spanish swedish` | **solo `english` y `french`** (1.157 ficheros cada uno, idénticos a EU) |
| `movie/` | 7 idiomas de intro | los mismos 7 (residuo del master; no implica soporte) |
| `d00.arc` | 1.891.525.040 B | 1.891.523.888 B (−1.152 B) |
| `d00.bin` | 330.640 B | 330.640 B (hash distinto) |

Conclusión del diff: es el mismo build. Solo hay una función recompilada
distinta y relocaciones por el cambio de tamaño.

### 1.1 Regla de direcciones (EU → US)

Verificado con `find_functions.py`, desplazamientos de bytes y comparación de
secciones y punteros:

```text
VA EU <  0x2B412C              -> misma VA
0x2B412C .. 0x2B47E0           -> función recompilada distinta; NO usar direcciones
0x2B47E0 .. 0x64C400           -> VA EU - 0x70
0x64C400 .. 0x67A3C0           -> VA EU - 0x80   (contenedor de las 5 SPU y overlays de audio)
VA EU >= 0x680000              -> misma VA
```

- La función de `0x2B412C` es `0x74` bytes más corta en US; una función
  pequeña en `0x2B47D4` es 4 bytes más larga en US; el neto de `.text` es
  `-0x70`, que es el desplazamiento desde `0x2B47E0`.
- La sección de las SPU empieza en EU `0x64C400` y en US `0x64C380`
  (`-0x80` por alineación a 0x80).
- Desde el segundo `PT_LOAD` (`0x680000`) las VA no cambian; sí cambian los
  punteros que contienen (relocalizados).
- `input_bridge.cpp:99` (`lr == 0x0017B878`), `0x002B4100` y todas las
  direcciones `< 0x2B412C` **no** se desplazan.

Ninguna dirección que usa el port cae dentro de `0x2B412C..0x2B47E0`.

### 1.2 Direcciones del port que se desplazan (−0x70)

| EU | US | Uso |
|---|---|---|
| `0x002B7458` | `0x002B73E8` | `ppu_guest_call_ct` (`stubs.cpp:692`) |
| `0x002BCF28` | `0x002BCEB8` | `ppu_guest_call_ct` (`stubs.cpp:1253`) |
| `0x002BE41C` | `0x002BE3AC` | `ppu_guest_call_ct` (`stubs.cpp:520`) |
| `0x002E3930` | `0x002E38C0` | hook pad Start (`stubs.cpp:166`) |
| `0x003FED28` | `0x003FECB8` | hook cursor (`stubs.cpp:1342`) |
| `0x0040FF88` | `0x0040FF18` | hook draw cursor (`stubs.cpp:1335`) |
| `0x004439C8` | `0x00443958` | hook arena (`stubs.cpp:1354`) |
| `0x004452A4` | `0x00445234` | hook select (`stubs.cpp:1339`) |
| `0x0047F2B4` | `0x0047F244` | hook CharaIcon (`stubs.cpp:1217`) |
| `0x004FFDB0` | `0x004FFD40` | hook portrait PAR (`stubs.cpp:228`) |
| `0x005FB2A0` | `0x005FB230` | `kNagaParamVa` |
| `0x005FE2A8` | `0x005FE238` | `kModelManionRowVa` |
| `0x005FE398` | `0x005FE328` | `kNagaModelRowVa` |
| `0x00603D0A` | `0x00603C9A` | `kNagaAudioPasVa` |
| `0x00624B64` | `0x00624AF4` | `kStoreTerrorclawVa` |
| `0x00624B8C` | `0x00624B1C` | `kStoreManionVa` |
| `0x00624BA0` | `0x00624B30` | `kStoreRavenoidVa` |
| `0x00624BB4` | `0x00624B44` | `kStoreWariusVa` |
| `0x00624C18` | `0x00624BA8` | `kStoreNagaSlotVa` |
| `0x00624C9C` | `0x00624C2C` | `kUnlockPair3Va` |
| `0x00624CA4` | `0x00624C34` | `kUnlockPair4Va` |
| `0x00624CB4` | `0x00624C44` | `kUnlockPair6Va` |
| `0x00624CBC` | `0x00624C4C` | `kUnlockPair7Va` |

Overlays de audio (SPU), desplazamiento −0x80:

| EU | US | Tamaño |
|---|---|---|
| `0x00676C80` | `0x00676C00` | `0x1FC0` (`audio_pcm`, id 6) |
| `0x00678E80` | `0x00678E00` | `0x1310` (`audio_mix`, id 7) |

Comentarios que citan datos EU y deben actualizarse si se usan como VA:
`0x005FE218` (`store_patch.h:104`) y `0x006240CC` (`store_patch.h:60`).
`0x400000` en `stubs.cpp:182` es un tope de tamaño, no una VA: **no tocar**.

### 1.3 Llamadas directas a funciones liftadas que cambian de nombre

En el lift US estas funciones se llaman `func_<VA_US>`; hay que aliasarlas:

```text
func_002E3930 -> func_002E38C0
func_003FED28 -> func_003FECB8
func_0040FF88 -> func_0040FF18
func_004439C8 -> func_00443958
func_0047F2B4 -> func_0047F244
func_004FFDB0 -> func_004FFD40
```

## 2. Arquitectura

- **Dos builds del mismo árbol de código**, seleccionados en tiempo de
  compilación (`BAKUGAN_REGION=EU|US`). Nada de un binario con dos lifts: el
  scaffold (`ppu_loader.cpp`, `ppu_hle.cpp`, `ppu_sysprx.cpp`, `d00_fs_bridge.cpp`)
  incluye `ppu_recomp.h` y se compila una vez por lift; dos lifts en un exe
  duplican scaffolds y hooks.
- **El instalador elige** el exe según `PARAM.SFO` y lo deja como
  `BakuganRecomp.exe`; el launcher no cambia de nombre de ejecutable.
- **El ELF del usuario manda**: el juego recibe el `EBOOT.elf` de su propio
  dump; nunca se empaqueta ni se parchea.
- **Idiomas por región**: EU ofrece `auto, es, en, fr, de, it, nl, sv`; US
  ofrece `auto, en, fr`.
- **Un fork permanente no**: la rama/worktree es para aislar el trabajo; el
  soporte debe volver a `test`/`main` con `-DBAKUGAN_REGION=US`.

## 3. Worktree de trabajo

El repo ya tiene dos worktrees (`ps3recomp` en `main` y
`ps3recomp-performance` en `test`). Crear el tercero para NTSC-U:

```powershell
# Requisito: el WIP actual de `test` (git status tiene ~19 ficheros modificados)
# debe estar commiteado. Un worktree nuevo NO hereda cambios sin commitear.
git status
git add -A
git commit -m "wip: estado previo a soporte NTSC-U"

git worktree add ..\ps3recomp-us -b feat/ntscu-blus30356
```

- Trabajar en `..\ps3recomp-us` (misma raíz de repo, rama propia).
- `bakugan-recomp/recompiled-us/` y `bakugan-recomp/build-us/` ya están
  cubiertos por `.gitignore` (`recompiled-*/`, `build-*/`).
- `360-data/` está ignorado: el dump US no se commitea.
- Al terminar la validación, merge de `feat/ntscu-blus30356` a `test`.

Si se prefiere no commitear el WIP: crear la rama sobre el commit que lo
incluya, o mover los cambios con `git stash` no es compatible entre
worktrees; en ese caso hacer el trabajo en el árbol actual con una rama nueva
y usar el worktree solo para comparar con EU.

## 4. Generar el lift US

`.gitignore` ignora el lift; hay que generarlo en local con el toolkit
`ps3recomp-src` (rama `test`, no resetear). `tools/pipeline.py` fue borrado,
así que los flags exactos del lift EU no están documentados: **reconstruirlos
y validarlos** antes de generar el US.

```powershell
# 1. Imports (195 NIDs, idénticos a EU salvo las VAs de los stubs)
python ps3recomp-src\tools\gen_imports.py `
  "360-data\USA\PS3_GAME\USRDIR\EBOOT.ELF" -o analysis\us\imports.json

# 2. Validar el comando regenerando el lift EU en un directorio temporal y
#    comparando contra bakugan-recomp/recompiled/ (mismo número de funciones,
#    mismos nombres, spot-check de funciones).
python ps3recomp-src\tools\ppu_lifter.py "game\PS3_GAME\USRDIR\EBOOT.elf" `
  -o analysis\lift_eu_check --hle-stubs analysis\eu\imports.json `
  --source-name ppu_recomp.cpp --code-end 0x554464 -j 8

# 3. Lift US (mismo comando, code-end del US)
python ps3recomp-src\tools\ppu_lifter.py `
  "360-data\USA\PS3_GAME\USRDIR\EBOOT.ELF" `
  -o bakugan-recomp\recompiled-us `
  --hle-stubs analysis\us\imports.json `
  --source-name ppu_recomp.cpp --code-end 0x5543F4 -j 8
```

- `--header-name` por defecto `ppu_recomp.h`; no cambiarlo (el scaffold lo
  incluye por nombre).
- `ppu_hle_nids.cpp`: copiar el de `recompiled/` a `recompiled-us/` (la tabla
  NID→handler no depende de las VAs y los imports son idénticos) o dejar que
  CMake genere la canónica. Verificar que `CMakeLists.txt` no mezcle ambos.
- **SPU: reutilizar `bakugan-recomp/spu/`**. Las 5 imágenes son idénticas por
  SHA-256; el registro es por fingerprint de contenido, no por offset. Los
  nombres `spu_0000_at_0063C400` son etiquetas del offset EU y no afectan.
- **Overlays de audio**: `spu_audio_overlays.c` (generado, no editar a mano)
  registra las regiones EU `0x676C80`/`0x678E80`. Añadir en `main.cpp`, antes de
  `ppu_run`, dos llamadas con `port_va()`:

```cpp
extern "C" void spu_overlay_register_region(uint32_t va, uint32_t size, int image_id);
spu_overlay_register_region(bakugan::port_va(0x00676C80u), 0x1FC0u, 6);
spu_overlay_register_region(bakugan::port_va(0x00678E80u), 0x1310u, 7);
```

(En EU `port_va` es identidad: registrar dos veces la misma región es inocuo.
Verificar que `spu_overlay_register_region` sea idempotente; si no, envolver
en `#if BAKUGAN_REGION_IS_NTSCU`.)

## 5. Capa de región en el port

Nuevo `bakugan-recomp/port_region.h`:

```cpp
#pragma once
#include <cstdint>

#if defined(BAKUGAN_NTSCU)
#  define BAKUGAN_REGION_IS_NTSCU 1
#  define BAKUGAN_TITLE_ID "BLUS30356"
#else
#  define BAKUGAN_REGION_IS_NTSCU 0
#  define BAKUGAN_TITLE_ID "BLES00758"
#endif

namespace bakugan {
/* VA del ELF EU -> VA del ELF de la región compilada. Regla verificada en
 * docs/NTSCU_BLUS30356.md: solo hay un build distinto (función 0x2B412C) y
 * relocaciones; 0x2B412C..0x2B47E0 no se referencia desde el port. */
constexpr uint32_t port_va(uint32_t eu) {
#if BAKUGAN_REGION_IS_NTSCU
    if (eu < 0x2B412Cu) return eu;
    if (eu < 0x2B47E0u) return eu;          /* no usar: función recompilada */
    if (eu < 0x64C400u) return eu - 0x70u;
    if (eu < 0x67A3C0u) return eu - 0x80u;
#endif
    return eu;
}
} // namespace bakugan
```

Tareas:

1. Incluir `port_region.h` **después** de `ppu_recomp.h` en `stubs.cpp`,
   `input_bridge.cpp` y `main.cpp`.
2. Envolver con `bakugan::port_va(...)` los 10 literales de código y las 13
   VAs de datos de §1.2 (o todos los `ppu_register_function`/`ppu_guest_call*`
   del port: es idempotente fuera de la zona desplazada).
3. Aliases de las 6 funciones de §1.3, solo en US:

```cpp
#if BAKUGAN_REGION_IS_NTSCU
#  define func_002E3930 func_002E38C0
#  define func_003FED28 func_003FECB8
#  define func_0040FF88 func_0040FF18
#  define func_004439C8 func_00443958
#  define func_0047F2B4 func_0047F244
#  define func_004FFDB0 func_004FFD40
#endif
```

4. `store_patch.h`: pasar las 13 VAs de datos y los punteros de las reglas
   (`kUnlockPair3/4/6/7Va`) por `port_va()`. Las reglas `kVanillaRule*`
   contienen esos punteros; con `constexpr` se construyen por región. Las VAs
   `kUnlockRule3/4/6/7Va` (≥ `0x680000`) no cambian.
5. `main.cpp`:
   - `PS3_SAVEDATA_HIDE_LOAD`: dejar de fijar `BLES00758-PLAYER-DATA-00` a
     mano; tras `cellGame_init_from_paramsfo`, construir
     `"<cellGame_get_title_id()>-PLAYER-DATA-00"` (o `BAKUGAN_TITLE_ID` como
     respaldo) con `_putenv_s`.
   - Guard de región: tras `ppu_load_elf`, escanear el ELF cargado (7 MB) por
     `BAKUGAN_TITLE_ID`; si no aparece, imprimir error claro y salir. El ELF
     contiene el título embebido (`BLES00758` en EU, `BLUS30356` en US), así
     que el escaneo distingue regiones aunque el tamaño de fichero coincida.
   - `PS3_LANG`: en US, si `cfg.language == auto`, fijar `fr` si el UI de
     Windows es francés y `en` en cualquier otro caso; si `cfg.language` no es
     `en`/`fr`, forzar `en`. En EU, sin cambios.
6. `trophy_integration.cpp`: **sin cambios**; ambos discos usan `NPWR00874_00`
   (verificado en el SFO y en el ELF). Opcional: derivar el set de
   `NPWR…` del SFO para el futuro.
7. `input_bridge.cpp`: `0x0017B878` y `0x002A74E0` no se desplazan. No tocar.

## 6. Build

`CMakeLists.txt`:

```cmake
set(BAKUGAN_REGION "EU" CACHE STRING "Región del lift: EU (BLES00758) o US (BLUS30356)")
set_property(CACHE BAKUGAN_REGION PROPERTY STRINGS EU US)
if(BAKUGAN_REGION STREQUAL "US")
    target_compile_definitions(${PROJECT_NAME} PRIVATE BAKUGAN_NTSCU=1)
    set_target_properties(${PROJECT_NAME} PROPERTIES OUTPUT_NAME "BakuganRecomp-US")
elseif(BAKUGAN_REGION STREQUAL "EU")
    set_target_properties(${PROJECT_NAME} PROPERTIES OUTPUT_NAME "BakuganRecomp")
else()
    message(FATAL_ERROR "BAKUGAN_REGION debe ser EU o US")
endif()
```

Comandos (Release `/O2`, clang-cl, Ninja; ver README para el entorno MSVC):

```powershell
# EU (sin cambios)
cmake -B bakugan-recomp\build -G Ninja -DCMAKE_BUILD_TYPE=Release `
  -DPS3RECOMP_DIR=...\ps3recomp-src `
  -DRECOMP_DIR=...\bakugan-recomp\recompiled `
  -DBAKUGAN_REGION=EU

# US
cmake -B bakugan-recomp\build-us -G Ninja -DCMAKE_BUILD_TYPE=Release `
  -DPS3RECOMP_DIR=...\ps3recomp-src `
  -DRECOMP_DIR=...\bakugan-recomp\recompiled-us `
  -DSPU_DIR=...\bakugan-recomp\spu `
  -DBAKUGAN_REGION=US
```

- No usar `PORT_SPU_INPUTS` salvo que se quiera regenerar las tablas SPU;
  las imágenes ya son idénticas.
- Comparar rendimiento solo entre Release `/O2`.
- Documentar ambos comandos en `README.md` y `CONTRIBUTING.md`; `config.toml`
  es documentación: añadir una sección `[game.us]` o un `config.us.toml`.

## 7. Instalador

Archivo: `installer/Installer.cs`, script `installer/build.ps1`.

1. Sustituir `HasExpectedTitleId` por un lector que devuelva el título:

```csharp
internal enum GameRegion { Europe, NorthAmerica }
internal static GameRegion? ReadRegion(string ps3GameDir);
```

Aceptar `BLES00758` y `BLUS30356`; mensajes sin “European” fijo.
2. `PrepareGameData` y `InstallGameFromSource`: aceptar ambas regiones; el
   error “Wrong game edition” debe nombrar los dos seriales.
3. Payload: `installer/build.ps1` copia `BakuganRecomp.exe` (EU) desde
   `build/` y `BakuganRecomp-US.exe` desde `build-us/`. En `InstallFiles`,
   tras copiar el payload y tras instalar/reutilizar los datos, leer el
   `PARAM.SFO` instalado y, si es US, copiar `BakuganRecomp-US.exe` sobre
   `BakuganRecomp.exe`; borrar el exe sobrante. Escribir `region.ini`
   (`region=us|eu`) en la raíz de instalación para el launcher.
   - Caso `reuseGame`: leer el SFO ya instalado y hacer la misma selección.
   - Caso `--prepare` (RecompLauncher): escribir `region.ini`; el arranque
     (`payload/BakuganLauncher.exe --play`) elige el exe regional de `payload`.
4. `recomplauncher.json`:
   - `check.ids`: `["BLES00758", "BLUS30356"]`.
   - `label` sin “European”.
   - `exit_codes.1`: mencionar ambas regiones.
   - `start.program`: `["payload/BakuganLauncher.exe", "BakuganLauncher.exe"]`
     con `args: ["--play", "--game", "{data}/game", "--data", "{data}"]`
     (arranca el ejecutable de la región tras `prepare`).
5. `installer/README.txt`, `docs/INSTALLER.md`: ambas regiones.
6. `tools/linux/AppRun`: aceptar ambos seriales y elegir el binario; sus
   mensajes dicen `BLES00758`.

## 8. Launcher e idiomas

Archivo: `bakugan-recomp/launcher.cpp` y `player_config.cpp`.

Región en el launcher: leer `region.ini` de la raíz de instalación; si no
existe, leer `game/PS3_GAME/PARAM.SFO` (parsear `TITLE_ID`). Sin dependencias
nuevas.

Listas:

```cpp
const wchar_t *languages_eu[] = {L"auto", L"es", L"en", L"fr", L"de", L"it", L"nl", L"sv"};
const wchar_t *languages_us[] = {L"auto", L"en", L"fr"};
```

- `combo(ID_LANG, ...)` con los textos correspondientes: US
  `Automático / English / Français`; EU como ahora.
- `config.language = languages[index(ID_LANG, count)]` con `count` de la
  región; `index()` no debe asumir 8.
- `player_config.cpp`: la lista de `choose(L"Player", L"Language", …)` también
  depende de la región; un `player.ini` con `es` en US debe caer a `auto`
  (y `main.cpp` resolverá `auto` a `en`/`fr`).
- `main.cpp`: clamp de `PS3_LANG` descrito en §5.
- La celda de idioma del launcher (`label`) puede mantener el texto actual.

`recomplauncher.json` mantiene las 7 opciones (el esquema no permite listas
por región); el build US las recorta en `player_config`/`main`. Documentarlo
en `docs/LAUNCHER.md`.

## 9. Documentación

- `README.md` / `README.es.md`: quitar “European” como requisito único; citar
  `BLES00758` y `BLUS30356`; corregir el serial erróneo `BLUS30409` (es
  *Cabela's Outdoor Adventures*) por `BLUS30356`.
- `docs/INSTALLER.md`, `docs/RELEASE_*`: mismas correcciones.
- `docs/PROJECT_GUIDE.md`: añadir la regla de direcciones y la sección de
  región; dejar claro que los lifts son locales.
- `docs/NTSCU_BLUS30356.md`: este documento.
- `CREDITS.md` / `.recomp.json`: mencionar la variante NTSC-U (`notes`), sin
  inventar campos no soportados por el esquema.

## 10. Validación

Comandos de repositorio:

```powershell
python -m compileall -q tools
python tools\test_repository_contract.py
# Añadir caso US al fixture de tools/tests/installer_upgrade_test.cs
```

Matriz de aceptación (en el escritorio real del usuario, ventana visible; no
en WinSta0):

1. Instalar con la carpeta US (`360-data/USA/PS3_GAME`) → se instala
   `BakuganRecomp.exe` US, `region.ini=us`, launcher con `auto/en/fr`.
2. Arrancar: menú → cinemática con imagen **y** audio → HUD de batalla,
   cartas, sombras y efectos.
3. Guardar: aparece `BLUS30356-PLAYER-DATA-00`; cargar funciona; el selector
   oculta el stub `-00` vacío.
4. Trofeo: desbloquear uno y comprobar `NPWR00874` (mismo set que EU).
5. `PERF=1`: ~1.750 draws en batalla; sin `[GPUV]`; FPS comparable a EU.
6. Instalar EU sigue funcionando (regresión) y muestra los 7 idiomas.
7. Guard cruzado: exe EU con dump US (y viceversa) → error claro, sin crash.
8. Audio: cinemáticas y voces en inglés y francés; sin silencios ni canales
   bloqueados (los overlays SPU son el punto delicado).

Para comparar rendimiento, mismas condiciones y Release `/O2`; no comparar
contra builds Debug.

## 11. Riesgos y mitigaciones

| Riesgo | Impacto | Mitigación |
|---|---|---|
| Overlays SPU de audio mal registrados | voces/silencio | re-registrar con `port_va`, validar cinemática y batalla |
| Función `0x2B412C` distinta | escena concreta | se lifta del ELF US; no está hookeada; probar las escenas que la usan |
| Tabla de datos −0x20 / constantes −2 | ninguna en el port | el lift US ya la trae; no hay VAs del port ahí |
| `d00.arc`/`d00.bin` distintos | solo mods (Naga/retratos) | el mod Naga es opcional; si se quiere, recalcular hashes/offsets del D00 US |
| Idiomas del launcher | menús/voces ausentes | limitar a EN/FR y clamp de `PS3_LANG` |
| Otra revisión US (`01.00`, parche PKG) | direcciones distintas | el guard por título no distingue revisión; documentar que el soporte es para el ELF `3abd…` y pedir hash si falla |
| `pipeline.py` borrado | lift no reproducible | dejar un `tools/build_region_lift.ps1` con los comandos y validar regenerando EU |
| Instalador elige mal el exe | crash | selección por `PARAM.SFO` + guard en runtime + test de instalación US/EU |

## 12. Commits previstos

1. `tools: add reproducible per-region lift script` (+ `analysis/` ignorado).
2. `port: add region layer for BLUS30356` (header, `port_va`, aliases,
   store patch, savedata, guard; EU sin cambios funcionales).
3. `build: add BAKUGAN_REGION and US target`.
4. `installer: accept BLUS30356 and select the regional executable`.
5. `launcher: region-aware game languages` (US: auto/en/fr).
6. `docs: document NTSC-U support` (este documento + README/INSTALLER).
7. `tests: cover US title id in installer and config`.

No commitear lifts, `360-data/`, `analysis/`, `build-us/` ni capturas.

## Apéndice A. Comprobaciones rápidas

```powershell
# Los dos ELF
(Get-FileHash 'game\PS3_GAME\USRDIR\EBOOT.elf' -Algorithm SHA256).Hash
(Get-FileHash '360-data\USA\PS3_GAME\USRDIR\EBOOT.ELF' -Algorithm SHA256).Hash

# Título y versión US
# PARAM.SFO: TITLE_ID=BLUS30356, VERSION=01.01, APP_VER=01.00,
#            NP_COMMUNICATION_ID=NPWR00874_00, RESOLUTION=5

# Idiomas realmente presentes en el disco US
Get-ChildItem '360-data\USA\PS3_GAME\USRDIR\sound' -Directory
# -> english, french

# Trofeos
Get-ChildItem '360-data\USA\PS3_GAME\TROPDIR' -Recurse
# -> NPWR00874_00\TROPHY.TRP
```

## Apéndice B. Por qué no se parchea el ELF US a EU

- No es solo un desplazamiento: `0x2B412C` tiene código distinto (US es 0x74
  bytes más corta y otra función compensa 4). Un parche US→EU tendría que
  incluir bytes del binario europeo, que el proyecto no distribuye.
- El lift EU es C++ compilado con VAs EU; no se puede reapuntar en runtime.
- Reubicar el ELF US a las VAs EU exige reenlazar un binario stripped con
  ramas absolutas, OPD, vtables y offsets TOC: inviable y sin garantías.
- Lo correcto y barato es compilar el ELF US con el toolkit (segundo lift) y
  seleccionar en el instalador.
