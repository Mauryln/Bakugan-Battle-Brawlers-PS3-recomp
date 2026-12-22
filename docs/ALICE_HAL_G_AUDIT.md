# Alice y Hal-G como luchadores adicionales en BLES00758

El registro de arena del usuario confirmó los modelos 962 y 956 y los movimientos privados 1, 27 y 2. Queda pendiente comprobar visualmente el ajuste del cabello y escuchar los nuevos bancos en una partida.

## Inventario del disco

| Destino | Modelo D00 | Menú | Donante | Movimientos / archivos MoAni | Nombres Bip01 coincidentes |
| --- | --- | --- | --- | --- | --- |
| Alice 05 | 961, 962 y 5453 idénticos al descomprimir | 3376 propio | Jenny 16, modelo 950 | 33 / 22 | 32 de 53 |
| Hal-G 18 | 956, variante H 957 | Probar 3379 de Klaus | Klaus 09, modelo 929 | 33 / 22 | 41 de 56 |

Ambos destinos tienen cero entradas en sus directorios de combate player/motion y MoAni/player. El recuento compara cadenas Bip01 del modelo donante presentes en al menos un movimiento con las del modelo destino. No mide la jerarquía, la pose de referencia ni la calidad de la deformación.

Validar en combate la torsión de brazos, manos, cabello y anclaje de la esfera.

## Voces en español

Ejecutar desde la raíz con `python tools/audit_alice_hal_g.py`. Los WAV y voces.csv se generan en analysis/alice_hal_g, fuera de Git. Se cruzaron los primeros 16 caracteres de las etiquetas SNDP con los guiones de Alice. De 98 coincidencias, 50 son silencio digital y 48 tienen señal. Hay prefijos ambiguos y repeticiones. Se escucharon muestras seleccionadas.

| Corte | VCM | Intervalo en segundos | Uso sugerido |
| --- | --- | --- | --- |
| alice_entrada | 0648 | 0–0,44 | Saludo de selección |
| alice_reaccion | 0032 | 0–0,516 | Sorpresa al recibir un golpe |
| alice_reintento | 0283 | 0–1,126 | Reintento o provocación |
| alice_salida | 0653 | 1,23–2,223 | Despedida |
| hal_g_confirmacion | 0001 | 19,40–20,36 | Confirmación |
| hal_g_entrada | 0001 | 22,90–27,35 | Amenaza de presentación |
| hal_g_victoria | 0001 | 27,53–29,63 | Risa de victoria |
| hal_g_aprobacion_candidato | 0016 | 59,88–61,14 | «Muy bien», verificar hablante |

MEV000 solo tiene movimiento humano de Hal-G y se oye la misma voz en los tres cortes. MEV019 incluye a Masquerade y MEV025 a varios personajes. No atribuir la pista completa a Hal-G. Para el lanzamiento se usa un fragmento de VCM0661 de Alice y una pregunta de VCM0016 de Hal-G. Los tiempos son del audio fuente. La sincronización con el gesto queda pendiente.

## Prototipo opcional en test

Abrir [Alice-Hal-G.cmd](../Alice-Hal-G.cmd) desde el escritorio. Este acceso genera los recursos desde el disco local y llama a BakuganBrawlers.cmd con PS3_EXTRA_PLAYERS solo en ese proceso. Para jugar sin el complemento, abrir BakuganBrawlers.cmd directamente. La compilación PAL de Windows necesita BAKUGAN_LAN_BUILD para la interfaz del selector. La prueba prevista es multijugador local.

El generador amplía las ocho variantes PAL de chara_sel.dat en el archivo virtual. El grupo 54 conserva las 18 casillas y añade Alice y Hal-G al final de las filas con las máscaras de Masquerade y Klaus. Los grupos 24 y 40 reciben los retratos grandes. Se retiró la superposición gráfica.

Probar derecha desde Masquerade o Marduk y confirmar. El cursor conserva un índice válido del borde y el mod registra la columna adicional por mando. También se admite clic, F7 para Alice, F8 para Hal-G y F6 para cambiar de participante.

Al mover el cursor, el retrato y nombre muestran la casilla activa. La lectura en 0x1B5934 entrega al juego el mazo del personaje. Tras la actualización se comprueban el mazo y la confirmación del participante para guardar su identidad, incluso si el mando pasa a la CPU. La fase visual del marco puede terminar sin borrar la elección. La cancelación que devuelve el mazo a Random la libera.

