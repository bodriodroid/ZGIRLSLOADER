# ZGirlsMobile - Android build (arm64-v8a)

Builds the same C++ code as the desktop viewer: `libmain.so` (the loader, exports `SDL_main`) +
`libSDL2.so`, glued by SDL's own Java `SDLActivity` (compiled straight from the SDL checkout).

## Requirements

* JDK 17 (JDK 20 also works)
* Android SDK **platform 34**, **build-tools 34.0.0**, **NDK 26.1.10909125** (`ANDROID_HOME` or `local.properties`)
* an **SDL2 2.30.9** source checkout (`git clone --depth 1 --branch release-2.30.9 https://github.com/libsdl-org/SDL.git`)
* optional: `libdepotdownloader.so` in `app/src/main/jniLibs/arm64-v8a/` for the Steam screen
  (see `../tools/build_depotdownloader_android.sh`; **not** verified - NuGet/bionic runtime pack was never built)

## Build

```
cd android
./gradlew -PsdlDir=/path/to/SDL assembleDebug      # or set sdlDir=... in gradle.properties
```

Apk: `app/build/outputs/apk/debug/app-debug.apk`
Gradle wrapper pins 8.9; the Android Gradle Plugin is 8.7.3 (see `build.gradle`).

## Build record (carried over from an earlier session)

> The table below was written in an earlier session and could not be re-run in the latest sandbox: its egress policy blocks
> `dl.google.com`, Gradle and Maven (HTTP 403), so no SDK/NDK/AGP can be downloaded there. The later changes (launcher icon
> from `branding/logo_1024.png`, landscape-only: manifest `sensorLandscape` + `SDL_IOS_ORIENTATIONS` hint, notch theme)
> were only checked offline (XML well-formed, referenced resources exist, desktop build compiles). Build it with the
> GitHub Actions workflow or locally to confirm.

### Earlier record (SDK 34 / NDK 26.1.10909125 / Gradle 8.9 / AGP 8.7.3)

| check | result |
|-------|--------|
| `assembleDebug` | BUILD SUCCESSFUL (SDK 34 / NDK 26.1.10909125 / Gradle 8.9 / AGP 8.7.3 / JDK 20) |
| native libs in the apk | `lib/arm64-v8a/libmain.so`, `libSDL2.so`, `libc++_shared.so` |
| `libmain.so` symbols / deps | exports `SDL_main`; `NEEDED libSDL2.so, libc++_shared.so, liblog.so` |
| SDL JNI wiring | `libSDL2.so` exports 52 `Java_org_libsdl_app_*` symbols incl. `nativeRunMain`, `nativeSetupJNI` |
| the Play screen is inside the apk | `libmain.so` strings: `PLAY - CHOOSE YOUR FIGHTERS`, `CPU SKILL: *`, `TRAINING`, `DUMMY` |
| manifest | package `org.bodriodroid.zgirlsmobile` (antes `org.bodriodroid.sgloader`), minSdk 24, targetSdk 34, INTERNET, plus the storage permissions (`MANAGE_EXTERNAL_STORAGE`; read / write only on Android <= 12 / <= 10) that are asked for **only** when the player picks "use my folder without copying" (0.9.2; 0.9 / 0.9.1 had none) |

The module needs `android/app/build.gradle` and `android/app/CMakeLists.txt` (both in the repo): the first
one also compiles SDL's own Java (`SDLActivity`) straight out of the checkout, the second one includes the
top-level `CMakeLists.txt` so `libmain.so` is the same C++ as the desktop viewer.

**Not verified:** running on a real device (no device/emulator in the sandbox), and the DepotDownloader
child process (needs the bionic build above). Everything else is the same code path as the desktop build.

## Using it on a device

1. Install the apk. Nothing is asked at install or at start-up except INTERNET (for the Steam screen); the storage permission is only requested if you
   choose the second way below.
