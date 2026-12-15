// launcher_icon.h - the app's icon on the home screen / app drawer (Android): the Developer option "Logo" switches it between the loader's own
// ("Altered") and the game's heart ("Original").  The two icons are the two launcher aliases of AndroidManifest.xml; this enables one and disables the
// other without closing the app.  Other platforms have no such icon to switch.
#pragma once

namespace zengine {
namespace launcher {

// true = the "Original" icon (the heart), false = the loader's own.  Returns false when nothing could be switched (not Android, or the system refused).
bool setOriginalIcon(bool original);

}  // namespace launcher
}  // namespace zengine
