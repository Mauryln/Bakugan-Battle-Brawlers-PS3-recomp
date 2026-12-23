# Pack HD de texturas (IA + BC7)

Este documento describe la única vía que **añade detalle real** a la imagen: sustituir
las texturas del juego por versiones ampliadas offline con un modelo de IA y
recomprimidas a BC7. Los trabajos A/B/C/D del backend arreglan muestreo; ninguno
inventa texels.

El pack se genera a partir del dump del usuario y **no se commitea** (`diagnostics/`,
`textures/` y `assets/hd_textures/` están fuera del repositorio). Las herramientas
externas (`realesrgan-ncnn-vulkan`, `texconv`) tampoco se versionan.

Cadena completa:

```
juego (BAKUGAN_DUMP_TEX=1) -> diagnostics/hd_dump/*.png + manifest.tsv
  -> tools/hd_pack_select.py -> textures/hd/whitelist.tsv
  -> upscale IA 2x (+ alfa por Lanczos) -> build/hd_up/*.png
  -> texconv BC7 -> assets/hd_textures/*.dds
  -> juego (PS3_HD_TEX=2)
```

Los parches del backend que implementan esto son `0115-d3d12-hd-texture-dump.patch`
(H0), `0116-d3d12-hd-texture-pack.patch` (H4), `0117` (manifiesto por sesión) y
`0118` (redimensionado del staging de texturas).

## Alcance del pack y distribución

La próxima selección se centrará en **textos y arte 2D cuya nitidez depende de
la textura de origen**, como los retratos del HUD y los iconos. La resolución
interna se encarga de la geometría y de los pases que el juego puede volver a
renderizar con más píxeles.

La selección local de la 1.5.2.5 (`tools/hd_pack_final.tsv`) incluye 75 texturas
de escenarios, HUD y efectos, con el atlas de retratos de combate ampliado a
2048×2048. El zip publicado de la versión 1.0 contiene 74 texturas.

Distribución: **el pack no se distribuye desde este repositorio**. Los DDS son
obra derivada de los assets del juego y cada usuario debe generarlos de su propio
dump. El repositorio incluye las herramientas y la lista; el zip generado se
publica como mod opcional en el repositorio separado
<https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods> (release
`hd-textures-2.0`, asset `bakugan-hd-textures-2.0.zip`).

Integración con RecompLauncher (`recomplauncher.json`):

- tick opcional del setup (`prepare.options`, `id: hd_textures`) que descarga el
  zip del repo de mods, verifica SHA-256 y lo extrae en `{data}/mods/hd_textures`;
- `folders.recompdata` (`{data}`) expone `{data}/mods` para este pack y los mods
  futuros, con acciones "Mods folder" (`open: recompdata/mods`) y "HD textures"
  (`clear: recompdata/mods/hd_textures`);
- ajuste "HD texture pack" (`Graphics/HDTextures`) para activarlo o apagarlo.

Sin RecompLauncher, `BakuganLauncher.exe` ofrece lo mismo en "Pantalla y
gráficos": la casilla "Texturas HD" y el botón "Instalar", que delega en el
`BakuganSetup.exe` contiguo (`--hd-textures-dir`) y extrae en
`%LOCALAPPDATA%\BakuganRecomp\mods\hd_textures`, junto a partidas y ajustes. El
mismo botón pasa a "Quitar" cuando el pack está instalado; al instalar se borra
la copia antigua de `assets\hd_textures`. Si el setup no está, abre la página del
release.

El runtime busca el pack, por este orden, en `BAKUGAN_HD_TEXTURES_DIR`,
`%LOCALAPPDATA%\BakuganRecomp\mods\hd_textures` (o `{data}/mods/hd_textures` con
`RECOMPLAUNCHER_DATA`), `{data}/hd_textures` (instalaciones anteriores),
`assets\hd_textures` junto al ejecutable y el directorio de trabajo. También
fusiona `mods\<mod>\hd_textures` de cada mod instalado para que aporte sus
propios deltas HDP sin contaminar el pack vanilla.

Herramientas:

- `tools/hd_pack_select.py` — del dump a la whitelist.
- `tools/hd_pack_final.tsv` — selección final (hashes + escala + nota).
- `tools/hd_pack_bake.py` — hornea 1x/2x, alfa con dilatación, BC7 y valida.
- `tools/hd_manifest_union.py` — une manifiestos de varias sesiones.
- `tools/hd_pack_release.py` — empaqueta el zip del mod (`hd_textures/manifest.json`
  + DDS) e imprime la URL y el SHA-256 para `recomplauncher.json`.
- `tools/hd_pack_extra_players.py` — genera los `.hdp` del selector de personajes
  modificado por el mod Alice & Hal-G (`selector/2321..2328.bin`) contra el atlas
  HD `ab81…` y rellena `analysis/alice_hal_g/players/hd_textures`.