2. On first start the **setup** screen ("Your copy of the game", styled like the game's menu) asks for your game folder once. After you pick it
   it **looks first and tells you the cost before doing anything**: the packed size, the unpacked size, the free space on the phone, what will be
   written and what will stay free (the whole game is about 7 GB packed / 8 GB unpacked). A "Memory" block on the main screen always shows the free
   space and what the app already holds. What happens depends on what is in the folder:
   * **The game already unpacked** (`core`, `ui`, `stages`, `characters` ...): no `.gfs` is unpacked, that is already done. You choose:
     * **Copy into the app** (private copy, no permission): the Core part is sealed by the loader into one encrypted file
       (`files/fx/core.vault`, key = `pafx.key` of this install) and the plain copy is deleted; the rest (menus, stages, textures, characters) stays as a
       private copy in `files/data`. Resumable: what is already copied is not copied again. Shows how much it will write and refuses when the space is short.
     * **Use without copying (0 B more)**: Android asks for "all files access" for this app (Android 11+: the system page for the app; Android 7-10:
       the storage permission dialog) and the loader reads the folder where it is; `mods.ini` / the Steam download folder are written next to it.
       Only the folder's path is stored (`files/dataroot.txt`). Take the permission back any time in Android's settings; the loader then falls back
       to the app's own folder (it tries the folder, it does not guess).
   * **Only `.gfs` packages**: they are **unpacked directly from where they are** (the package is never copied first) into the app's own folder,
     `Android/data/org.bodriodroid.zgirlsmobile/files/unpacked_gfs/<package>/`, which the loader mounts by itself, no permission needed. The
     sizes come from each package's own index, so the numbers are exact before a byte is written. It is resumable (a file already there with the
     same size is kept, each file is written as `.part` and renamed), cancellable (Cancel / Back keeps what is done), keeps the screen on, keeps
     256 MB free and stops with a clear message when the space runs out. Code: `GfsExtract.java` (pure Java, checked against the C++ reader by
     `tests/java/GfsExtractCheck.java` in CI).
   * Neither: it says so and nothing is touched.
   "Continue without copying" skips all this; **long-press the app icon -> "Change game folder"** to redo it later; "Delete what was copied or
   unpacked" (asks first) frees the space again. Your original files are never changed. Details: `docs/CORE_VAULT.md`.
3. Data you put by hand in the app's own folder, `Android/data/org.bodriodroid.zgirlsmobile/files`, still works (no permission needed there)
   and is the default data folder of the Home screen. A path outside the app's own folders (e.g. `/sdcard/sg_dump`) is used only while the
   app can actually list it (i.e. with all files access); otherwise it is ignored and the app's own folder is used.
4. The Steam screen only works if `libdepotdownloader.so` was bundled; it runs the downloader from the app's
   `nativeLibraryDir` (hence `useLegacyPackaging = true` in `app/build.gradle`).

## Signing (developer name "Destroyer And Nitro")

The release APK is signed with a certificate whose subject is `CN=Destroyer And Nitro, O=Destroyer And Nitro`; the same name is on the
notice screen and the Core setup screen. CI makes the key like this:

* with the repository secrets `ZG_KEYSTORE_B64` + `ZG_KEYSTORE_PASSWORD` (+ optional `ZG_KEY_ALIAS`, `ZG_KEY_PASSWORD`) it signs with
  **your stable key**, so every build installs over the previous one. `tools/make_release_keystore.sh` makes that key and prints the values;
* without them it makes a key with the same name **for that build only** (the APK is right, but it must be uninstalled before the next one).

Locally: `./gradlew -PsdlDir=... -PzgStoreFile=... -PzgStorePassword=... -PzgKeyAlias=... -PzgKeyPassword=... assembleRelease`.

What a name can and cannot do: it is what the installer shows as "signed by". It does **not** make Android's "unknown developer" /
Play Protect warning go away by itself. Since September 2026 Google's *Android developer verification* ties a package name + signing key
to a registered developer (Android Developer Console; there is a free "limited distribution" account for hobbyists, up to 20 devices, no
ID or fee); an app not registered there still installs through the "advanced flow" on certified devices. To be "known", register
`org.bodriodroid.zgirlsmobile` with the SHA-256 of the signing certificate (`apksigner verify --print-certs`) there.

## Como sacar la APK (es)

1. **GitHub (lo mas facil, no instalas nada):** crea un repo, sube el contenido de esta carpeta, ve a *Actions -> android-apk ->
   Run workflow*. Al terminar, descarga el artefacto `zgirlsmobile-debug-apk` (adentro esta `app-debug.apk`) e instalala en el telefono.
2. **Android Studio:** abre la carpeta `android/`, instala SDK 34 + NDK 26.1.10909125, descarga SDL2 2.30.9
   (`git clone --depth 1 --branch release-2.30.9 https://github.com/libsdl-org/SDL.git`) y ejecuta
   `./gradlew -PsdlDir=/ruta/a/SDL assembleDebug`.

La app es solo horizontal (landscape, ambos sentidos) y usa el logo de `branding/` como icono.
