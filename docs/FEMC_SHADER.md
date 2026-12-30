# FemC 1.5.3.4 · DLL nativa y actualizaciones

La compilación 1.5.3.4 incorpora una interfaz para actualizar el personaje desde BakuganFemC.dll. No hace falta enlazar BakuganRecomp ni BakuganLauncher al cambiar la implementación de la DLL. El usuario conserva la casilla de FemC en Mods. Arena Enhancement es independiente.

## Compatibilidad EU y USA desde FemC 1.3

El parámetro `--dual-region` de `tools/package_femc_runtime.py` mantiene `region` en `BLES00758` para lectores PAL y añade `region_us` con valor `BLUS30356`. Solo se admite la DLL nativa con la ABI 1. Los catálogos duales usan `pal_only: false` desde 1.3. Los ZIP anteriores siguen siendo PAL. Un catálogo PAL anterior permite instalar el ZIP dual local desde el lanzador actualizado.

USA requiere compilar el port y el lanzador con los cambios regionales. El ejecutable estadounidense previo excluye la carga de la DLL y varios enlaces del personaje. La etiqueta de versión por sí sola no garantiza compatibilidad. El ZIP incluye una actualización acumulativa para una instalación base de FemC y conserva los bancos de voz locales.

## Preparar un único ZIP

Desde la raíz con el árbol Release de Ninja y clang-cl ya configurado, elegir una versión superior a la instalada y una ruta de salida nueva.

    python tools/package_femc_runtime.py 1.2.1 diagnostics/FemC-1.2.1.zip

Para incluir archivos propios, preparar una carpeta aparte con las rutas relativas que deben añadirse o sustituirse. Por ejemplo, un modelo original en tops/top_00.glb y, si cambian las rutas, character.json.

    python tools/package_femc_runtime.py 1.2.2 diagnostics/FemC-1.2.2.zip --assets ruta/a/archivos_propios

El script inicializa el entorno de Visual Studio que usa CMake, compila únicamente el objetivo BakuganFemC, empaqueta mod.json, DLL y archivos opcionales, verifica el ZIP e imprime SHA-256. Para usar una DLL ya compilada se admite --dll ruta/BakuganFemC.dll. No usar la carpeta del perfil ni incluir bancos, voces, texturas o mallas derivadas del disco. Los formatos aceptados para archivos propios son .glb, .png, .json y .anim. La extensión .anim solo sirve para transporte. Cada formato de animación nuevo necesita su lector y reglas de reproducción en la DLL.

El ZIP incremental requiere una instalación FemC válida. Conserva los archivos locales ausentes del ZIP, incluidas las voces. Para retirar un modelo antiguo quitar su referencia en character.json. La instalación comprueba los hashes de los archivos entregados antes de completar la carpeta temporal y realizar el cambio. El catálogo mantiene id y kind female_mc, min_port_version 1.5.3.4 y zip_prefix female_mc/. El mod.json interno usa kind femc_native y package runtime_update. Los ZIP de datos anteriores siguen usando el renderizador integrado. No usar package_femc_shader.py para distribuir la DLL nativa como paquete de datos.

Cerrar el juego antes de actualizar. En el launcher 1.5.3.4 usar Mods → Protagonista femenina → Instalar ZIP o el botón de actualización cuando esté publicado. Un paquete nativo ejecuta código con los permisos del jugador. Instalar únicamente de una fuente de confianza. Para probar el paquete instalado iniciar el launcher sin sobrescribir NATIVE_CHAR_MANIFEST. El acceso de diagnóstico apunta deliberadamente a una candidata aparte.

## Qué editar en la DLL

- [runtime.cpp](../bakugan-recomp/plugins/female_mc/runtime.cpp) recibe la pose evaluada por el juego, huesos, selectores, cámara, luces, campo y contador de flips. Runtime::draw es el punto para procesar la animación visual del personaje. Pasar una copia local de la pose si se quiere modificarla. Nunca escribir en el snapshot del juego. Puede haber varias llamadas para un mismo flip. El código por defecto conserva todas las animaciones originales.
- [modular_character.cpp](../bakugan-recomp/native_char/modular_character.cpp) selecciona piezas del modelo, máscaras, colores y expresiones. [gltf_loader.cpp](../bakugan-recomp/native_char/gltf_loader.cpp) lee mallas y texturas. [skeleton_retarget.cpp](../bakugan-recomp/native_char/skeleton_retarget.cpp) calcula las matrices de skinning. [editor_icons.h](../bakugan-recomp/native_char/editor_icons.h) resuelve iconos.
- [character.hlsl](../bakugan-recomp/plugins/female_mc/character.hlsl) controla el viento, el movimiento secundario y los materiales. El recurso 101 contiene el HLSL. La compilación actual usa VSMain, VSOutline, PSMain y PSOutline. Un tick negativo corresponde al pelo, positivo a falda y cero a ausencia de viento. El recurso 102 identifica la interfaz nativa.
- [femc_abi.h](../bakugan-recomp/native_char/femc_abi.h) define el contrato x64. Mantener las disposiciones binarias de FemcApi, FemcFrame, CharRenderParams, McSelectors, McDrawSnapshot y McBoneTable. Los punteros de cada draw son prestados. La DLL crea y destruye su estado. Las funciones de interfaz no deben propagar excepciones. No cambiar el contrato al optimizar el port. El host conserva la captura RSX, la lectura de datos del juego y la decisión de cuándo dibujar.

El port entrega las matrices evaluadas, no el identificador ni la línea temporal de cada clip de PS3. Los cambios de lógica de batalla, colisiones de juego, nuevos eventos del motor o datos ausentes de la interfaz requieren ampliar el host. El ZIP no reactiva motion_v12 ni battle_motion.py.

## Verificación sin iniciar el juego

    bakugan-recomp/build/ModCatalogTest.exe
    bakugan-recomp/build/CharacterPreview.exe --manifest ruta/character.json salida --ventus --native-femc

El visor solo ejecuta la DLL con la opción explícita y el mod.json nativo. Confirmar en stderr el mensaje [FemC] native ABI 1 loaded. La carga válida del shader por sí sola no acredita que se haya cargado la DLL nativa. Una biblioteca ausente o con interfaz incompatible puede usar el renderizador integrado. El control de versión no protege frente a código nativo malicioso o fallos durante su ejecución.
