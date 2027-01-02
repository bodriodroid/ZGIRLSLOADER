# Filia, escenarios 3D y tema Navidad

Este código parte de la revisión `742023f` de ZGirlsLoader. Los archivos del juego se cargan desde tu propia carpeta de datos. El paquete de Navidad se instala por separado.

## Probar las entradas

1. En las opciones de desarrollador, activa **Entradas de luchadores**. Puedes desactivar **Intro de ronda** para ocultar la tarjeta de ronda y conservar las animaciones de entrada.
2. Inicia un combate local con Filia en ambos lados y elige dos colores distintos. El modo Entrenamiento omite las entradas.
3. Deja que terminen las animaciones o pulsa un botón de ataque para saltarlas. Al saltar deben quedar dos luchadoras, una por lado. Esa pulsación se consume durante la entrada.

Las pruebas cubren las variantes de tropiezo, reverencia y sombrero. Las repeticiones nuevas guardan el tiempo de entrada en `IntroGoTicks`. Las antiguas que omiten ese campo conservan la espera de 90 fotogramas de simulación.

## Probar los golpes

Con Filia mirando a la derecha, pulsa el botón junto con la última dirección. Invierte izquierda y derecha si cambias de lado. Estos resultados corresponden a un ataque aislado con los datos de Filia usados en las pruebas y a la distancia adecuada para cada variante.

| Movimiento | Mando | Impactos | Daño |
| --- | --- | ---: | ---: |
| Hairball débil | ↓ ↙ ← + LK | 3 | 1000 |
| Hairball medio | ↓ ↙ ← + MK | 4 | 1250 |
| Hairball fuerte | ↓ ↙ ← + HK | 6 | 1658 |
| Ringlet Spike medio | ↓ ↘ → + MP | 1 | 600 |

Para comprobar la defensa, mantén al segundo jugador alejándose del atacante. En la prueba de Hairball fuerte a corta distancia se registraron seis bloqueos y 400 de daño. Si el ataque queda fuera de alcance, el daño es cero.

## Arte de Filia y fondos

Coloca `filia.foit`, `filia.art` y `filia.art-pt` junto a las paletas en `characters/`. El sonido del personaje se lee de `filia.snd-wav`. Si falta `filia.art`, el cargador avisa y usa la pose de reposo del selector cuando está disponible. Esto mantiene visible a la luchadora, aunque algunas acciones se ven con la misma pose. El dibujo provisional se limita al cuerpo. Los efectos y las partes auxiliares conservan sus propias reglas de visibilidad.

En **Escenarios 3D**, selecciona **Sí** para probar la escena sin cambiar a 2D por rendimiento. **Auto** permite usar el fondo 2D disponible cuando el dibujo tarda demasiado. Si elegiste un fondo generado, cambia también la fuente del escenario a **Auto**.

| Escenario | Mallas cargadas | Mallas con esqueleto | Triángulos con textura en la prueba |
| --- | ---: | ---: | ---: |
| Boardwalk | 179 | 41 | 94 % |
| Entrenamiento | 28 | 26 | 100 % |

Los datos de Boardwalk usados en esta prueba carecían de seis texturas de personajes de fondo y sombras. Si las tienes, conserva en la carpeta de texturas del escenario los archivos `NPC_Atlas_01.dds`, `NPC_Atlas_02.dds`, `NPC_Atlas_03.dds`, `NPC_Atlas_01_Shadow.dds`, `NPC_Atlas_02_Shadow.dds` y `AnimShadow_Atlas_01.dds`.

## Instalar o quitar Navidad

1. Copia `Navidad.zip` sin extraer en `mods/resourcepacks/` dentro de la carpeta de datos. Evita duplicar el paquete como carpeta y como ZIP.
2. Con los mods habilitados, activa **Navidad** en la lista de paquetes de recursos y reinicia el cargador. La portada y el menú muestran la guirnalda, la nieve y el saludo navideño.
3. Para recuperar el saludo de Año Nuevo y los fuegos artificiales, desactiva el paquete y reinicia.

## Verificación del código

Para ejecutar las pruebas del núcleo con CMake desde la raíz del proyecto, ajusta las dos rutas a tus datos.

```sh
cmake -S . -B build -DZDROID_BUILD_VIEWER=OFF -DZDROID_SANITIZE=ON \
  -DZDROID_TEST_FOIT=/ruta/characters -DZDROID_TEST_STAGES=/ruta/stages
cmake --build build -j 4
ctest --test-dir build --output-on-failure
python3 -I tools/zloc_extract.py --check
```

La verificación local se hizo en Linux con GCC, AddressSanitizer y UndefinedBehaviorSanitizer en el núcleo, sin detección de fugas. Las pruebas visuales usaron el renderizador por software de SDL2. El video incluye un indicador de vida, daño e impactos preparado para la demostración. La compilación y el rendimiento en Android siguen pendientes de verificación. Consulta la [guía de compilación para Android](../../android/README.md).
