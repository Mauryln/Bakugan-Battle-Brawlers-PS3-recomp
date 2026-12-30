# Reglas de desarrollo de mods

> Para una guía completa paso a paso (y prompt para agentes de IA), consulta [MODDING_GUIDE.md](MODDING_GUIDE.md).

Estas reglas son obligatorias para cualquier cambio que afecte a mods. El
objetivo es que un mod se pueda descargar, instalar y activar desde el launcher
publicado sin sacar una version nueva del juego ni del launcher.

## Version publicada y alcance

- Siempre que sea posible, los mods deben poder descargarse, instalarse y
  activarse desde el launcher sobre la version objetivo (actualmente **1.5.3.4**
  en desarrollo), reutilizando los puntos de extension existentes:
  - plugins del launcher con el ABI v1 (`plugin_abi.h`): `kind: "plugin"`,
    `api_version: 1`, `targets: ["launcher"]`;
  - mods de datos que el juego ya sepa montar por sus rutas y variables de
    entorno existentes.
- Cuando una mejora del mod requiera ajustes en el port (`store_patch.h`,
  `d00_overlay.h`, etc.) para la siguiente release (**1.5.3.4**), se permiten
  cambios acotados y validados en el ejecutable/launcher.
- El interruptor de un mod es el checkbox ya existente **Activar este mod** de
  la pestana **Mods**. No anadir un segundo interruptor por mod al launcher.
- Los plugins del launcher se cargan al iniciar el launcher; activar o
  desactivar en Mods requiere reiniciar el launcher.
- Un mod que dependa del plugin del launcher debe lanzarse desde
  `BakuganLauncher.exe`. `BakuganBrawlers.cmd` directo no carga plugins del
  launcher.

## Modularidad y datos privados

- El ZIP del mod debe bastar: descargar desde el launcher, instalar y activar
  desde **Mods**, sin apps externas ni copias manuales.
- No incluir en el ZIP bancos, texturas, audios ni ningun archivo derivado del
  dump del juego. Los recursos privados se generan en tiempo de ejecucion en la
  carpeta del perfil del usuario a partir de su propio `D00.BIN`/`D00.ARC`, sin
  modificar el dump original ni el ZIP instalado.
- No subir al repositorio archivos de juego, overlays generados, logs, capturas
  ni builds.
- Mantener el `id` interno del mod estable. El nombre visible y las
  descripciones pueden cambiar en el catalogo; si cambia el contenido del ZIP,
  regenerar el paquete y actualizar su SHA-256.
- Mantener los creditos del creador original en el catalogo, `mod.json` y
  release de GitHub. Arena Enhancement (`arena_continua`) es creacion de
  Placionda (<https://www.youtube.com/@placionda>).

## Publicacion

- Los mods nuevos y sus actualizaciones se publican como **releases de GitHub**
  en `Mauryln/Bakugan-Battle-Brawlers-PS3-Mods`; el asset del release es el ZIP
  del mod. No usar Backblaze B2 para mods nuevos ni actualizaciones.
- Los mods ya existentes conservan sus entradas antiguas; no tocarlos salvo que
  se pida expresamente.
- Actualizar siempre:
  1. `tools/mods_catalog.json` (catalogo local, usado por los scripts);
  2. `catalog.json` del repositorio `Mauryln/Bakugan-Battle-Brawlers-PS3-Mods`
     (catalogo remoto que lee el launcher);
  3. la release de GitHub con el asset y su SHA-256 verificado.
- El catalogo debe llevar `url` y `page` de GitHub; no anadir `b2_url` a mods
  nuevos o actualizaciones.

## Validacion

- Compilar solo lo necesario para el mod y sus tests; no reconstruir
  `BakuganRecomp`/`BakuganLauncher` salvo que el usuario lo pida para una
  release del port.
- Pasar los tests aplicables (`ArenaMotionTest` EU/US y overlay,
  `ModCatalogTest`, `LauncherPluginsTest`, `test_repository_contract.py`,
  `python -m compileall -q tools`).
- No ejecutar el juego en estaciones de ventana secundarias ni en segundo plano
  invisible. Las pruebas visuales las hace el usuario desde el escritorio con
  el launcher; revisar sus logs (`%LOCALAPPDATA%\BakuganRecomp\BakuganRecomp.log`
  y `arena_plugin.log`) solo como evidencia.
- No dar por cerrado un mod por FPS o por capturas incompletas; comprobar que la
  instalacion desde el launcher y el log del juego no tienen errores.
