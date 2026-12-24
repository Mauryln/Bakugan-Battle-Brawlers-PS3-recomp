# Guía de desarrollo con RecompStore / RecompLauncher

A partir de esta integración, los desarrollos de **Bakugan: Battle Brawlers — PS3 Recomp** relacionados con arranque, configuración, almacenamiento de datos, empaquetado y releases siguen los estándares oficiales de **RecompStore / RecompLauncher**.

## Referencias oficiales

- Repositorio oficial: https://github.com/elripalda/RecompLauncher
- Checklist de integración: `docs/ADD-SUPPORT.md` (`https://github.com/elripalda/RecompLauncher/blob/main/docs/ADD-SUPPORT.md`)
- Guía completa y *Recomp Standards*: `docs/DEVELOPERS.md` (`https://github.com/elripalda/RecompLauncher/blob/main/docs/DEVELOPERS.md`)
- Entradas con nombre (*Easy Setup*): `docs/SETUP-INPUTS.md`
- Esquema JSON oficial: `https://recomplauncher.com/schema/recomplauncher.json`
- Página del juego en el catálogo: `https://recomplauncher.com/game/bakugan-battle-brawlers-ps3-recomp`
- Perfil Verified Developer en RecompStore: `https://recompstore.com/dev/mauryln`

## Reglas obligatorias para futuros cambios

1. **Mantener `recomplauncher.json` sincronizado con el código**
   - El manifiesto vive en la raíz del repositorio (`recomplauncher.json`) y usa `"format": 1` con `"inputs"` (nunca el campo deprecado `"game"`).
   - Cualquier ajuste nuevo, renombrado o eliminado en `bakugan-recomp/player_config.cpp` (`player.ini`), nuevo argumento CLI, código de salida o requisito del sistema debe reflejarse en `recomplauncher.json`.
   - No inventar hashes ni tamaños para `dumps`: solo añadir valores verificados (para PS3, Redump publica hashes de imágenes cifradas; los dumps descifrados se verifican mediante `check.ids: ["BLES00758", "BLUS30356"]`).

2. **Aislamiento total de datos bajo `RECOMPLAUNCHER_DATA` (`{data}`)**
   - Cuando `RECOMPLAUNCHER_DATA` está definida (o se pasa `--data <ruta>`), todo lo que escribe el juego debe quedar dentro de `{data}`:
     - Configuración: `{data}/player.ini` (en UTF-8 sin BOM UTF-16LE para que el editor INI de RecompLauncher pueda leerlo y modificarlo).
     - Partidas guardadas: `{data}/dev_hdd0/home/00000001/savedata`.
     - Trofeos PS3: `{data}/trophies/NPWR00874.json`.
     - Caché de shaders: `{data}/cache/shadercache` (excluida automáticamente de backups y cloud saves).
     - Datos preparados del disco: `{data}/game/PS3_GAME/...`.
     - Logs: `{data}/`.
   - Cuando `RECOMPLAUNCHER_DATA` no está definida, el juego y `BakuganLauncher.exe` deben conservar sin cambios el comportamiento standalone actual (`%LOCALAPPDATA%\BakuganRecomp`).
   - Al preparar la caché de un perfil por primera vez, el runtime copia los archivos de shaders y pipelines que falten desde la caché standalone del mismo equipo. El backend valida su formato y compatibilidad. El marcador de importación vive en `{data}/cache` para que borrar `shadercache` permita regenerarla desde cero.

3. **Interfaz CLI y paso de preparación sin ventana (`prepare`)**
   - Todos los cambios de integración son **opt-in**: sin los argumentos del lanzador, `BakuganRecomp.exe`, `BakuganLauncher.exe` y `BakuganSetup.exe` deben comportarse igual que siempre.
   - `BakuganRecomp.exe` acepta `--game <ruta>` (archivo `EBOOT.elf` o carpeta con `PS3_GAME`) y `--data <ruta>`.
   - `BakuganSetup.exe --prepare --game=<ruta> --data=<ruta>` se ejecuta sin ventana, emite progreso con `progress 0.xx <texto>` usando punto decimal (`InvariantCulture`), valida `BLES00758`/`BLUS30356` en `PARAM.SFO`, mantiene idempotencia mediante `.prepared-version`, escribe `region.ini` y deja que el launcher elija el ejecutable regional (no copia binarios a `{data}`), y soporta `keeps_copy: true` cuando RecompLauncher omite `--game` al actualizar.
   - `start.program` y `prepare.program` listan primero el AppImage de Linux y después `payload/BakuganLauncher.exe`/`BakuganSetup.exe`; así el mismo manifiesto sirve en Windows y Linux. Los placeholders no se expanden en `start.program`.
   - `AppRun` implementa `--prepare`, `--game=`, `--data=`, `--hd-textures*` y `--play` con `--data`: prepara los datos sin ventana, escribe `.prepared-version` y `region.ini` en `{data}`, y arranca `BakuganLauncher.exe --play --game Z:… --data Z:…` bajo Proton para elegir el ejecutable regional. Sin esos flags conserva el flujo standalone (zenity y `~/.local/share/BakuganRecomp`).
   - `system.linux` declara glibc 2.35 y Vulkan 1.3; el AppImage lleva `recomplauncher.json` en la raíz del AppDir.
   - `prepare.done` exige `EBOOT.elf`, `PARAM.SFO` y el marcador `.prepared-version`, que se escribe después de terminar la copia.
   - Respetar las variables de entorno del lanzador (`RECOMPLAUNCHER=1`, `RECOMPLAUNCHER_DATA`, `RECOMPLAUNCHER_MODE`, `RECOMPLAUNCHER_PAD`).

