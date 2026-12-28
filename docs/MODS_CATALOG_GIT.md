# Catálogo remoto de mods en Git y descargas desde GameBanana

El launcher (`BakuganLauncher.exe`) obtiene el catálogo remoto en cada arranque desde:

`https://raw.githubusercontent.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/main/catalog.json`

y lo combina en memoria con `builtin_catalog()` (`mod_catalog.h`). Cualquier cambio publicado en ese `catalog.json` surte efecto **sin recompilar el launcher**, incluyendo:
- actualizar `version`, `url`, `gamebanana_url`, `fallback_urls`, `sha256` o `page` de un mod existente;
- añadir un mod nuevo que no exista todavía en `builtin_catalog()`.

## Prioridad de descarga y fallback automático

Para cada mod, el launcher construye la lista deduplicada de URLs en este orden estricto:

1. `gamebanana_url` (preferido cuando está disponible)
2. `url` (GitHub Releases)
3. `fallback_urls` (array opcional de mirrors HTTPS adicionales en orden)

`b2_url` se ignora siempre (legado Backblaze B2 retirado).

Durante la descarga (`winhttp_download_file()`):
- Solo se aceptan hosts permitidos (`github.com`, `raw.githubusercontent.com`, `objects.githubusercontent.com`, `release-assets.githubusercontent.com`, `codeload.github.com`, `gamebanana.com` y `*.gamebanana.com`) con `https://`.
- Las redirecciones HTTP `301/302/303/307/308` (por ejemplo `https://gamebanana.com/dl/<id>` → CDN de GameBanana) se siguen manualmente hasta 8 saltos exigiendo `https://` en cada salto.
- Si un mirror responde `Content-Type: text/html` (por ejemplo, un enlace en moderación o una página HTML en lugar del ZIP), la descarga se aborta limpiamente y el launcher salta automáticamente al siguiente mirror.
- Tras descargar el archivo, el launcher verifica `sha256`; si no coincide, descarta el archivo y prueba el siguiente mirror.

## Cómo activar GameBanana cuando aprueben un mod

1. **Sube exactamente el mismo ZIP** (byte a byte) a GameBanana y a GitHub Releases para que ambos compartan el mismo `sha256`.
   - Comprueba el hash local:
     ```powershell
     Get-FileHash .\dist\mods\bakugan-hd-textures-2.1.zip -Algorithm SHA256
     ```
2. Obtén el enlace directo de descarga de GameBanana con formato:
   `https://gamebanana.com/dl/<FILE_ID>`
   *(No uses la URL de la ficha `/mods/<MOD_ID>` en `gamebanana_url`; esa va en `page`.)*
3. Edita `catalog.json` en `Mauryln/Bakugan-Battle-Brawlers-PS3-Mods` (`main`) añadiendo `gamebanana_url` (y opcionalmente `fallback_urls`):

```json
{
  "id": "hd_textures",
  "kind": "hd_textures",
  "version": "2.1",
  "tag": "hd-textures-2.1",
  "gamebanana_url": "https://gamebanana.com/dl/1234567",
  "url": "https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods/releases/download/hd-textures-2.1/bakugan-hd-textures-2.1.zip",
  "fallback_urls": [
    "https://files.gamebanana.com/mods/bakugan-hd-textures-2.1.zip"
  ],
  "sha256": "937e4791a5b0958ef953748a80ba5f8872a90b1dbfc29ba01d5347d64f32e7ed",
  "page": "https://gamebanana.com/mods/999999",
  "install_dir": "hd_textures",
  "zip_prefix": "hd_textures/",
  "size_mb": 503,
  "pal_only": false,
  "min_port_version": "1.5.2.9"
}
```

## Verificación rápida antes de hacer push en `Bakugan-Battle-Brawlers-PS3-Mods`

1. Valida el JSON y comprueba que `gamebanana_url` devuelve un binario (no `text/html`) y coincide en `sha256`:
   ```powershell
   python -m json.tool catalog.json > $null
   curl.exe -sSIL "https://gamebanana.com/dl/<FILE_ID>" | Select-String -Pattern "HTTP/|location:|content-type:"
   ```
2. Confirma que `ModCatalogTest.exe` pasa si actualizaste `tools/mods_catalog.json` en este repo.