```powershell
# 1) dump: BAKUGAN_DUMP_TEX=1 durante el recorrido; 2) unir sesiones
python tools\hd_manifest_union.py
# 3) hornear e instalar (necesita texconv; Real-ESRGAN opcional)
python tools\hd_pack_bake.py --manifest diagnostics\hd_dump\manifest-union.tsv `
    --install bakugan-recomp\assets\hd_textures
# 4) empaquetar el mod; imprime la URL y el SHA-256 para recomplauncher.json
python tools\hd_pack_release.py --version 1.0 --port-min 1.5.1.1
# 5) subir dist\bakugan-hd-textures-2.0.zip al release del repo de mods
gh release create hd-textures-2.0 dist\bakugan-hd-textures-2.0.zip `
    -R Mauryln/Bakugan-Battle-Brawlers-PS3-Mods --title "HD texture pack 1.0"
```

Los DDS, PNG y manifiestos quedan en `build/`, `diagnostics/` y
`assets/hd_textures/`, todos ignorados por git.

## H0. Volcado completo

`BAKUGAN_DUMP_TEX=1` vuelca toda textura que el uploader ve y sabe decodificar
(A8R8G8B8, B8, G8B8 y DXT1/23/45). No hay tope de tamaño y es independiente de
`BAKUGAN_DUMP_UI_TEX`, que sigue limitado a los atlases de botones.

```powershell
$env:PS3_VERBOSE=0; $env:BAKUGAN_DUMP_TEX=1
.\tools\run.ps1
```

Recorrido mínimo para que el manifiesto sirva: menú completo, una batalla con
cartas en pantalla y una cinemática. Cierra con Alt+F4 para que el manifiesto se
reescriba entero al apagar.

Salida en `diagnostics/hd_dump/`:

- `<hash>_<w>x<h>_fmt<xx>.png`, color decodificado sin gamma ni máscaras de
  banda: el pack se compara contra la textura original, no contra el framebuffer.
- `manifest.tsv`, TSV con cabecera:

```
hash  w  h  fmt  mips  pitch  binds  address  srgb  png
```

`binds` cuenta los binds de esa textura en la sesión (también los aciertos de
caché). `address` es el wrap del sampler: `repeat` marca detail maps que tilean,
que nunca entran en el pack. `srgb` es una heurística de formato de color 8-bit.

Guardas del dumper, para que una superficie animada no llene el disco:

- 4096 texturas distintas como máximo; después solo se cuentan binds.
- 8 variantes distintas por combinación `w x h x fmt` (un vídeo o un efecto
  cambia de contenido en cada upload); a partir de ahí no se vuelca más.
- Los cubos no se vuelcan (el hash solo cubre la cara 0); los formatos que el
  dumper no convierte a RGBA8 se registran una vez como
  `[hd_dump] skipped fmt=0x.. WxH (not decoded)`.

Aceptación: `hd_dump/` con más de 300 PNG tras el recorrido, `binds` creciente en
personajes, y revisión visual de 5 PNG al azar contra la pantalla. Si el color
está mal, no sigas: todo el pack hereda ese error.

## H1. Selección

```powershell
python tools\hd_pack_select.py --manifest diagnostics\hd_dump\manifest.tsv `
    --out textures\hd\whitelist.tsv --excluded-out textures\hd\excluded.tsv --limit 250
```

Ordena por `binds x w x h` y aplica los filtros duros del plan: formato de color
(enmascarando el bit de swizzle: `0xA5` es A8R8G8B8), detail maps pequeños que
tilean (`repeat` **y** área ≤ 256²), lado menor de 128, assets ya de 1024 o más,
y texturas que nunca se vieron. Los descartes van a `excluded.tsv` con su motivo.

`repeat` no basta para excluir: en este título es el wrap por defecto del sampler
(casi todo el arte lo lleva) y una textura de personaje de 512² muestreada dentro
de su isla no tilea. Solo se excluyen las pequeñas que realmente se repiten.

Las filas que quedan llevan una nota `auto: ...` con dimensiones, formato y binds.
Sustitúyela por lo que es el asset (`cara de Bakugan`, `carta`, `cielo`, `icono de
HUD`). Reglas al revisar el top 150-250:

- **Incluir**: caras y retratos de Bakugan, arte de cartas, cielos, logos, iconos
  de HUD grandes, texturas de personaje con UV visible.
- **Excluir**: detail maps que tilean (pequeños, `address=repeat` y área ≤ 256²)
  — al repetirse, el detalle inventado canta y además el modelo genera costuras
  en los bordes. Un atlas de personaje de 512² con `repeat` es arte normal.
- **Excluir**: texturas de menos de 128² (a 2x no se nota y multiplicas entradas)
  y todo lo que tenga texto impreso pequeño (cartas con reglas, rótulos): la IA
  destroza el texto. Para esas, usa Lanczos y anótalo.

```powershell
python tools\hd_pack_select.py --check --out textures\hd\whitelist.tsv
```

falla mientras quede una nota `auto:` o vacía.

## H1b. Inventario offline (opcional, para cobertura)

`tools/hd_scan_offline.cpp` recorre `D00.BIN`/`D00.ARC` del propio juego (contenedores
`PAR\x02`, envoltorios `segs` y contenedores de modelo con PARs embebidos), decodifica
cada GTF con `rsx_texture_layout.c` del toolkit y calcula el mismo hash FNV que el
runtime. Uso:

```powershell
clang-cl /std:c++20 /O2 /EHsc /MD `
  /Ips3recomp-src\include /Ips3recomp-src\libs\video /Ips3recomp-src\libs\codec `
  tools\hd_scan_offline.cpp ps3recomp-src\libs\video\rsx_texture_layout.c `
  /Febuild\hd_scan\hd_scan_offline.exe
build\hd_scan\hd_scan_offline.exe --game-dir game\PS3_GAME\USRDIR --out diagnostics\hd_offline
```

