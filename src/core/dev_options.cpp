#include "dev_options.h"
#include "zloc.h"

#include <algorithm>
#include <cstring>

#include <cstdlib>

#include "imgscale.h"
#include "savini.h"

namespace zengine {
namespace devopt {

namespace {
const Def kDefs[kCount] = {
    {"ZD_DEV_RES", "res", 4, {"Low", "Medium", "High", "Native"}, 3, "Render resolution"},
    {"ZD_DEV_TEXQ", "texq", 4, {"Low", "Medium", "High", "Maximum"}, 2, "Sprite quality"},
    {"ZD_DEV_FILTER", "filter", 2, {"Pixelated", "Smooth"}, 1, "Smoothing"},
    {"ZD_DEV_SHADOW", "shadow", 5, {"Off", "Low", "Medium", "High", "Game"}, 4, "Shadows"},
    {"ZD_DEV_STAGE", "stage", 3, {"Auto", "Portrait", "Generated"}, 0, "Stage backdrop"},
    {"ZD_DEV_UPSCALE", "upscale", 3, {"Off", "Smooth", "Enhanced"}, 2, "Backdrop upscaling"},
    {"ZD_DEV_PRELOAD", "preload", 3, {"Minimal", "Standard", "Full"}, 1, "Frame preloading"},
    {"ZD_DEV_FPS", "fps", 2, {"Off", "On"}, 0, "FPS counter"},
    {"ZD_DEV_BOXES", "boxes", 2, {"Off", "On"}, 0, "Hit / hurt boxes"},
    {"ZD_DEV_INTRO", "intro", 2, {"Off", "On"}, 1, "Round intro"},
    {"ZD_DEV_ENTRANCE", "entrance", 2, {"Off", "On"}, 1, "Fighter entrances"},
    {"ZD_DEV_INFO", "info", 2, {"Off", "On"}, 0, "Stage info overlay"},
    {"ZD_DEV_RAM", "ram", 2, {"Off", "On"}, 0, "RAM display"},
    {"ZD_DEV_GPUFX", "gpufx", 2, {"Off", "On"}, 0, "GPU effects (PAFX)"},
    {"ZD_DEV_NOLIMITS", "nolimits", 2, {"Off", "On"}, 0, "No Limits Screen"},
    {"ZD_DEV_STAGE3D", "stage3d", 3, {"Off", "Auto", "On"}, 1, "3D stages"},
    {"ZD_DEV_LIGHT", "light", 2, {"Off", "On"}, 1, "Stage lighting"},
    {"ZD_DEV_LOGOS", "logos", 3, {"D&N", "AG", "Both"}, 0, "Start-up logos"},
    {"ZD_DEV_LOADING", "loading", 2, {"Skullgirls", "ZGirlsLoader"}, 0, "Loading screen"},
    {"ZD_DEV_LOGO", "logo", 2, {"Altered", "Original"}, 0, "Logo"},
};

bool eqi(const std::string& a, const char* b) {
    const size_t n = std::strlen(b);
    if (a.size() != n) return false;
    for (size_t i = 0; i < n; ++i) {
        const char x = a[i] >= 'A' && a[i] <= 'Z' ? static_cast<char>(a[i] + 32) : a[i];
        const char y = b[i] >= 'A' && b[i] <= 'Z' ? static_cast<char>(b[i] + 32) : b[i];
        if (x != y) return false;
    }
    return true;
}

struct Str {
    const char* key;
    zloc::P t;
};
const Str kText[] = {
    {"dev", ZP("Developer Options", "Opciones de Desarrollador")},
    {"dev.desc", ZP("Resolution, sprite quality, shadows, stage backdrop, GPU effects and debug switches.", "Resolución, calidad de sprites, sombras, escenario, efectos GPU e interruptores de depuración.")},
    {"dev.res", ZP("Render resolution", "Resolución de render")},
    {"dev.res.d", ZP("How many pixels the picture is drawn with before it fills the window: Low 33%, Medium 50%, High 75%, Native 100%. Lower is faster.", "Con cuántos píxeles se dibuja la imagen antes de llenar la ventana: Baja 33%, Media 50%, Alta 75%, Nativa 100%. Menos = más rápido.")},
    {"dev.texq", ZP("Sprite quality", "Calidad de sprites")},
    {"dev.texq.d", ZP("How much of the fighters' art is kept: Low = quarter size, Medium = half, High = as much as the screen can show, Maximum = every pixel.", "Cuánto del arte de los luchadores se conserva: Baja = un cuarto, Media = la mitad, Alta = lo que la pantalla puede mostrar, Máxima = todos los píxeles.")},
    {"dev.filter", ZP("Smoothing", "Suavizado")},
    {"dev.filter.d", ZP("Smooth: sprites and stage are filtered and placed on sub-pixel positions. Pixelated: hard pixel edges.", "Suave: sprites y escenario filtrados y colocados con precisión de subpíxel. Pixelado: bordes duros.")},
    {"dev.shadow", ZP("Shadows", "Sombras")},
    {"dev.shadow.d", ZP("Off, Low (flat blob), Medium (soft blob), High (the fighter's own flattened silhouette) or Game (the silhouette fading with height like the PC game).", "Apagadas, Bajas (mancha plana), Medias (mancha suave), Altas (la silueta aplastada del luchador) o Juego (la silueta que se desvanece con la altura como en PC).")},
    {"dev.stage", ZP("Stage backdrop", "Fondo del escenario")},
    {"dev.stage.d", ZP("Auto: the stage's own 2D texture, else a generated stage. Portrait: the Character Select picture. Generated: always the generated stage.", "Auto: la textura 2D del escenario, si no un escenario generado. Portada: la imagen del selector. Generado: siempre el escenario generado.")},
    {"dev.upscale", ZP("Backdrop upscaling", "Escalado del fondo")},
    {"dev.upscale.d", ZP("For stage pictures smaller than the screen: Off, Smooth (plain filter) or Enhanced (bicubic 2x + light sharpening, done while loading).", "Para fondos más pequeños que la pantalla: Apagado, Suave (filtro simple) o Mejorado (bicúbico 2x + enfoque ligero, hecho al cargar).")},
    {"dev.preload", ZP("Frame preloading", "Precarga de cuadros")},
    {"dev.preload.d", ZP("Frames turned into textures behind the loading screen: Minimal (idle, walk), Standard (+ jumps, dashes, normals), Full (every frame, longer load).", "Cuadros convertidos en texturas tras la pantalla de carga: Mínima (reposo, caminar), Estándar (+ saltos, dashes, normales), Completa (todos, carga más larga).")},
    {"dev.fps", ZP("FPS counter", "Contador de FPS")},
    {"dev.fps.d", ZP("Shows the frame rate in a corner of the match.", "Muestra los cuadros por segundo en una esquina del combate.")},
    {"dev.boxes", ZP("Hit / hurt boxes", "Cajas de golpe / daño")},
    {"dev.boxes.d", ZP("Draws each frame's push (blue), hurt (green) and hit (red) boxes.", "Dibuja las cajas de empuje (azul), daño (verde) y golpe (rojo) de cada cuadro.")},
    {"dev.intro", ZP("Round intro", "Intro de ronda")},
    {"dev.intro.d", ZP("The \"Take N / Action!\" card before each round.", "La tarjeta \"Toma N / ¡Acción!\" antes de cada ronda.")},
    {"dev.entrance", ZP("Fighter entrances", "Entradas de luchadores")},
    {"dev.entrance.d", ZP("Each fighter's entrance animation at the start of a match.", "La animación de entrada de cada luchador al empezar el combate.")},
    {"dev.info", ZP("Stage info overlay", "Info del escenario")},
    {"dev.info.d", ZP("Prints which backdrop is used, its size, the render size and the sprite level on screen.", "Muestra qué fondo se usa, su tamaño, el tamaño de render y el nivel de sprites en pantalla.")},
    {"dev.ram", ZP("RAM display", "Pantalla de RAM")},
    {"dev.ram.d", ZP("Seven-segment readout of the memory the app uses (resident MB, peak, growth per minute) and the match's state hash, bottom right. Error codes show there on their own.", "Lectura de siete segmentos de la memoria que usa la app (MB residentes, pico, crecimiento por minuto) y el hash del combate, abajo a la derecha. Los códigos de error salen ahí solos.")},
    {"dev.gpufx", ZP("GPU effects (PAFX)", "Efectos GPU (PAFX)")},
    {"dev.gpufx.d", ZP("Colours the fighters and their floor shadows on the GPU with the PAFX effect programs (hue shift, super flash and darkening). Built on first use from your own Core; needs an OpenGL ES 2 renderer, otherwise it stays off.", "Colorea a los luchadores y sus sombras en la GPU con los programas de efectos PAFX (cambio de tono, destello y oscurecimiento de los supers). Se crea al primer uso con tu propio Core; necesita un renderer OpenGL ES 2, si no se queda apagado.")},
    {"dev.nolimits", ZP("No Limits Screen", "Pantalla sin límites")},
    {"dev.nolimits.d", ZP("In a fight, uses the phone's whole screen instead of the 16:9 picture: more of the stage shows at both sides (nothing is stretched), the HUD stays in the middle and the touch buttons sit at the real edges. Menus keep 16:9. A screen that is not wider than 16:9 is unchanged.", "En combate usa toda la pantalla del teléfono en vez de la imagen 16:9: se ve más escenario a los lados (nada se estira), la interfaz queda en el centro y los botones táctiles en los bordes reales. Los menús siguen en 16:9. Una pantalla que no es más ancha que 16:9 no cambia.")},
    {"dev.stage3d", ZP("3D stages", "Escenarios 3D")},
    {"dev.stage3d.d", ZP("Draws the stage as the 3D scene the PC game uses (meshes + textures from your own Core) instead of its flat picture, seen through the same camera. Auto falls back to the picture when the device cannot keep up or the stage's textures are missing; On never falls back for speed.", "Dibuja el escenario como la escena 3D que usa el juego de PC (mallas + texturas de tu propio Core) en vez de su imagen plana, vista con la misma cámara. Auto vuelve a la imagen si el dispositivo no puede con ello o faltan las texturas del escenario; Sí nunca vuelve por velocidad.")},
    {"dev.light", ZP("Stage lighting", "Iluminación del escenario")},
    {"dev.light.d", ZP("The stage's own lights colour the fighters like in the PC game: the stage's ambient colour, the warm / cold wash of its main light and a rim of light on the edges facing it. Off: fighters are drawn with their palette colours only.", "Las luces del propio escenario colorean a los luchadores como en el juego de PC: el color ambiente del escenario, el tinte cálido o frío de su luz principal y un borde de luz en los contornos que la miran. No: los luchadores se dibujan solo con los colores de su paleta.")},
    {"dev.back", ZP("Back", "Atrás")},
    // choice names
    {"dev.logos", ZP("Start-up logos", "Logos de inicio")},
    {"dev.logos.d", ZP("Which logos play after the photosensitivity warning. D&N: the loader's own (Destroyer And Nitro). AG: the game's original reel (Autumn Games, Hidden Variable, GGPO, OtterUI ...) read from your own data. Both: the original reel first, then D&N. The logos' jingle plays with either.", "Qué logos salen tras el aviso de fotosensibilidad. D&N: los del cargador (Destroyer And Nitro). AG: el reel original del juego (Autumn Games, Hidden Variable, GGPO, OtterUI ...) leído de tus propios datos. Ambos: primero el original y luego D&N. La música de los logos suena con cualquiera.")},
    {"dev.loading", ZP("Loading screen", "Pantalla de carga")},
    {"dev.loading.d", ZP("Skullgirls: the game's own loading screen (the bomb, LOADING... and the line drawings, from your Sprites folder). ZGirlsLoader: the loader's own (its logo on the wine backdrop with a bar). Applies at start-up and when a fight loads.", "Skullgirls: la pantalla de carga del propio juego (la bomba, LOADING... y los dibujos de línea, de tu carpeta Sprites). ZGirlsLoader: la del cargador (su logo sobre el fondo vino con una barra). Vale al arrancar y al cargar una pelea.")},
    {"dev.logo", ZP("Logo (Original Mode)", "Logo (Modo Original)")},
    {"dev.logo.d", ZP("Altered: the loader as it is (its own icon, mods and extra content). Original: the game's heart as the app icon and ORIGINAL MODE - the app restarts with mods, resource packs, custom stages and custom palettes switched off, as the game ships. Change it from the main menu (the home-screen icon only changes on Android).", "Alterado: el cargador tal cual (su ícono, mods y contenido extra). Original: el corazón del juego como ícono de la app y MODO ORIGINAL - la app se reinicia con mods, paquetes de recursos, niveles y paletas custom desactivados, como viene el juego. Se cambia desde el menú principal (el ícono de la pantalla de inicio solo cambia en Android).")},
    {"c.Altered", ZP("Altered", "Alterado")},
    {"c.Original", ZP("Original", "Original")},
    {"c.D&N", ZP("D&N", "D&N")},
    {"c.AG", ZP("AG", "AG")},
    {"c.Both", ZP("Both", "Ambos")},
    {"c.Skullgirls", ZP("Skullgirls", "Skullgirls")},
    {"c.ZGirlsLoader", ZP("ZGirlsLoader", "ZGirlsLoader")},
    {"c.Low", ZP("Low", "Baja")},
    {"c.Medium", ZP("Medium", "Media")},
    {"c.High", ZP("High", "Alta")},
    {"c.Native", ZP("Native", "Nativa")},
    {"c.Maximum", ZP("Maximum", "Máxima")},
    {"c.Pixelated", ZP("Pixelated", "Pixelado")},
    {"c.Smooth", ZP("Smooth", "Suave")},
    {"c.Off", ZP("Off", "No")},
    {"c.On", ZP("On", "Sí")},
    {"c.Game", ZP("Game", "Juego")},
    {"c.Auto", ZP("Auto", "Auto")},
    {"c.Portrait", ZP("Portrait", "Portada")},
    {"c.Generated", ZP("Generated", "Generado")},
    {"c.Enhanced", ZP("Enhanced", "Mejorado")},
    {"c.Minimal", ZP("Minimal", "Mínima")},
    {"c.Standard", ZP("Standard", "Estándar")},
    {"c.Full", ZP("Full", "Completa")},
};
}  // namespace

const Def& def(Id id) { return kDefs[std::clamp<int>(id, 0, kCount - 1)]; }

int indexOf(Id id, const std::string& stored) {
    const Def& d = def(id);
    for (int i = 0; i < d.nChoices; ++i)
        if (eqi(stored, d.choices[i])) return i;
    return d.def;
}

int Settings::spriteLevel(double pxPerArtPx) const {
    if (spriteFullSize) return 0;
    return spriteLevelFor(pxPerArtPx, spriteMinLevel);
}

Settings resolve(const std::function<std::string(const char* key)>& get) {
    Settings s;
    auto idx = [&](Id id) { return indexOf(id, get ? get(def(id).key) : std::string()); };
    static const double kRes[] = {0.33, 0.50, 0.75, 1.0};
    s.renderScale = kRes[idx(kRenderRes)];
    const int q = idx(kSpriteQuality);   // Low, Medium, High, Maximum
    s.spriteMinLevel = q == 0 ? 2 : q == 1 ? 1 : 0;
    s.spriteFullSize = q == 3;
    static const size_t kMB = 1024u * 1024u;
    static const size_t kCache[] = {48 * kMB, 96 * kMB, 160 * kMB, 320 * kMB};
    s.spriteCacheBytes = kCache[q];
    s.smooth = idx(kSmoothing) == 1;
    s.shadow = static_cast<ShadowMode>(idx(kShadows));
    s.stage = static_cast<StageSource>(idx(kStage));
    s.upscale = static_cast<Upscale>(idx(kUpscale));
    s.preload = static_cast<Preload>(idx(kPreload));
    s.fps = idx(kFps) == 1;
    s.boxes = idx(kBoxes) == 1;
    s.roundIntro = idx(kRoundIntro) == 1;
    s.entrances = idx(kEntrances) == 1;
    s.stageInfo = idx(kStageInfo) == 1;
    s.ramDebug = idx(kRam) == 1;
    s.gpuFx = idx(kGpuFx) == 1;
    s.noLimits = idx(kNoLimits) == 1;
    s.stage3d = static_cast<Stage3d>(idx(kStage3d));
    s.lighting = idx(kLighting) == 1;
    s.logos = static_cast<Logos>(idx(kLogos));
    s.loading = static_cast<LoadingScreen>(idx(kLoadingScreen));
    s.logo = static_cast<Logo>(idx(kLogo));
    return s;
}

std::string stored(const char* key) {
    if (!key) return {};
    std::string env = "ZDROID_";   // ZD_DEV_RES -> ZDROID_DEV_RES
    env += key + 3;
    if (const char* e = std::getenv(env.c_str())) return e;
    return SavIni::shared().get("options", key, "");
}

bool originalMode() {
    return indexOf(kLogo, stored(def(kLogo).key)) == static_cast<int>(Logo::Original);
}

std::string menuIni() {
    std::string t = "TopText: @own:dev\n";
    for (int i = 0; i < kCount; ++i) {
        const Def& d = kDefs[i];
        t += "Option:\nType: Setting\nText: @own:dev.";
        t += d.name;
        t += "\nDescription: @own:dev.";
        t += d.name;
        t += ".d\n";
        for (int c = 0; c < d.nChoices; ++c) {
            t += c == d.def ? "DefaultChoice: " : "Choice: ";
            t += d.choices[c];
            t += "\n";
        }
        t += "Keyword: ";
        t += d.key;
        t += "\n";
    }
    return t;
}

const char* text(const std::string& key, bool /*spanish*/) {
    for (const Str& s : kText)
        if (key == s.key) return zloc::tr(s.t);   // the language is zloc's; `spanish` is kept for the callers
    return nullptr;
}

}  // namespace devopt
}  // namespace zengine
