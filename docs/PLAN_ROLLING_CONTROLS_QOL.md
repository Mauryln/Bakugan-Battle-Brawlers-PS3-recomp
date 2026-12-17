# Plan de implementación: Controles QoL de rodado (Issue #21)

Plan para añadir en `1.5.2.9` (rama `test` de `ps3recomp-performance`) las dos mejoras de comodidad al rodar el Bakugan solicitadas en el issue #21, inspiradas en las versiones de PS2/Xbox 360:

1. **Salto Sixaxis con Cruz / A al rodar**: durante el rodado activo en los tres modos Sixaxis (`Auto` / Híbrido, `Sensors` / Solo sensores y `RightStick` / Solo stick R), estabiliza `sensors[1]` en reposo (`399`, `-1.0G`) para eliminar falsos saltos por ruido del giroscopio o inclinación Y al tocar `R2`, y al pulsar Cruz / A inyecta un pulso vertical instantáneo (`sensors[1] = 900` durante `80 ms`) tanto en mando como en teclado/ratón.
2. **Dirección con un toque al rodar (`ToggleSteerRolling`)**: opción en el launcher («Cambiar a presionar una vez para controlar el Bakugan», desactivada por defecto) que convierte `R2 / RT` durante el rodado activo en un alternador de un toque (pulsar una vez para dirigir, pulsar otra vez para soltar), manteniendo el comportamiento original de mantener pulsado cuando está desactivada.

## Detección de estado en el guest

- `func_000FDFC8` (hookeado vía `ctx_battle_turn` en `stubs.cpp`) ejecuta `func_000C8104` de forma directa únicamente en sus estados `0x0F` (entrada al rodado) y `0x10` (rodado activo).
- `ctx_battle_turn` publica el puerto humano activo en `0x0F`/`0x10` (`publish_rolling_port`) y limpia de inmediato (`clear_rolling_ports`) en cualquier otro estado o turno de CPU.

## Restricciones

- **Compatibilidad total con `player.ini` v3:** no modificar `ACTION_COUNT` (25) ni `KEYMAP_VERSION` (3).
- **Sin cambios en código generado:** no editar `bakugan-recomp/recompiled/`.