Salida: un PNG por hash único y `manifest.tsv` con `name, hash, w, h, fmt, mips`.

**Puerta de paridad** (bloqueante para usar el inventario como fuente): comparar los
hashes del inventario con los del dump del runtime. En este título da **18/195
(9,2 %)**: coinciden los GTF que el juego sube tal cual (fondos, cartas, ropa y
modelos), y el resto son atlas que el runtime compone (caras, ojos, bocas y HUD se
empaquetan en 512²/1024² en VRAM). Con paridad baja, la selección se hace sobre el
dump del runtime; el inventario sirve para localizar el nombre del asset.

## H2. Upscale con IA

Herramienta recomendada en Windows: `realesrgan-ncnn-vulkan` (alternativa
`waifu2x-ncnn-vulkan`). Solo se suben los hashes de la whitelist; el resto del
dump no se toca.

1. **2x por defecto**; 4x solo en assets que ocupan pantalla completa (arte de
   carta, retrato). 4x sobre una textura de 256² son 1024² sin detalle real.
2. **El alfa no pasa por la IA.** Sepáralo, escálalo con Lanczos 2x y
   recomponlo. Un alfa interpolado rompe recortes de pelo y tela (BC3/DXT5).
   Si la máscara era binaria (0/255), umbraliza el resultado a 128 tras Lanczos
   para que siga siéndolo. Con ImageMagick:

```powershell
# por cada PNG de la whitelist
magick $src -alpha extract -filter Lanczos -resize 200% $alpha
magick $src -alpha off -filter Lanczos -resize 200% -write $rgb +delete
magick $rgb $alpha -alpha off -compose CopyOpacity -composite $dst
```

El modelo se aplica sobre `$rgb` (`realesrgan-ncnn-vulkan -i $rgb -o $up -n
realesr-animevideov3 -s 2 -f png`) y después se recompone el alfa escalado. Si el
alfa original era binario (0/255) debe seguir siéndolo: verifícalo con
`magick $dst -alpha extract -format %c histogram:info:-`.

3. **No reescales hacia abajo**: si el asset ya es 1024² o mayor, se queda como
   está (la whitelist ya lo filtra).
4. Verificación de tamaño: cada salida debe medir exactamente `(w*scale, h*scale)`.
   Cualquier desviación se descarta y se anota; si el asset se redimensiona a otra
   cosa, el runtime lo rechazará igualmente por proporción.

Aceptación: revisión A/B de 10 assets en el visor, sin halos ni texto deformado, y
alfa binario intacto donde había recorte.

## H3. Empaquetado BC7

```powershell
texconv.exe -f BC7_UNORM -m 0 -y -o build\hd_dds build\hd_up\*.png
```

- `-m 0` = cadena completa de mips. Sin mips hay shimmer a distancia.
- BC7 = 1 B/texel: un 1024² ocupa 1 MB frente a 4 MB en RGBA8. Es lo que hace
  viable el pack.
- `texconv` conserva el nombre, así que el runtime saca el hash de los primeros
  16 caracteres del fichero. No renombres la salida.

Aceptación: un `.dds` por asset, todos `BC7_UNORM` y con
`mipCount == floor(log2(max(w,h))) + 1`. El runtime acepta también PNG (modo 1)
para probar sin comprimir.

Copia el resultado a la carpeta que lee el juego:

```powershell
New-Item -ItemType Directory -Force bakugan-recomp\assets\hd_textures | Out-Null
Copy-Item build\hd_dds\*.dds bakugan-recomp\assets\hd_textures\
```

## H4. Runtime

Variables:

