# Qué hace el exe y aún no está en ZGirlsMobile / ZGirlsLoader

Resultado de revisar `SkullGirls.exe` (cadenas, nombres de acción `ACT_*` / `OPT_*`, archivos `.ini` / `.gbs` que pide, y las funciones grandes). Es una lista de trabajo, no una promesa: marco con ✔ lo hecho, ◐ lo parcial, ✘ lo que falta y ⛔ lo que no se puede sin servicios del juego original (Steam, servidores).
Solo se estudia el comportamiento del exe; el código del cargador es propio. Estado a 2026-12-24.

| Área | En el exe | En el cargador |
|---|---|---|
| Survival (`ACT_SURVIVAL`, `survival.ini`, `SurvivalMain.stm`) | 18 peleas, vida arrastrada, jefes rojo/dorado | ✔ (ver `CAMBIOS_ZGIRLS.md`, incluido el cierre con la tarjeta `SurvivalEnd.stm`); ✘ récords |
| Arcade, Versus local, Quick Match, Story, Tutorial, Trials, Desafíos, Galería, Movelists, Opciones, Controles | sí | ✔ / ◐ (según las filas de la tabla de acciones de `menu.cpp`) |
| Menú de pausa por modo (`pausemenu*.ini`, `pausemenutr`, `pausemenuvs`, variantes `_trial`) | uno por modo | ◐ filas por modo (versus, entrenamiento, arcade/historia, lecciones, replays); los `.ini` exactos no están en los datos locales y faltan las variantes `_trial` |
| Opciones de entrenamiento (`trainingopt.ini`, `trainingoptInGame.ini`): hitboxes, entradas, bloqueo/tech/contra-golpe del maniquí, undizzy, hambre, barra de aturdimiento, macros, atajos | amplio | ◐ página «Training Options...» (maniquí quieto/agachado/salta/bloquea, dificultad CPU, super llena, historial de entradas, hitboxes); ✘ tech/contra-golpe, regeneración de vida, hambre/munición, macros, atajos |
| Barra de Drama / aturdimiento (Stun bar) en el HUD | sí | ✔ (animación del HUD del juego; tabla de `_dizzy_values.ini` o 15/20/30; ✘ solo llena desde la etapa 3 del combo) |
| Replays (`/Replays/round_%04d.rnd`, Replay Theater) | grabar y reproducir | ✔ local (Extras → Replays; no lee ni escribe los archivos del exe; falta: velocidad, compartir, grabar Arcade/Survival) |
| Equipos guardados «Entourage» (`OPT_STR_SAVEDTEAM_*`, 6 huecos) | sí | ✔ (texto propio en el mismo sitio; sin assist) |
| Voces por personaje (`OPT_STR_CHARVOICE_*`, `voiceSettings*.ini`) | sí | ✔ página Voice Settings, volumen, paquete alternativo y japonés por luchador y para el locutor (según los bancos que traigan tus datos) |
| Sonido en combate (bancos `.snd-wav`: voces, efectos, chispas, locutor) | sí | ◐ suena en el motor dirigido por datos; ✘ tono y posición del banco, locutores femenino/soviético/dazed, `CharacterDeath` |
| Selector de música (`bgmselect.ini`) | sí | ✔ «Music Select» en la lista del juego (Start / M en la Galería); el `bgmselect.ini` exacto no está en los datos locales, las filas son las del catálogo de música |
| Pantallas de logros / marcadores (`achievementsQuit.ini`, `leaderboard*.ini`) | Steam | ⛔ / ✘ logros locales |
| Notas de parche, ayuda, `alphainfo.ini`, `patchnotes.ini`, `tags.ini`, `opponentinfo.ini` | sí | ✘ |
| Online: lobbies, ranked (`lobby*.ini`, `ranked.ini`, TrueSkill), GGPO sobre Steam | sí | ⛔ (el netcode GGPO propio existe, sin Steam) |
| Escenarios 3D, expansión del plantel, arte de galería | datos | ✘ depende de los archivos del usuario |
| `.gbs` de Otter que el cargador aún no usa | solo `GenericLoader.gbs` entre los no usados | ◐ |

Notas:
- Los inventarios por función (qué hace cada función del exe, por carpetas) están en el `.zip` privado que se entregó aparte; esta tabla sale de ahí.
- Orden de trabajo propuesto (verificable con los datos locales): Survival (hecho) → opciones de entrenamiento (hecho en parte) → replays locales (hecho) → barra de aturdimiento (hecho) → equipos guardados (hecho) → selector de música (hecho) → voces por personaje y sonido en combate (hecho) → variantes del menú de pausa (hecho, sin `_trial`).
