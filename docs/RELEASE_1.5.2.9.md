# Bakugan Battle Brawlers Recomp 1.5.2.9

## Cambios desde 1.5.2.7

- Cinemáticas en tiempo real con ritmo nativo y compilación de shaders mediante DXC con respaldo FXC. Se corrigen huecos en las sombras de estas escenas.
- Haos recupera el desenfoque radial del rugido. D3D12 conserva la imagen anterior a resolución interna y compone el efecto antes de dibujar la mira.
- Las seis arenas reciben efectos ambientales procedurales durante el turno humano y de CPU, con o sin SMAA. Pyrus añade calor, Aquos gotas, Ventus ráfagas, Subterra polvo, Haos destellos dorados y Darkus una sombra circular. PS3_ARENA_FX=0 permite desactivarlos.
- La pestaña Mods del launcher permite instalar y alternar la banda sonora opcional de Nintendo DS y la original de PS3. Incluye soporte para el bucle completo del menú. Las pistas ausentes usan el audio original. Se conservan las voces y efectos. El paquete musical se descarga por separado y se verifica con SHA-256.
- Desde Mods se puede instalar, abrir y quitar el editor de partidas 1.1. Se incluyen sus fuentes en el repositorio. RecompLauncher permite configurar, instalar y retirar el mod musical.
- Durante la rodada, Cruz/A activa el salto en los tres modos de movimiento. Se estabiliza el eje vertical y se puede alternar el control con R2/RT por pulsación. El juego identifica al jugador activo en cada turno.

## Cambios acumulados desde 1.5.2

- Pantalla completa sin bordes y relación 16:9 centrada para evitar estiramiento por HDMI. Resolución interna de 720p, 1080p por defecto, 1440p o 2160p. F12 indica el tamaño interno y de salida. Se mantienen SMAA y generación de cuadros FSR 3.1 a 720p en batallas compatibles. Se retiran FSR 1.0 y su ajuste de nitidez.
- Escalado de escena, profundidad, reflejos y posprocesado. Filtrado de bordes del HUD, retratos HD a 2×, presupuesto de texturas por modelo y atlas de botones localizados. Herramientas actualizadas para generar y distribuir el pack HD.
- Sincronización del audio durante bloqueos temporales del host. Ajustes de sesgo y muestreo de sombras y correcciones de pases de profundidad sin color.
- Variantes de los seis atributos en las 38 ranuras de tienda, con recoloración 2D y 3D, retratos y geometría corregidos. Preyas, Angelo y Diablo mantienen su restricción de compra Aquos. Se corrige la precarga de retratos de Attribute Roulette.
- Mejoras de sacudida sin giroscopio, selección de teclado y ratón, reconexión de mandos y selector de guardado. Aviso de actualizaciones en el launcher.
- Se actualizaron las guías de compilación, los parches del toolkit, la generación de overlays de audio, las herramientas de diagnóstico de shaders, cinemáticas y combate, las pruebas y la documentación bilingüe con capturas.