| Variable | Efecto |
|---|---|
| `PS3_HD_TEX=0` | desactivado |
| `PS3_HD_TEX=1` | solo PNG (`<hash>_*.png`) |
| `PS3_HD_TEX=2` | solo BC7 DDS (`<hash>_*.dds`) |
| sin `PS3_HD_TEX` | automático: usa el pack si la carpeta existe (BC7 si hay DDS) |
| `BAKUGAN_HD_TEXTURES_DIR` | ruta explícita del pack |
| `PS3_HD_TEX_BUDGET_MB` | presupuesto de VRAM del pack, por defecto 512 |

Rutas buscadas sin `BAKUGAN_HD_TEXTURES_DIR`, en orden: `mods\hd_textures` dentro
del perfil del juego (`%LOCALAPPDATA%\BakuganRecomp`), `{data}\mods\hd_textures` y
`{data}\hd_textures` con `RECOMPLAUNCHER_DATA`, `assets\hd_textures` y
`..\assets\hd_textures` relativas al ejecutable, más las variantes desde el
directorio de trabajo.

Al arrancar se registra `[hd_tex] N asset(s) in <ruta> (P PNG, B BC7 DDS, S skipped)`
y el modo elegido. Luego, por asset rechazado una sola vez:
`[hd_tex] rejected <hash> <motivo> (guest WxH, file WxH)`.

Comportamiento:

- El hash de contenido se calcula solo cuando el slot es nuevo o el contenido
  guest cambió; un acierto de caché no lo recalcula.
- El recurso se crea con el tamaño del pack y una cadena de mips de ese tamaño.
  Con PNG los mips se generan en CPU; con DDS/BC7 se copian tal cual al staging.
- `PS3_HD_TEX_BUDGET_MB` se cuenta por recurso creado. Al agotarse, las texturas
  restantes se quedan en tamaño guest y se avisa una vez.
- El pack no participa en `TEX_CSUM`, en las generaciones de página ni en
  `vm_base`; `TECS_*` y `VPCHK` se comportan igual con pack y sin él.

Riesgo conocido (H4.4): un recurso de tamaño distinto puede desalinear shaders
que asumen `1/w` en constantes (blur en texels). En este título el post-proceso
usa UV normalizada, pero **valida el DOF**: si el radio del desenfoque cambia, es
esto.

## H5. Validación

1. Misma ruta (`.\tools\autopad.ps1 list` para ver las disponibles), `PS3_VERBOSE=0`,
   `PERF=1` y `FRAME_METRICS=1` (esta última es la que emite
   `[FRAME metrics] n=120 ... p95_ms=`; `PERF` solo imprime `[PERF]`). Captura del
   mismo frame con `PS3_HD_TEX=0` y `PS3_HD_TEX=2`.
2. FPS y p95 (`[FRAME metrics] n=120 ... p95_ms=`) antes/después. En régimen
   estable el pack no debe costar FPS; sí puede subir el tiempo de carga.
3. VRAM dedicada:

```powershell
Get-Counter '\GPU Process Memory(*)\Dedicated Usage' -ErrorAction SilentlyContinue |
  Select-Object -ExpandProperty CounterSamples | Where-Object CookedValue -gt 0 |
  Sort-Object CookedValue -Descending | Select-Object -First 5 InstanceName,
  @{n='MB';e={[math]::Round($_.CookedValue/1MB)}}
```

4. A/B sobre una **escena determinista**: dos pasadas con el pack apagado deben
   dar `avgAbsDiff ≈ 0` (solo ruido de FSR/TAA); si no, esa escena no vale (una
   pantalla con personaje o CPU aleatorio cambia entre ejecuciones). Con 5 assets
   sobre miles, la máscara de cambio (`on` vs `off`) debe quedar confinada a las
   zonas donde se dibujan esos assets: si cambia el suelo, el HUD o el cielo, el
   reemplazo se está aplicando fuera de su hash.
5. Diez minutos de juego sin `[GPUV]` ni device removal.
6. Contratos del repositorio: `python -m compileall -q tools` y
   `python tools/test_repository_contract.py`.

Criterio de éxito: los 5 assets se ven claramente mejores, la máscara de cambio
queda confinada, la VRAM cabe en el presupuesto, el FPS es estable, el DOF intacto
y 10 minutos sin `[GPUV]`.

## Estado y límites

- Dump y carga validados en ejecución con un pack de 5 assets BC7 (modo 2),
  reproduciendo la ruta grabada. La cobertura del dump depende de lo que se
  recorra: una sola batalla no representa al juego.
- La pantalla determinista que se puede usar para el A/B la decide el `padrec`
  grabado; si termina en una selección aleatoria, el diff mide el cambio de
  personaje y no el pack.
- Sin pack instalado ni `PS3_HD_TEX`, el comportamiento es el de siempre: el modo
  automático solo se activa si encuentra la carpeta.
- Un pack parcial es correcto: lo que no esté en `hd_textures/` se sirve desde la
  textura guest.
