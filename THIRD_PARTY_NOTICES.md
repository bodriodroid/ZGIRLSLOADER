# Third-party notices

| Component | Where | License |
|---|---|---|
| **Oswald** (variable font, weight 500 rasterised into `src/app/credits_font.h` by `tools/gen_credits_font.py`) | `tools/fonts/Oswald-VariableFont_wght.ttf` | SIL Open Font License 1.1 - full text in `tools/fonts/OFL.txt` (it has to travel with the font and with anything derived from it) |
| **SDL2** (linked, not copied) | built from a checkout passed with `-DZDROID_SDL2_SOURCE_DIR` / `-PsdlDir` | zlib license |
| **font8x8** public-domain glyph bitmaps (debug/fallback text) | `src/app/font8x8_basic.h` | Public domain |
| **Gradle wrapper** | `android/gradle/wrapper/` | Apache License 2.0 |
| **stb_image** v2.34 (Sean Barrett; reads .jpg / .bmp / .tga / .gif / .psd / .pnm and the PNGs the small reader refuses; commit `6b5799b`) | `third_party/stb/stb_image.h` (unmodified), compiled in `src/core/stb_impl.cpp` | MIT or public domain, your choice - `third_party/stb/LICENSE` |
| **OtterUI** 1.3.6.3 runtime (Lloyd Tullues, 2013; from ppiecuch/OtterUI, commit `07149c9`) - the scene library the game's `.gbs` files belong to; the app draws scenes with it next to its own reader (CMake `ZDROID_OTTERUI`) | `third_party/otterui/` (unmodified, minus utf8proc's tables), adapter in `src/otter/` | MIT - `third_party/otterui/LICENSE.txt` |
| **utf8proc** 1.1.5 (Public Software Group e. V., 2009; part of OtterUI's sources) - only `utf8proc_iterate` / `utf8proc_encode_char` and their neighbours, copied unchanged | `src/otter/utf8proc_lite.cpp`, header in `third_party/otterui/src/utf8proc/` | MIT (the licence text is at the top of the file) |

The readers in `src/core/gbs_*.cpp` are still an independent implementation of the same scene format (the app's own, lighter reader); the
comparison between the two is a viewer option (`--otter-compare`), not something that ships with the game's data.

Skullgirls and everything in the game's data belong to Lab Zero Games and their respective authors; none of it is part of
this repository.
