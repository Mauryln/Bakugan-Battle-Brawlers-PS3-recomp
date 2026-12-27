# Plugins nativos del launcher

El launcher carga plugins nativos x64 instalados como mods. No hace falta recompilar
`BakuganLauncher.exe` para añadir temas, idiomas del launcher o nuevos idiomas de juego:
basta instalar o actualizar el mod y reiniciar el launcher.

## Paquete de un plugin

Cada plugin vive en `mods/<id>/`:

```text
mods/themes/
  mod.json
  BakuganThemes.dll
  .mod_version
```

`mod.json`:

```json
{
    "id": "themes",
    "version": "1.0",
    "kind": "plugin",
    "api_version": 1,
    "dll": "BakuganThemes.dll",
    "targets": ["launcher"],
    "name_es": "Temas del launcher",
    "name_en": "Launcher themes",
    "desc_es": "...",
    "desc_en": "..."
}
```

- `dll` es un nombre de archivo relativo a `mods/<id>/`, sin subcarpetas ni `..`.
- `api_version` debe coincidir con `BAKUGAN_PLUGIN_API_VERSION` (1).
- `targets` indica los hosts que consumen el plugin (`launcher`; el host de juego se
  añadirá con su propia API sin romper la v1 del launcher).
- Los plugins deshabilitados desde **Mods** se guardan en `[Plugins] Disabled` de
  `player.ini` y no se cargan.
- El DLL se copia a `%LOCALAPPDATA%/BakuganRecomp/plugin_cache/` durante el arranque
  para que actualizar o quitar el mod no quede bloqueado por el fichero cargado.
  Los cambios en **Mods** se aplican en el siguiente arranque.
- Un plugin que falta, tiene un `mod.json` inválido, un ABI incompatible o un entry
  point ausente se ignora sin impedir el arranque.

## ABI v1

Cabecera: `bakugan-recomp/plugin_abi.h`. Exportación obligatoria:

```cpp
extern "C" __declspec(dllexport) int bakugan_launcher_plugin_v1(
    const BakuganLauncherHostApi *host, const wchar_t *mod_dir);
```

`mod_dir` es la carpeta real del mod (para cargar datos propios). El host entrega una
tabla `BakuganLauncherHostApi` con:

- `register_theme(id, name, palette)`: registra un tema en el selector **Tema**.
  El tema se expone como `<id-del-plugin>:<id-del-tema>` y se guarda en
  `[Launcher] Theme`.
- `register_locale(code, label, translate)`: añade un idioma al selector del launcher.
  `translate` recibe la cadena canónica en inglés y devuelve UTF-8; si devuelve
  `NULL` o vacío se usa el inglés de respaldo.
- `register_game_language(code, label)`: añade un código al selector **Idioma del
  juego**. El launcher lo guarda en `[Player] Language` y lo expone al juego como
  `PS3_LANG` (por ejemplo `es-419`).
- `log(level, message)` para diagnóstico (`OutputDebugString`).

Todos los colores de `BakuganThemePalette` usan `0x00RRGGBB`. El tema predeterminado
del launcher sigue embebido y se restaura si el plugin se elimina o falla.

## Mod `themes`

`bakugan-recomp/plugins/themes/` compila `BakuganThemes.dll`, que registra los temas
Tokyo Night y Tokyo Night Storm. Para empaquetarlo y actualizar el catálogo:

```powershell
ninja -C bakugan-recomp/build BakuganThemes
python tools\package_themes.py --catalog
```

Genera `dist/themes/bakugan-themes-1.0.zip` y actualiza `tools/mods_catalog.json`.
El ZIP se publica como release `themes-1.0` en el repositorio de mods; el launcher lo
instala desde la pestaña **Mods** y lo carga al reiniciarse.

## Mod `arena_continua` (Arena Enhancement)

El mod Arena Enhancement (`arena_continua`), creado por Placionda (<https://www.youtube.com/@placionda>), funciona sobre el launcher y el juego 1.5.3.2 publicados,
sin recompilar ninguno de los dos. Se instala desde **Mods** como un plugin del
launcher (`kind: "plugin"`, `api_version: 1`, `targets: ["launcher"]`) y se
activa o desactiva con el checkbox existente **Activar este mod** (hay que
reiniciar el launcher para aplicar el cambio).

`BakuganArena.dll` es a la vez plugin del launcher y payload del juego: al
pulsar **Jugar**, el plugin engancha `CreateProcessW`, genera los bancos
privados en `mods/arena_continua/overlay` desde el `D00` local del usuario, pasa
ese overlay por el entorno que ya usa 1.5.3.2 (`PS3_MOD_FEMALE_MC*`), inyecta el
payload en el proceso del juego y lo reanuda. El payload localiza `vm_base` por
los marcadores EU/US y aplica la presentación de Arena Continua. El juego debe
lanzarse desde `BakuganLauncher.exe`; `BakuganBrawlers.cmd` directo no carga
plugins del launcher.

```powershell
ninja -C bakugan-recomp/build BakuganArena
python tools\package_arena.py --catalog
gh release create arena-enhancement-<version> dist\arena_continua\bakugan-arena-continua-<version>.zip --repo Mauryln/Bakugan-Battle-Brawlers-PS3-Mods
```

El ZIP (`dist/arena_continua/bakugan-arena-continua-<version>.zip`) se publica
como release en `Mauryln/Bakugan-Battle-Brawlers-PS3-Mods` y la entrada del
catálogo remoto apunta a ese asset de GitHub (sin Backblaze B2 para este mod).

Reglas completas de desarrollo y publicacion de mods: [MODS_DEV.md](MODS_DEV.md).
