# Bakugan: Battle Brawlers — port nativo (ps3recomp)

Port de **Bakugan: Battle Brawlers** (`BLES00758` PAL / `BLUS30356` NTSC-U) a Windows x64 mediante
recompilación estática del código PPU y SPU de PS3 con
[ps3recomp](https://github.com/sp00nznet/ps3recomp).

El ejecutable resultante es un programa nativo: no hay emulador ni intérprete en
tiempo de ejecución. Este directorio **no contiene código del juego**: el
código en `recompiled/` y `spu/` se genera con las herramientas del toolkit a partir
de tu propio disco.

## Ficheros

| Fichero | Qué es |
|---|---|
| `main.cpp` | Runner: reserva el VM invitado de 4 GB, carga `EBOOT.elf`, registra la tabla de funciones y los handlers HLE, arranca el reloj de frames (vblank/flip sintéticos) y despacha el OPD de entrada. D3D12 en Windows. |
| `stubs.cpp` | Lo específico del juego: overrides de NIDs, parches, carga de PRX. Empieza vacío. |
| `config.toml` | Documentación de la configuración del port (el build no lo lee; los backends se eligen en `main.cpp` y el runtime se ajusta con variables de entorno). |
| `CMakeLists.txt` | Enlaza el lift + la tabla HLE + el scaffold del toolkit (`runtime/ppu/*`, `ps3recomp_runtime`). |
| `recompiled/` | Salida del lifter PPU y `ppu_hle_nids.cpp` (generado). |
| `spu/` | Imágenes SPU levantadas + `spu_workloads.c` (generado). |

## Compilar y ejecutar

Desde la raíz del repositorio, con una build Release ya configurada:

```powershell
.\.venv\Scripts\ninja.exe -C bakugan-recomp\build
.\BakuganBrawlers.cmd
```

Se necesita clang-cl, el SDK de Windows, el toolkit y los lifts generados desde
el dump propio. `cl` no admite las extensiones que requiere el port.
Ver la guía paso a paso en [docs/BUILD_FROM_SOURCE.md](../docs/BUILD_FROM_SOURCE.md).
Los antiguos `tools/build.py` y `tools/pipeline.py` ya no existen.

### Variante NTSC-U (`BLUS30356`)

El disco americano es el mismo build con un desplazamiento de `0x70`; se compila
aparte, sin tocar el lift PAL:

```powershell
cmake -S bakugan-recomp -B bakugan-recomp\build-us -G Ninja -DCMAKE_BUILD_TYPE=Release `
  -DCMAKE_C_COMPILER="...\clang-cl.exe" -DCMAKE_CXX_COMPILER="...\clang-cl.exe" `
  -DRECOMP_DIR="$PWD\bakugan-recomp\recompiled-us" `
  -DSPU_DIR="$PWD\bakugan-recomp\spu" -DBAKUGAN_REGION=US
ninja -C bakugan-recomp\build-us
```

El resultado es `BakuganRecomp-US.exe`. El instalador detecta el serial en
`PARAM.SFO` y lo instala como `BakuganRecomp.exe`; el guard del ejecutable
rechaza el ELF de la otra región. Los comandos del lift y la tabla de
direcciones están en [docs/NTSCU_BLUS30356.md](../docs/NTSCU_BLUS30356.md).

## Estado

Ver la [guía vigente](../docs/PROJECT_GUIDE.md) y los
[defectos y validaciones](../docs/DEFECTOS_Y_INSTALADOR.md).
