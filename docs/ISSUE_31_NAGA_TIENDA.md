# Issue 31 · Cierre al salir de la tienda tras mejorar a Naga

## Evidencia y alcance

El autor del [reporte público](https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-recomp/issues/31) indica una sesión con combates, compras, gestión del mazo, más combates y una nueva visita a la tienda. Según la aclaración que recibió el mantenedor por mensaje privado, mejoró a Naga antes del cierre. Incluir ese paso en la reproducción. Se desconoce qué estadística eligió y desde qué nivel.

El [registro adjunto](https://github.com/user-attachments/files/36833907/BakuganRecomp.log) corresponde a PAL BLES00758, versión 1.5.3.2, commit `40731da`. Confirma ocho entradas del mod incluido y el parche de tienda. La identidad del Bakugan mejorado procede del mensaje privado. Evitar atribuir el incidente al paquete local v7 Plasma, que es posterior.

## Hallazgos

- Al pasar al mapa se abre `b_s_map.past`. La pila incluye `0x27718C → 0x4AE64 → 0x2A0C78 → 0x2DE4E4 → 0x3EBF9C`. En el ELF PAL, la llamada en `0x2A0C74` solicita memoria para un recurso SPANI de interfaz. `0x2DE480` recibe cero del asignador y lanza `std::bad_alloc`. La lectura nula en `0x3D7968` aparece durante la ruta de aborto. El registro carece del tamaño solicitado y de las cabeceras del recurso.
- `store_patch.h` configura especie 66, Darkus 4, tienda 38, inventario 400 de 498 (índice desde cero), 470 G, estadísticas 40/40/40/30/40. Dragonoid base usa 340 G y 20/20/40/10/40. Ambos comparten los incrementos de 10 por estadística o 15 G y nueve precios, 45 250 BP en total.
- La simulación en memoria con la tabla PAL parcheada cubrió 106 642 secuencias legales de Naga hasta nivel 10 sin desbordamiento aritmético. No ejercita la carga gráfica. `0x25AE8C` llama directamente a `0x251D84` y `0x251F5C` a `0x2DC9C`. Comprobar la cobertura antes de confiar en un hook de registro indirecto. Al pasar de 4 a 5 se marca el desbloqueo del atributo (bit 11 para Darkus).

## Siguiente investigación

1. Con copias de guardado, comparar la secuencia del reporte con Naga, Dragonoid y una salida sin compra. Separar mejora de G, estadística y transición 4→5. Registrar versión, modo, nivel y BP antes y después. Mantener el límite nativo de 10. El [issue 32](https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-recomp/issues/32) trata otra solicitud.
2. Instrumentar la ruta efectiva de transacción y la carga `0x2A0C0C`. Capturar ID de recurso, tamaño total, primeras dos palabras de cabecera, tamaño solicitado, memoria libre y mayor bloque disponible. Validar orden y límites de los desplazamientos antes de calcular `tamaño - (segunda palabra - primera palabra)`. Distinguir petición inválida, fragmentación y recursos retenidos entre visitas.
3. Correlacionar con la salida de tienda, el guardado y la entrada al mapa. Comprobar si el fallo se reproduce solo con Naga. No ocultar la excepción ni cambiar precios o límites como mitigación sin evidencia. La validación en juego queda pendiente del usuario.
