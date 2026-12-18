# Notas del .exe: dónde se dibuja cada personaje

Estudio hecho sobre `SkullGirls.exe` (x86 de 32 bits) con el decompilador de Ghidra; solo para entender el comportamiento, no se copia código.

## Marie, Boss Marie y Umbrella no tienen una rutina de dibujo propia

Las cadenas `Marie`, `Umbrella`, `BlackDahlia` y el hash `BossMarie` aparecen únicamente en estas funciones:

| Dirección | Qué hace |
|---|---|
| `0x515e60` | pregunta "¿es de los 4 personajes DLC (Annie, Umbrella, BlackDahlia, Marie)?" (comprobación de propiedad) |
| `0x581d30` | lista de archivos a precargar: escenarios de historia `Sound_Stage` (Annie), `Boardwalk` (Umbrella), `Speakeasy` (BlackDahlia), `HilgardCastle` + `HilgardCastle_Nightmare` (Marie), y `%s_Pal1..40` (sin 7, 8 ni 26 salvo BigBand) |
| `0x603bc0` | lista de personajes "especiales" |
| `0x63bec0`, `0x63c4b0` | barras de Hungern de Umbrella (HUD) |
| `0x63d640`, `0x63d990` | munición de Dahlia (HUD) |
| `0x58a190` (18 779 B; IDA no la tenía como función), `0x587290`, `0x589eb0`, `0x5a9fe0` | leen el hash global de BossMarie: lógica de partida (Survival jefe rojo/dorado, Challenge). Verificado por las referencias al dato, no por haber leído cada línea |
| `0x5331c0` | dificultad (`OPT_STR_SPDIFFICULTY`, `TRAINING_CPU_DIFFICULTY`); no referencia el hash de BossMarie |
| `0x58a150` | **no** es lógica: comparador de 64 bytes (campo +0x2f0). Una versión anterior de esta nota lo confundía con `0x58a190` |

El dibujo de sprites es genérico:

- `0x4a1cf0` dibuja cada sprite y elige la técnica del shader: `PaletteGradient`, `PaletteGradientNoLight` (el objeto no toma la luz del escenario), `PaletteGradientBigCharacters` y `SuperOutline` (destello de súper). La técnica `PaletteGradient8Bit` se registra en `0x580840` y `0x56e620`.
- Los parámetros del shader (`gPaletteTexture`, `gChowderPaletteIndex`, `gPaletteFX*`, `gSpritesPalette`) se registran en `0x562930` y las ~100 funciones de `0x412980..0x44c690`.
- Las texturas de paleta se crean en `0x5878f0` ("Create palette textures and init players").

Lo que cambia por personaje son datos: el `.foit`, el `.art`/`.art-pt` y las paletas `<nombre>_<N>p.dds`.

## Colores por defecto

En la preparación de la partida (`0x5878f0`) cada luchador empieza con el color 1 (se recorta a 1..N) sea cual sea su lado. Solo si el otro lado trae el mismo personaje con el mismo color, la partida cambia uno al azar entre los colores existentes de ese personaje (`0x451300`, con un generador congruencial lineal).

El cargador cargaba el lado 2 con la segunda paleta (`2p`) aunque los personajes fueran distintos: Annie salía rosa y Marie / Boss Marie con otros colores. Corregido en `play.cpp`: color 1 en ambos lados y solo en espejo el segundo lado toma otro color.

## Nombres que NO son de color

`EXTRAGRDOFFSET` (variable de script 142) es un desplazamiento de suelo (`YPOS = YPOS - EXTRAGRDOFFSET`), no de paleta. `ISBIGCHARACTER` (145) es la bandera que activa la técnica `BigCharacters`.
