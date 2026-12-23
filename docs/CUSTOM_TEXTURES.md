# Texturas personalizadas de cartas y UI

El runtime soporta una carpeta de texturas personalizadas sin pasar por la lista del pack HD. Tiene prioridad sobre el pack HD y funciona aunque `Texturas HD` esté desactivado en el launcher.

## Dónde colocar los archivos

- Instalación standalone: `%LOCALAPPDATA%\BakuganRecomp\mods\custom_textures\` (o `<carpeta_de_datos>\mods\custom_textures\` si cambiaste la carpeta de datos).
- RecompLauncher: `{data}/mods/custom_textures/`.
- Variable opcional de depuración: `BAKUGAN_CUSTOM_TEXTURES_DIR`.

## Cómo obtener el hash de una carta

1. Cierra el juego con Alt+F4 y lánzalo con `PS3_VERBOSE=0` y `BAKUGAN_DUMP_TEX=1`.
2. Abre la tienda, el mazo o una batalla para que se dibujen las cartas que quieres reemplazar.
3. Cierra el juego y revisa `diagnostics/hd_dump/`: cada archivo se llama `<hash16>_<ancho>x<alto>_fmt<xx>.png` y `manifest.tsv` lista sus dimensiones y usos.

## Formato y reglas de seguridad

- El nombre debe empezar por los **16 caracteres hexadecimales** del hash: `<hash16>_carta.png` o `<hash16>_carta.dds`.
- Se aceptan **PNG** (RGBA, con mips generados automáticamente en CPU) y **BC7 DDS** con cadena completa de mips (`texconv -f BC7_UNORM -m 0`).
- El tamaño debe ser un **múltiplo entero** (1× hasta 8×) de la textura original y conservar la misma relación de aspecto.
- Si una imagen está dañada, no tiene proporción válida o se excede el presupuesto de VRAM, el juego registra `[hd_tex] rejected ...` en el log y mantiene la textura original sin cerrarse.
- Quitar el archivo de `mods/custom_textures/` restaura la textura original (o la del pack HD si está activo) en el siguiente arranque.

## Relación con el pack HD por idiomas

El runtime fusiona ahora las raíces en orden de prioridad: `mods/custom_textures` → `BAKUGAN_HD_TEXTURES_DIR` → `mods/hd_textures` → `assets/hd_textures`. Así, si un pack instalado en `mods/hd_textures` no incluye los deltas de idioma (`*.hdp`), los `.hdp` presentes en `assets/hd_textures` se cargan igualmente.

## Cartas del anime

En **Mods → Cartas del anime**, elige **Anime** (reverso y frente Gate), **Anime HD**
(reverso y frente Gate en HD) o **Usar cartas originales**. Pulsa Guardar o Jugar. La
opción se guarda en la sección `[Mods]` de `player.ini` como `CardStyle` (1, 2 o 0).
El mod usa la carpeta de texturas prioritarias del proceso y deja intactos los
archivos de `mods/custom_textures`. Si se ha definido manualmente
`BAKUGAN_CUSTOM_TEXTURES_DIR`, prevalece esa ruta.

El paquete incluye una copia offline en `bundled_mods/anime_cards` y se puede
actualizar desde **Mods → Cartas del anime** con el botón **Actualizar** cuando el
catálogo remoto publique una versión nueva; la copia descargada queda en
`mods/anime_cards` y tiene prioridad sobre la offline.

Con los dos paquetes descomprimidos en `360-data/Cards` y el dump PAL en
`game/PS3_GAME/USRDIR`, ejecuta `python tools/build_anime_cards.py` para generar las
vistas previas y los PNG en `assets/launcher/cards` (ambos estilos incluyen
`0ef18737970963bd.png`, el frente de la carta Gate). Para empaquetar el mod y
actualizar el catálogo: `python tools/package_anime_cards.py --catalog`. El instalador
incluye esa carpeta como mod offline. Los archivos generados son locales.
