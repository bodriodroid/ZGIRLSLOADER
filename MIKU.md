# ZGirlsLoader con Charselect para personajes añadidos

Este paquete contiene el código fuente del cargador que acompaña a Miku.
Se basa en la copia de ZGirlsLoader suministrada, revisión
`a42a5bda28af0d6b6c7fa0747b18041e7b50ee6d`. El mod de combate se distribuye
por separado en `Miku-ZGirlsLoader.zip`.

## Uso

1. Compila esta carpeta como el proyecto original. Si ya tienes una copia de esa
   revisión con cambios propios, puedes integrar únicamente los cuatro archivos
   de `src/app` indicados más abajo.
2. Para Android sigue [android/README.md](android/README.md). Con los requisitos
   de ese documento instalados, entra en `android` y ejecuta
   `./gradlew -PsdlDir=/ruta/al/codigo/de/SDL assembleDebug` con tu ruta a SDL2.
   El resultado se escribe en `android/app/build/outputs/apk/debug/app-debug.apk`.
   Para escritorio sigue el [README del proyecto](README.md).
3. En la carpeta de datos del juego copia el ZIP del personaje en
   `mods/modscustom/`. Reinicia el cargador y selecciona a Miku en Versus o
   Entrenamiento. Sus controles están en `Miku-Guia.txt` dentro del mod.

El cargador original del proyecto ya permite combatir con Miku, pero crea una
tarjeta automática con la pose de pie. Esta variante reconoce el material
gráfico de cada mod en el selector normal. La pose del pedestal sigue usando
el color elegido. La ficha usa una ilustración fija, como las demás del menú.

## Qué cambia

- `src/app/custom_cards.cpp` y `src/app/custom_cards.h` recargan los recursos del
  personaje antes de componer el selector. Cada textura ausente se sustituye
  individualmente por la que dibuja el cargador. Se conserva la validación
  previa al montaje de mods.
- `src/app/charselect.cpp` y `src/app/charselect.h` usan la voz de confirmación
  de cada lado cuando falta la animación de sonido del personaje en la escena.
  Admiten `UISound/charconfirm.miku.p1.wav`, su equivalente para P2 y las rutas
  bajo `UISound/JP_chars/`.

El cambio sirve para cualquier personaje añadido. Los archivos de Miku se
encuentran en `ui/Win/Textures/charselect/` del mod.

| Archivo | Uso | Píxeles |
| --- | --- | --- |
| charselect_select_icons_miku01.dds | Casilla normal | 102 × 105 |
| charselect_select_icons_miku02.dds | Casilla resaltada | 102 × 105 |
| charselect_select_icons_miku03.dds | Casilla bloqueada | 102 × 105 |
| charselect_portraits_miku01.dds | Portada con borde curvo | 939 × 612 |
| charselect_portrait_name_miku01.dds | Logo de la portada | 514 × 144 |
| charselect_pedestal_name_miku01.dds | Nombre con alas | 450 × 118 |
| data_charcoin_miku_glow01.dds | Moneda de selección | 90 × 90 |
| charselect_data_charcoin_miku01.dds | Variante sin brillo | 90 × 90 |

## Comprobaciones y límites

Se probó la carga del ZIP, la selección en ambos lados, los doce colores,
las siete texturas activas y el reemplazo de una imagen ausente. La octava es
una variante auxiliar. Se probaron combates con el motor C++ en Linux.
La compilación de Android y la ejecución en teléfono quedan sin comprobar.

Las capturas se obtuvieron leyendo los fotogramas de SDL2 en Linux. Se invocaron
las escenas Charselect.gbs e InGame.gbs desde un programa de prueba. En el
vídeo se enviaron secuencias de botones a combates locales independientes de
Miku contra Miku, con diferentes colores y una barra inicial. Se usaron los
fondos estáticos del selector de escenarios porque el material proporcionado
incluía las imágenes de esos escenarios. Las voces y efectos se sincronizaron
con los eventos que emitió el motor a 60 cuadros por segundo.
