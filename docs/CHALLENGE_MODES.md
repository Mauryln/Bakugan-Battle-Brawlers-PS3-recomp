# Dificultades independientes para el juego 1.5.3

El módulo 1.1 usa la API 1 de Windows x64. El juego, el launcher y los archivos del disco se mantienen intactos. El ZIP contiene `challenge_mode/BakuganChallenge.dll` y la plantilla opcional `challenge_mode/challenge_rules.ini`.

## Instalación y selección

Tras actualizar el catálogo, abre `BakuganLauncher.exe` y ve a **Mods → Dificultades → Actualizar**. Para probar el candidato local con el juego cerrado, extrae el ZIP dentro de la carpeta `mods` del directorio de datos. Las rutas finales son `mods/challenge_mode/BakuganChallenge.dll` y `mods/challenge_mode/challenge_rules.ini`. También se admite esa ruta junto al ejecutable si no hay una copia en los datos. El registro debe mostrar `loaded external BakuganChallenge.dll (api v1)` y `mod 1.1, verified PPU table`.

Conserva una copia de la partida y una ranura libre. El selector 1.5.3 intenta separar las partidas por modo. Si falla, puede utilizar la ranura original antes de que la DLL reciba el aviso; la DLL no puede cancelar esa escritura de `PLAYER.BIN`, pero evita re-etiquetar silenciosamente con `challenge_mode.json` una ranura Normal previa que no estuviera vinculada a la sesión. Los textos de ayuda integrados en el launcher siguen siendo los de 1.5.3. Para desactivar todas las reglas elige **Normal**. Quitar la DLL con un reto seleccionado vuelve a activar las reglas antiguas.

Elige el modo en `BakuganLauncher.exe` y pulsa **Guardar** o **Jugar**.

- `normal` conserva el comportamiento original.
- `hard` aplica la tabla siguiente, IA y escenarios difíciles, +10 por estadística CPU hasta 100, precios ×1,5 para Bakugan, cartas y mejoras, y el 70 % de los BP de resultado. Los premios de torneo y otros ingresos quedan fuera.
- `nuzlocke` añade una variante por especie, pérdida permanente por derrota individual y rotación tras fallo o caída. Leonidas y Omega Leonidas están exentos de pérdida permanente y bloqueo de recompra (pero sí rotan si fallan un tiro cuando hay otros Bakugan en mano).
- `randomlock` añade el reemplazo de la carta comprada por una carta no adquirida y la ruleta automática de seis atributos al aterrizar. La CPU usa la resolución rápida del juego. La interfaz humana avanza la animación nativa, muestra los seis atributos en las casillas y oculta el marco de mini-Preyas.

| Torneo | G de referencia del jugador | Nivel máximo | G extra CPU |
|---|---:|---:|---:|
| Neo Challengers | 300–350 | 2 | 30 |
| Supreme Tag Team | 350–400 | 3 | 45 |
| Brave Battlers | 400–450 | 4 | 60 |
| Maximum Power | 450–500 | 5 | 75 |
| Bakugan Master Cup | 450–525 | 6 | 90 |
| Ultimate Battle | 500–550 | 7 | 105 |

## Solo IA difícil y reglas individuales

Para activar solo la IA difícil en **v1.5.3** sin usar consola:

1. Selecciona **Hard** en `BakuganLauncher.exe` y pulsa **Guardar**.
2. Abre `mods/challenge_mode/challenge_rules.ini` dentro de tu carpeta de datos (botón **Abrir carpeta de mods** en `BakuganLauncher.exe`) y descomenta `ai_only=1`:

```ini
ai_only=1
```

3. Inicia el juego normalmente desde `BakuganLauncher.exe`.

En ese mismo `challenge_rules.ini` también puedes activar (`1`) o desactivar (`0`) cada regla por separado: `cpu`, `arena`, `power`, `stats`, `upgrades`, `prices` y `rewards` (por defecto todas valen `1`). Solo IA comparte ranuras con Hard.

De forma opcional, las variables de entorno `PS3_CHALLENGE_AI_ONLY`, `PS3_CHALLENGE_CPU`, `PS3_CHALLENGE_ARENA`, `PS3_CHALLENGE_POWER`, `PS3_CHALLENGE_STATS`, `PS3_CHALLENGE_UPGRADES`, `PS3_CHALLENGE_PRICES` y `PS3_CHALLENGE_REWARDS` tienen prioridad sobre `challenge_rules.ini` si lanzas `BakuganLauncher.exe` desde PowerShell:

```powershell
$env:PS3_CHALLENGE_AI_ONLY = '1'
.\BakuganLauncher.exe
```

Para volver a la configuración del archivo `.ini` usa `Remove-Item Env:PS3_CHALLENGE_AI_ONLY` en esa consola.

## Correcciones y alcance de las pruebas