Alice usa el mazo de Masquerade (5) y Hal-G el de Marduk (15). El selector permite usar los dos mazos aunque la historia aún bloquee a sus dueños. La autorización temporal se limita al selector y ambos mazos deben estar libres. Las casillas originales siguen disponibles, pero dos participantes no pueden compartir mazo. El HUD toma los retratos al cargar la textura g_256_3. No se guardan los extras en la partida.

El archivo virtual añade dos paquetes base y 66 movimientos privados en los índices 5557 a 5624. Los índices 5625 a 5658 contienen la variante de Alice para Ventus y los 22 siguientes son planos privados de Hal-G. El generador adapta raíces, canales, mallas y torsión de brazos. Los movimientos MoAni conservan los índices del disco. Los retratos grandes se renderizan desde las mallas y texturas del disco. Las casillas usan 360-data/Mods/alice.webp y 360-data/Mods/hal-g.png.

Alice usa 21 movimientos de Jewls (2, 9 a 21, 23, 24 y 28 a 32) y 12 de Jenny, incluida su presentación. Hal-G usa 33 de Klaus. El mod redirige las 22 cámaras PEN de cada mazo a las del gesto correspondiente cuando el extra está seleccionado. En la compilación PAL, la unidad 003 llama a extra_camera_load y conserva el cargador original en la unidad 000.

El cabello usa curvas de rotación sobre la pose propia de Alice con retraso respecto al giro de la cabeza. En Ventus se añade una oscilación más amplia precalculada. No se simulan colisiones de tela. El cabello y la barba de Hal-G también tienen movimiento secundario. Para el plano fijo de elección de esfera, Hal-G usa un 90 % de la escala ajustada. En los 22 planos de animación se reduce la distancia focal del 8 al 16 %.

El generador ajusta la escala uniforme de base según la distancia entre cabeza y pies en reposo. Para cada clave vertical de Bip01 calcula el apoyo más bajo de los dos pies mediante la jerarquía de huesos y conserva los saltos del donante. La prueba recorre las claves de los paquetes y los movimientos privados. Falta comprobar las suelas de las mallas y el encuadre en pantalla dividida, victoria y resultados en una partida.

El acceso Alice-Hal-G.cmd activa White Naga por defecto para esa ejecución. Con el mod Naga cargado, el tercer Bakugan de Hal-G pasa a ser Naga Darkus de 470 G antes de cargar los modelos de la arena. En 0xBFBF8 se sincroniza también la copia del retrato de 24 bytes creada en 0x8F584, conservando el dueño de la casilla. El cambio se limita al equipo temporal. Si se usa el lanzador normal, hay que activar también el mod de Naga.

Alice alterna tres cortes para el lanzamiento y otros tres para la aparición del Bakugan. Solo se avanza al abrir el audio correctamente. Se conserva la ruta anterior para paquetes sin los nuevos archivos.

El generador prepara 112 cortes WAV y SNDP en alemán, español, francés, inglés, italiano, neerlandés y sueco. El juego dispara las voces VCM y GV por evento. Se eliminó la reproducción paralela por animación. Las 56 copias de banco conservan la duración mediante remuestreo cuando la frase supera el espacio disponible. Los diálogos reutilizados pueden repetirse. Validar en el escritorio el saludo de Alice, la presentación de Hal-G y los eventos de lanzamiento y aterrizaje.

### Comprobaciones sin arrancar el juego

- `Alice-Hal-G.cmd --check` genera el paquete. `python tools/test_extra_players.py` comprueba las dos raíces, los 66 movimientos, los 112 WAV y la duración de 56 copias de banco.
- `tools/tests/extra_players_test.cpp` verifica el archivo virtual con el disco local, White Naga y Silent Naga. Requiere las dos carpetas locales de Naga.
- `tools/tests/extra_players_hooks_test.cpp` simula cuatro participantes y comprueba los pedidos de recursos de ambos extras y la ruta original de otros dos jugadores. Ambos fixtures usan clang-cl con /std:c++20 /EHsc /Ibakugan-recomp desde la raíz.
- `ninja -C bakugan-recomp/build BakuganRecomp.exe` compila en la configuración Release existente.

### Validación pendiente en el escritorio

Probar primero el audio del aviso de guardado, menú y primera cinemática. En multijugador local, elegir Alice, Hal-G, Jenny y Klaus. Comprobar que cada modelo corresponde a su participante, que las manos sueltan la esfera, que no se deforma el cuerpo y que coinciden las voces. Revisar cartas, HUD, sombras y efectos. Volver al menú y comprobar que las selecciones se limpian. No se ha validado una partida real.
