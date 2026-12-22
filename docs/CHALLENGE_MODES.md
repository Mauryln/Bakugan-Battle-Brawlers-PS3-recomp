# Modos de reto: Hard, Nuzlocke y Randomlock

Los modos de reto vienen **desactivados por defecto** (`Normal`) y no modifican el formato binario de las partidas guardadas de PS3 ni la compatibilidad con el editor de partidas.

## Cómo activarlos

- **BakuganLauncher.exe:** pestaña **Mods** → **Dificultades**. Elige `Hard`, `Nuzlocke` o `Randomlock` y pulsa **Guardar** o **Jugar**. La semilla se edita en Randomlock (0 = automática). Elige `Normal` para desactivar el mod. Está disponible sin conexión.
- **RecompLauncher:** ajuste **Challenge mode** (`Gameplay/ChallengeMode`).
- **Variables de entorno:** `PS3_CHALLENGE_MODE` y `PS3_CHALLENGE_SEED`.

El estado persistente del reto se guarda en un archivo lateral `challenge_mode.json` dentro de la carpeta de datos del jugador (junto a `player.ini`), escrito de forma atómica.

## Reglas por modo

Las reglas son acumulativas: **Hard ⊂ Nuzlocke ⊂ Randomlock**.

- **Hard:**
  - Precios de la tienda ×2.
  - Límite de mejora de Bakugan reducido de **10 a 5** (`0x0002DC9C`). El desbloqueo del tiro especial (`0x0002DCF4`, nivel > 4) sigue funcionando al llegar al máximo 5.
  - Rivales CPU con +20 % de G-Power y +10 en estadísticas al iniciar el combate.
  - Recompensas positivas de BP durante el combate reducidas a la mitad.
- **Nuzlocke (incluye Hard):**
  - Una sola variante de atributo disponible por especie en la tienda.
  - Bloquea la recompra de Bakugan registrados como perdidos en `challenge_mode.json`.
  - **Leonidas** (`62`) y **Omega Leonidas** (`63`) son inmunes a la pérdida permanente.
  - Seguimiento de rotación de 3 Bakugan tras fallo de tiro o caída de la arena.
- **Randomlock (incluye Nuzlocke y Hard):**
  - Variante de atributo de la tienda elegida de forma determinista con la semilla (`splitmix32`).
  - Cartas compradas añaden también un resultado aleatorio reproducible.
  - Atributo de los Bakugan humanos aleatorizado (0–5) al iniciar el combate según la semilla.

## Notas y límites actuales

- La detección automática de cada derrota individual de Bakugan en combate y de caída/fallo en arena sigue requiriendo verificación dinámica en el escritorio para enlazar los estados finales exactos sin falsos positivos (no borrar Bakugan si se cierra el juego a mitad de combate).
- Al desactivar el modo (volver a `Normal`) el juego conserva intacto su comportamiento original.