La API 1 permite reemplazar tareas PPU. Para conservar la ejecución original, el módulo busca doce entradas en la tabla de funciones de solo lectura del ejecutable (diez tareas interceptables y dos auxiliares de renderizado 2D, mapeando `port_va` en PAL y NTSC-U) y valida sus direcciones y nombres. Si falla esa comprobación, registra `unsupported PPU table` y omite los reemplazos. El juego instala los hooks cuando reconoce la firma de tienda del disco.

| Error | Comportamiento implementado |
|---|---|
| BUG-01 | El poder de la CPU se calcula desde el mazo original. |
| BUG-02 | Se asigna una variante válida por especie, priorizando atributos con menos especies. |
| BUG-03 | La derrota individual elimina el registro y sustituye sus referencias en los seis mazos. Se excluyen los empates. |
| BUG-04 | La entrega nativa usa `save + 0x2B5C` (buffer de `0x117` bytes). Se comprueba el resto de la memoria simulada y se evita etiquetar ranuras Normal no vinculadas. |
| BUG-05 | La tarea `0025ABD4` filtra la compra antes del débito y de las llamadas directas de entrega y mejora. |
| BUG-06 | El tiro sin carta con resultado −3 traslada el ID de la mano al vector de usados si hay espacio (incluyendo Leonidas). Se conserva la última opción disponible. |
| BUG-07 | El bloqueo de recompra usa la especie de la fila y el atributo en `+0x37B`. Leonidas y Omega Leonidas conservan su registro. |
| BUG-08 | El inicio y la cuenta atrás de revancha reinician el seguimiento aunque se reutilicen las direcciones. |
| BUG-09 | Randomlock expone temporalmente al participante como Preyas al aterrizar, automatiza la ruleta entre 6 atributos, actualiza los 3 iconos en `000C4B28` y oculta el marco de mini-Preyas en `000C4E50` tras `00042430`. |
| BUG-10 | Se redirige la única entrega sobre las 191 cartas de tienda (`0..190`) y se mantiene el precio de la carta seleccionada. |
| BUG-11 | Al cargar otra ranura se lee su `challenge_mode.json` y se reconstruye la tienda desde las variantes originales con su semilla. |
| BUG-12 | Los tres grupos de precios incluyen la fila 38 únicamente si está White Naga y las 191 cartas de tienda. |
| BUG-13 | Cuatro tareas de resultados aplican el 70 % al premio que consume `0021CFB0`. |
| BUG-14 | Las cinco estadísticas de la CPU parten del mazo original y se limitan a 100. |
| BUG-15 | Las filas de los 26 encuentros de historia separan IA y escenario. |

Cuando no hay reserva distinta, la reparación del mazo puede reutilizar un superviviente. Si ninguna referencia válida puede sustituir al derrotado, se conserva el registro para evitar un índice huérfano.

## Compilación y comprobaciones

Desde la raíz en una consola de Visual Studio x64 con clang-cl, Ninja y CMake disponibles se puede compilar únicamente el proyecto del mod.

```powershell
$env:PS3_VERBOSE = '0'
cmake -S challenge-mod -B diagnostics/challenge-build -G Ninja -DCMAKE_CXX_COMPILER=clang-cl -DCMAKE_BUILD_TYPE=Release
cmake --build diagnostics/challenge-build
ctest --test-dir diagnostics/challenge-build --output-on-failure
.\diagnostics\challenge-build\challenge_mode_test.exe game/PS3_GAME/USRDIR/EBOOT.elf
python tools/test_repository_contract.py
python tools/test_player_boot.py
```

El argumento ELF solo lee las tablas PAL. Para verificar las doce entradas también se pueden pasar como segundo y tercer argumento las rutas a los ejecutables EU y US de 1.5.3. Se abren como recursos sin ejecutar el juego.

Las pruebas automáticas usan estados simulados y el cargador original compilado de forma aislada. Antes de distribuir, abre `BakuganLauncher.exe` en el escritorio y prueba el primer rival y las revanchas, los BP de arena, la compra y mejora al límite, la pérdida y recarga, un fallo y una caída, la ruleta con y sin Naga y el final de Omega Leonidas. Comprueba que el selector no cambie la partida Normal original.

## Distribución sin releases

Obtén el catálogo actual de Mods y ejecuta `python tools/package_challenge.py ruta/al/catalog.json`. Comprueba el resultado con `.\diagnostics\challenge-build\host_test.exe diagnostics/challenge-1.1/catalog.json`. Sube únicamente `bakugan-challenge-mode-1.1.zip` y `catalog.json` de `diagnostics/challenge-1.1/` a la raíz de `main` en `Bakugan-Battle-Brawlers-PS3-Mods`, juntos o con el ZIP primero. El launcher descarga el archivo desde `raw.githubusercontent.com` y comprueba su SHA-256.