4. **Sin auto-actualizadores bajo RecompLauncher**
   - Si en el futuro se introduce cualquier comprobación de actualizaciones o descarga automática, debe permanecer completamente desactivada cuando `RECOMPLAUNCHER=1`.

5. **Empaquetado y releases limpias**
   - `installer/package-release.ps1` incluye obligatoriamente `recomplauncher.json` en la raíz del `.zip` de Windows (junto a `BakuganSetup.exe` y `payload/`).
   - Si se genera un AppImage de Linux fuera del repositorio, debe incrustar `recomplauncher.json` en la raíz del `AppDir` (`/recomplauncher.json`) y no escribir bajo `{install}/usr/`.
   - Seguir el principio de no etiquetar nuevas releases en GitHub por cambios que solo afectan documentación o CI, ya que cada release dispara descargas y re-ejecución del paso `prepare` en los jugadores.

6. **Pack HD opcional (mod separado)**
   - El pack de texturas **nunca** vive en este repositorio ni en sus releases. Se publica en el repositorio de mods <https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods> (`release hd-textures-1.0`, asset `bakugan-hd-textures-1.0.zip`), generado por el jugador desde su propia copia.
   - `recomplauncher.json` lo ofrece como tick opcional de `prepare.options` (`id: hd_textures`) con `--hd-textures=<url>`, `--hd-textures-sha256=<hash>` y `--hd-textures-dir={data}/mods/hd_textures`; `BakuganSetup.exe` lo descarga, verifica el SHA-256 y lo extrae ahí.
   - `folders.recompdata` (`{data}`) es la base única para este pack y los mods futuros (`{data}/mods`). `Graphics/HDTextures` en `player.ini` (setting "HD texture pack") lo activa o desactiva sin borrar archivos; `0` fuerza `PS3_HD_TEX=0`. El runtime lo encuentra por `RECOMPLAUNCHER_DATA` (`{data}/mods/hd_textures`), sin variables de entorno.
   - `AppRun` descarga y extrae el mismo pack en Linux dentro de `--prepare`, con la misma verificación SHA-256 y el mismo comportamiento opcional: un fallo de red avisa y termina con código 0. Debe copiar **todos** los archivos del pack (`.dds`, `.hdp` localizados y `manifest.json`), no solo los `.dds`.
   - La banda sonora DS (`ds_music`, release `ds-music-1.0`) se ofrece también en Linux desde `prepare.options`: `AppRun` acepta `--ds-music`, `--ds-music-sha256` y `--ds-music-dir`, descarga el zip, verifica el SHA-256 y copia todos los `.PAST` en `{data}/mods/ds_music`; el ajuste `Audio/DsMusic` la activa o desactiva.
   - El manifiesto declara `"mods": false`: los mods del juego los gestionan el launcher nativo y `prepare.options` dentro de `{data}/mods`; RecompLauncher no debe añadir su propia pestaña ni carpeta de mods.
   - Las acciones "Mods folder" (`open: recompdata/mods`) y "HD textures" (`clear: recompdata/mods/hd_textures`) permiten abrirlo o eliminarlo desde el lanzador. `clear` exige carpeta/subcarpeta resoluble. Un fallo de red no rompe el setup: el paso es opcional y el resto continúa con código 0.
   - El alcance distribuido es el set validado (escenarios, HUD y efectos). Personajes, ropa y cartas quedan fuera: sus shaders no toleran el cambio y generan artefactos.

## Validación antes de cada release

1. Validar `recomplauncher.json` contra `recomplauncher.schema.json` (Draft-07).
2. Compilar el port (`BakuganRecomp.exe`, `BakuganLauncher.exe`) y el instalador (`installer/build.ps1`).
3. Ejecutar `PlayerInputTest.exe`, `tools/tests/installer_upgrade_test.cs`, `python -m compileall -q tools` y `python tools/test_repository_contract.py`.
4. Probar el paquete descomprimido en RecompLauncher mediante **Settings → Developers → Developer tools → Add a build** comprobando que no haya errores (rojo) ni advertencias (amarillo) y que el juego arranque y guarde correctamente tanto dentro como fuera de RecompLauncher.

## Trofeos de PS3

El juego guarda el progreso en `trophies/NPWR00874.json` bajo la misma raíz de
datos que las partidas. Cada desbloqueo se guarda en el momento. RecompLauncher
recibe el ID por el canal local `RL_SESSION`. Los trofeos que ya constaban en
el JSON se envían como anteriores a la sesión.

La lista pública de logros se configura en **Developer Hub → PC recomps →
Achievements**. El manifiesto declara el JSON de progreso en `saves` para
incluirlo en los respaldos. Genera la lista de catálogo desde tu propio disco
(`BLES00758` o `BLUS30356`; ambos usan el set `NPWR00874`) desde la raíz del repo.

```powershell
python tools/build_recomp_trophies.py game/PS3_GAME/TROPDIR/NPWR00874_00/TROPHY.TRP diagnostics/recomp-achievements.json
```

El JSON de catálogo contiene 56 logros. RecompLauncher calcula **Mastered**
al completar la lista, y el juego registra el platino en su progreso local.
Verifica la lista en el Developer Hub antes de publicar. Para comprobar el
canal sin iniciar el juego, compila `PlayerTrophyTest` y ejecuta
`python tools/test_player_trophies.py`.
