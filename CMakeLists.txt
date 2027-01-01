cmake_minimum_required(VERSION 3.16)
project(ZGirlsLoader VERSION 0.1.0.1 LANGUAGES C CXX)   # ZGirls Loader (engine: ZDroid-Engine)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(ZDROID_BUILD_TESTS  "Build the unit tests"        ON)
option(ZDROID_BUILD_VIEWER "Build the SDL2 viewer"       ON)
option(ZDROID_SANITIZE     "Build everything with AddressSanitizer + UndefinedBehaviorSanitizer (CI / debugging)" OFF)
option(ZDROID_FUZZ         "Build the libFuzzer harness (clang) instead of the fuzz smoke test" OFF)
option(ZDROID_OTTERUI      "Build the real OtterUI runtime (third_party/otterui, MIT) as an optional module next to the app's own .gbs reader" ON)
option(ZDROID_FIGHT_MODE   "Expose the fight mode (Play screen) in the menu (real .foit moves, 60 Hz) - on by default" ON)
set(ZDROID_SDL2_SOURCE_DIR "" CACHE PATH "SDL2 source tree to build as a subproject (otherwise find_package(SDL2))")
set(ZDROID_TEST_DATA "" CACHE PATH "Folder holding the extracted game zips (core/, Win/, ui/) for data tests")
set(ZDROID_TEST_FOIT "" CACHE PATH "Folder with filia.foit (or characters/filia.foit) for the fight runtime test")
set(ZDROID_TEST_ORACLE "" CACHE PATH "Folder produced by tests/oracle/gen_oracle.py")
set(ZDROID_TEST_CHAR "" CACHE PATH "Folder with a real character's .foit/.art/.art-pt/_1p.dds")
set(ZDROID_TEST_MSB "" CACHE PATH "Folder holding real *.sgs.msb / *.sga.msb / *.sgm.msb assets")
set(ZDROID_TEST_MUSIC "" CACHE PATH "Folder with the real menu_intro.wav + menu_loop.wav (audio tests)")

if(ZDROID_SANITIZE AND NOT ANDROID AND NOT MSVC)
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=undefined)
  add_link_options(-fsanitize=address,undefined)
endif()

# ---- Lua 5.1.5 (MIT, third_party/lua51): runs the game's own training / tutorial / trial scripts (src/core/lua_host.*)
add_library(zlua STATIC
  third_party/lua51/lapi.c third_party/lua51/lcode.c third_party/lua51/ldebug.c third_party/lua51/ldo.c third_party/lua51/ldump.c
  third_party/lua51/lfunc.c third_party/lua51/lgc.c third_party/lua51/llex.c third_party/lua51/lmem.c third_party/lua51/lobject.c
  third_party/lua51/lopcodes.c third_party/lua51/lparser.c third_party/lua51/lstate.c third_party/lua51/lstring.c third_party/lua51/ltable.c
  third_party/lua51/ltm.c third_party/lua51/lundump.c third_party/lua51/lvm.c third_party/lua51/lzio.c third_party/lua51/lauxlib.c
  third_party/lua51/lbaselib.c third_party/lua51/ldblib.c third_party/lua51/lmathlib.c third_party/lua51/lstrlib.c third_party/lua51/ltablib.c)
target_include_directories(zlua PUBLIC third_party/lua51)
set_target_properties(zlua PROPERTIES POSITION_INDEPENDENT_CODE ON C_STANDARD 99)
target_compile_options(zlua PRIVATE $<$<OR:$<C_COMPILER_ID:GNU>,$<C_COMPILER_ID:Clang>,$<C_COMPILER_ID:AppleClang>>:-w>)

# ---- core library: no platform dependencies
add_library(zengine_core STATIC
  src/core/lua_host.cpp
  src/core/lesson.cpp
  src/core/lesson_data.cpp
  src/core/vfs.cpp
  src/core/vault.cpp
  src/core/gfs.cpp
  src/core/zipread.cpp
  src/core/png_read.cpp
  src/core/image_any.cpp
  src/core/stb_impl.cpp
  src/core/pack_changes.cpp
  src/core/pack_merge.cpp
  src/core/art_write.cpp
  src/core/foit_write.cpp
  src/core/mugen_foit.cpp
  src/core/mugen_moves.cpp
  src/core/mugen.cpp
  src/core/chord_assist.cpp
  src/core/pc_input.cpp
  src/core/palfx.cpp
  src/core/screen_layout.cpp
  src/core/text_formats.cpp
  src/core/gbs.cpp
  src/core/gbs_scene.cpp
  src/core/gbs_anim.cpp
  src/core/gbs_text.cpp
  src/core/gbs_arc.cpp
  src/core/menu_list_anim.cpp
  src/core/art.cpp
  src/core/fighter_light.cpp
  src/core/colour_edit.cpp
  src/core/fav_colours.cpp
  src/core/foit.cpp
  src/core/foit_vm.cpp
  src/core/foit_rt.cpp
  src/core/foit_duel.cpp
  src/core/dds.cpp
  src/core/msb.cpp
  src/core/warp.cpp
  src/core/sgmesh.cpp
  src/core/sgscene.cpp
  src/core/sganim.cpp
  src/core/stage3d.cpp
  src/core/level.cpp
  src/core/fight.cpp
  src/core/moveset.cpp
  src/core/duel.cpp
  src/core/arcade.cpp
  src/core/survival.cpp
  src/core/replay.cpp
  src/core/replay_store.cpp
  src/core/zloc.cpp
  src/core/touch_pad.cpp
  src/core/modloader.cpp
  src/core/modsdir.cpp
  src/core/errcode.cpp
  src/core/modcheck.cpp
  src/core/ramprobe.cpp
  src/core/savini.cpp
  src/core/saved_teams.cpp
  src/core/char_voices.cpp
  src/core/snd_bank.cpp
  src/core/music_lib.cpp
  src/core/fight_script.cpp
  src/core/hud_portrait.cpp
  src/core/imgscale.cpp
  src/core/dev_options.cpp
  src/core/palmod.cpp
  src/core/palgen.cpp
  src/core/gamedata.cpp
  src/core/menu_data.cpp
  src/core/spr_tiles.cpp
  src/core/story.cpp
  src/core/steam_dl.cpp
  src/core/steam_proc.cpp
  src/core/steam_task.cpp
  src/fx/aead.cpp
  src/fx/pafx.cpp
  src/fx/fx_tuning.cpp
  src/fx/fx_math.cpp
  src/fx/fx_glsl.cpp
  src/fx/fx_pack.cpp
  src/fx/fx_store.cpp
  src/fx/super_fx.cpp)
target_include_directories(zengine_core PUBLIC src/core src/fx)
target_include_directories(zengine_core PRIVATE third_party)   # stb/stb_image.h (src/core/stb_impl.cpp, image_any.cpp)
find_package(Threads REQUIRED)
target_link_libraries(zengine_core PUBLIC Threads::Threads zlua)
# GCC 8 (Debian Buster / older ArkOS-compatible toolchains) implements C++17
# std::filesystem in the separate stdc++fs library.
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 9)
  target_link_libraries(zengine_core PUBLIC stdc++fs)
endif()
# stb_image is third-party code: built without warnings
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  set_source_files_properties(src/core/stb_impl.cpp PROPERTIES COMPILE_OPTIONS "-w")
endif()
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  # keep the palette maths bit-identical to the Python reference (no fused multiply-add)
  target_compile_options(zengine_core PRIVATE -ffp-contract=off -Wall -Wextra)
endif()

# Command-line tools: host only.  The Android build only needs libmain.so, so
# skipping them keeps the APK build (and the .so list) small.
if(NOT ANDROID)
  add_executable(zdroid_probe src/tools/zdroid_probe.cpp)
  add_executable(zdroid_gfs src/tools/zdroid_gfs.cpp)
  target_link_libraries(zdroid_gfs PRIVATE zengine_core)
  add_executable(zdroid_pafx src/tools/zdroid_pafx.cpp)
  target_link_libraries(zdroid_pafx PRIVATE zengine_core)
  target_link_libraries(zdroid_probe PRIVATE zengine_core)

  # What the fight runtime makes of a character's .foit (missing states, the 18 normals, timeline sanity).
  add_executable(zdroid_moves src/tools/zdroid_moves.cpp)
  target_link_libraries(zdroid_moves PRIVATE zengine_core)
  add_executable(zdroid_cmds src/tools/zdroid_cmds.cpp)
  target_link_libraries(zdroid_cmds PRIVATE zengine_core)
  add_executable(zdroid_stages src/tools/zdroid_stages.cpp)
  target_link_libraries(zdroid_stages PRIVATE zengine_core)
  add_executable(zdroid_gbs src/tools/zdroid_gbs.cpp)
  target_link_libraries(zdroid_gbs PRIVATE zengine_core)
  add_executable(zdroid_foitdump src/tools/zdroid_foitdump.cpp)
  target_link_libraries(zdroid_foitdump PRIVATE zengine_core)

  # Inspect real Reverge "msb" assets (skeleton / animation / mesh).
  add_executable(zdroid_msb src/tools/zdroid_msb.cpp)
  target_link_libraries(zdroid_msb PRIVATE zengine_core)

  # Headless determinism harness for the match runtime (GGPO synctest equivalent).
  add_executable(zdroid_fight src/tools/zdroid_fight.cpp)
  target_link_libraries(zdroid_fight PRIVATE zengine_core)

  # SKGLoader mod folder inspector (list / create / enable / disable / resolve).
  add_executable(zdroid_mods src/tools/zdroid_mods.cpp)
  target_link_libraries(zdroid_mods PRIVATE zengine_core)

  # Inspect <char>.foit + .art + .art-pt: parse check, image validation, frame / state-strip PNGs.
  add_executable(zdroid_foit src/tools/zdroid_foit.cpp)
  target_link_libraries(zdroid_foit PRIVATE zengine_core)
  add_executable(zdroid_sim src/tools/zdroid_sim.cpp)
  target_link_libraries(zdroid_sim PRIVATE zengine_core)

  add_executable(zdroid_duel src/tools/zdroid_duel.cpp)
  target_link_libraries(zdroid_duel PRIVATE zengine_core)

  # The data-driven fight (foit_duel.h) through the GGPO-shaped sessions: round flow, synctest, deep rollback.
  add_executable(zdroid_foitduel src/tools/zdroid_foitduel.cpp)
  target_link_libraries(zdroid_foitduel PRIVATE zengine_core)

  # Decode a single .dds into a .png (also produces the DDS preview screenshots).
  add_executable(zdroid_dds src/tools/zdroid_dds.cpp)
  target_link_libraries(zdroid_dds PRIVATE zengine_core)

  # Themed character palettes (*.pal) made from the palette textures of the player's own game data.
  add_executable(zdroid_palgen src/tools/zdroid_palgen.cpp)
  target_link_libraries(zdroid_palgen PRIVATE zengine_core)
  add_executable(zdroid_mugen src/tools/zdroid_mugen.cpp)
  target_link_libraries(zdroid_mugen PRIVATE zengine_core)

  # Writes one palettized HUD portrait (character_<name>_colors|lines|shade.pcx + a palette) as .png for inspection.
  add_executable(zdroid_hudart src/tools/zdroid_hudart.cpp)
  target_link_libraries(zdroid_hudart PRIVATE zengine_core)
endif()

if(ZDROID_BUILD_TESTS AND NOT ANDROID)
  enable_testing()
  add_executable(zdroid_tests tests/test_main.cpp)
  target_link_libraries(zdroid_tests PRIVATE zengine_core)
  add_test(NAME zdroid_tests COMMAND zdroid_tests)
  # src/core/zloc_table.inc (the strings mods/LangZLoader is first written from) must match the zloc::tr / ZP pairs in src/
  find_package(Python3 COMPONENTS Interpreter QUIET)
  if(Python3_Interpreter_FOUND)
    add_test(NAME zloc_table COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/tools/zloc_extract.py --check)
  endif()
  add_executable(zdroid_fx_tests tests/test_fx.cpp)
  target_link_libraries(zdroid_fx_tests PRIVATE zengine_core)
  add_test(NAME zdroid_fx_tests COMMAND zdroid_fx_tests)
  set_tests_properties(zdroid_fx_tests PROPERTIES ENVIRONMENT "ZDROID_TEST_DATA=${ZDROID_TEST_DATA}")
  add_executable(zdroid_zip_tests tests/test_zipread.cpp)
  target_link_libraries(zdroid_zip_tests PRIVATE zengine_core)
  add_test(NAME zdroid_zip_tests COMMAND zdroid_zip_tests)

  add_executable(zdroid_png_tests tests/test_png_read.cpp)
  target_link_libraries(zdroid_png_tests PRIVATE zengine_core)
  add_test(NAME zdroid_png_tests COMMAND zdroid_png_tests)
  add_executable(zdroid_image_tests tests/test_image_any.cpp)
  target_link_libraries(zdroid_image_tests PRIVATE zengine_core)
  target_include_directories(zdroid_image_tests PRIVATE tests)
  add_test(NAME zdroid_image_tests COMMAND zdroid_image_tests)

  add_executable(zdroid_fightscript_tests tests/test_fight_script.cpp)
  target_link_libraries(zdroid_fightscript_tests PRIVATE zengine_core)
  add_test(NAME zdroid_fightscript_tests COMMAND zdroid_fightscript_tests)
  add_executable(zdroid_foitassist_tests tests/test_foit_assist.cpp)
  target_link_libraries(zdroid_foitassist_tests PRIVATE zengine_core)
  add_test(NAME zdroid_foitassist_tests COMMAND zdroid_foitassist_tests)

  add_executable(zdroid_chord_tests tests/test_chord_assist.cpp)
  target_link_libraries(zdroid_chord_tests PRIVATE zengine_core)
  add_test(NAME zdroid_chord_tests COMMAND zdroid_chord_tests)

  add_executable(zdroid_pcinput_tests tests/test_pc_input.cpp)
  target_link_libraries(zdroid_pcinput_tests PRIVATE zengine_core)
  add_test(NAME zdroid_pcinput_tests COMMAND zdroid_pcinput_tests)

  add_executable(zdroid_pack_tests tests/test_packs.cpp)
  target_link_libraries(zdroid_pack_tests PRIVATE zengine_core)
  target_compile_definitions(zdroid_pack_tests PRIVATE ZG_EXAMPLES_DIR="${CMAKE_SOURCE_DIR}/examples")
  add_test(NAME zdroid_pack_tests COMMAND zdroid_pack_tests)
  add_executable(zdroid_mugen_tests tests/test_mugen.cpp)
  target_link_libraries(zdroid_mugen_tests PRIVATE zengine_core)
  add_test(NAME zdroid_mugen_tests COMMAND zdroid_mugen_tests)
  add_executable(zdroid_mugen_moves_tests tests/test_mugen_moves.cpp)
  target_link_libraries(zdroid_mugen_moves_tests PRIVATE zengine_core)
  add_test(NAME zdroid_mugen_moves_tests COMMAND zdroid_mugen_moves_tests)
  add_executable(zdroid_pad_layout_tests tests/test_pad_layout.cpp)
  target_link_libraries(zdroid_pad_layout_tests PRIVATE zengine_core)
  add_test(NAME zdroid_pad_layout_tests COMMAND zdroid_pad_layout_tests)
  add_executable(zdroid_foit_write_tests tests/test_foit_write.cpp)
  target_link_libraries(zdroid_foit_write_tests PRIVATE zengine_core)
  add_test(NAME zdroid_foit_write_tests COMMAND zdroid_foit_write_tests)

  add_executable(zdroid_gfs_tests tests/test_gfs.cpp)
  target_link_libraries(zdroid_gfs_tests PRIVATE zengine_core)
  add_test(NAME zdroid_gfs_tests COMMAND zdroid_gfs_tests)

  add_executable(zdroid_vault_tests tests/test_vault.cpp)
  target_link_libraries(zdroid_vault_tests PRIVATE zengine_core)
  add_test(NAME zdroid_vault_tests COMMAND zdroid_vault_tests)
  set_tests_properties(zdroid_vault_tests PROPERTIES ENVIRONMENT "ZDROID_TEST_DATA=${ZDROID_TEST_DATA}")
  set(ZDROID_TEST_PALFX "" CACHE FILEPATH "Optional _palette_effects.ini of the real game for the palfx tests")
  add_executable(zdroid_layout_tests tests/test_layout.cpp)
  target_link_libraries(zdroid_layout_tests PRIVATE zengine_core)
  add_test(NAME zdroid_layout_tests COMMAND zdroid_layout_tests)
  add_executable(zdroid_sgmesh_tests tests/test_sgmesh.cpp)
  target_link_libraries(zdroid_sgmesh_tests PRIVATE zengine_core)
  add_test(NAME zdroid_sgmesh_tests COMMAND zdroid_sgmesh_tests)
  set(ZDROID_TEST_STAGES "" CACHE PATH "Optional folder of stage meshes and scenes (*.sgm.msb, *.sgi.msb) of the real game for the sgmesh / sgscene tests")
  set_tests_properties(zdroid_sgmesh_tests PROPERTIES ENVIRONMENT "ZDROID_TEST_STAGES=${ZDROID_TEST_STAGES}")
  add_executable(zdroid_sgscene_tests tests/test_sgscene.cpp)
  target_link_libraries(zdroid_sgscene_tests PRIVATE zengine_core)
  add_test(NAME zdroid_sgscene_tests COMMAND zdroid_sgscene_tests)
  set_tests_properties(zdroid_sgscene_tests PROPERTIES ENVIRONMENT "ZDROID_TEST_STAGES=${ZDROID_TEST_STAGES}")
  add_executable(zdroid_light_tests tests/test_fighter_light.cpp)
  target_link_libraries(zdroid_light_tests PRIVATE zengine_core)
  add_test(NAME zdroid_light_tests COMMAND zdroid_light_tests)
  add_executable(zdroid_colour_tests tests/test_colour_edit.cpp)
  target_link_libraries(zdroid_colour_tests PRIVATE zengine_core)
  add_test(NAME zdroid_colour_tests COMMAND zdroid_colour_tests)
  add_executable(zdroid_hudportrait_tests tests/test_hud_portrait.cpp)
  target_link_libraries(zdroid_hudportrait_tests PRIVATE zengine_core)
  add_test(NAME zdroid_hudportrait_tests COMMAND zdroid_hudportrait_tests)
  add_executable(zdroid_sganim_tests tests/test_sganim.cpp)
  target_link_libraries(zdroid_sganim_tests PRIVATE zengine_core)
  add_test(NAME zdroid_sganim_tests COMMAND zdroid_sganim_tests)
  set_tests_properties(zdroid_sganim_tests PROPERTIES ENVIRONMENT "ZDROID_TEST_STAGES=${ZDROID_TEST_STAGES}")
  add_executable(zdroid_stage3d_tests tests/test_stage3d.cpp)
  target_link_libraries(zdroid_stage3d_tests PRIVATE zengine_core)
  add_test(NAME zdroid_stage3d_tests COMMAND zdroid_stage3d_tests)
  set_tests_properties(zdroid_stage3d_tests PROPERTIES ENVIRONMENT "ZDROID_TEST_STAGES=${ZDROID_TEST_STAGES}")
  add_executable(zdroid_palfx_tests tests/test_palfx.cpp)
  target_link_libraries(zdroid_palfx_tests PRIVATE zengine_core)
  add_test(NAME zdroid_palfx_tests COMMAND zdroid_palfx_tests)
  set_tests_properties(zdroid_palfx_tests PROPERTIES ENVIRONMENT "ZDROID_TEST_PALFX=${ZDROID_TEST_PALFX}")
  add_executable(zdroid_duel_tests tests/test_duel_rules.cpp)
  target_link_libraries(zdroid_duel_tests PRIVATE zengine_core)
  add_test(NAME zdroid_duel_tests COMMAND zdroid_duel_tests)
  set_tests_properties(zdroid_tests PROPERTIES ENVIRONMENT
    "ZDROID_TEST_DATA=${ZDROID_TEST_DATA};ZDROID_TEST_ORACLE=${ZDROID_TEST_ORACLE};ZDROID_TEST_CHAR=${ZDROID_TEST_CHAR};ZDROID_TEST_MSB=${ZDROID_TEST_MSB};ZDROID_TEST_DDS=${ZDROID_TEST_DDS};ZDROID_TEST_FOIT=${ZDROID_TEST_FOIT}")
endif()

# Parser fuzzing: always built as a deterministic smoke test; with -DZDROID_FUZZ=ON (clang) as a libFuzzer binary instead.
if(ZDROID_BUILD_TESTS AND NOT ANDROID)
  if(ZDROID_FUZZ AND CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    add_executable(zdroid_fuzz tests/fuzz/fuzz_formats.cpp)
    target_compile_definitions(zdroid_fuzz PRIVATE ZDROID_LIBFUZZER=1)
    target_compile_options(zdroid_fuzz PRIVATE -fsanitize=fuzzer,address,undefined)
    target_link_options(zdroid_fuzz PRIVATE -fsanitize=fuzzer,address,undefined)
    target_link_libraries(zdroid_fuzz PRIVATE zengine_core)
  else()
    add_executable(zdroid_fuzz_smoke tests/fuzz/fuzz_formats.cpp)
    target_link_libraries(zdroid_fuzz_smoke PRIVATE zengine_core)
    add_test(NAME zdroid_fuzz_smoke COMMAND zdroid_fuzz_smoke)
  endif()
endif()

if(ZDROID_FIGHT_MODE)
  add_compile_definitions(ZDROID_FIGHT_MODE=1)
endif()

# ---- the real OtterUI runtime (the engine the original game draws its .gbs scenes with), vendored from ppiecuch/OtterUI.  Optional: the app's
# own reader (src/core/gbs_*, src/app/game_ui.*) is the fallback.  utf8proc's tables are left out (src/otter/utf8proc_lite.cpp): ~114 KB, not ~570 KB.
if(ZDROID_OTTERUI)
  file(GLOB ZDROID_OTTERUI_SRC CONFIGURE_DEPENDS third_party/otterui/src/*.cpp third_party/otterui/src/*/*.cpp)
  add_library(otterui_rt STATIC ${ZDROID_OTTERUI_SRC} src/otter/utf8proc_lite.cpp)
  target_include_directories(otterui_rt SYSTEM PUBLIC third_party/otterui/inc)   # SYSTEM: the vendored headers do not warn in our code
  target_include_directories(otterui_rt PRIVATE third_party/otterui/src)
  set_target_properties(otterui_rt PROPERTIES POSITION_INDEPENDENT_CODE ON)
  if(NOT MSVC)
    target_compile_options(otterui_rt PRIVATE -w)   # third-party code, compiled as shipped
  endif()
  if(ZDROID_BUILD_TESTS)
    add_executable(zdroid_otter_utf8_tests tests/test_otter_utf8.cpp)
    target_link_libraries(zdroid_otter_utf8_tests PRIVATE otterui_rt)
    target_include_directories(zdroid_otter_utf8_tests PRIVATE third_party/otterui/src)
    add_test(NAME zdroid_otter_utf8_tests COMMAND zdroid_otter_utf8_tests)
  endif()
endif()

if(ZDROID_BUILD_VIEWER)
  if(ZDROID_SDL2_SOURCE_DIR)
    if(ANDROID)
      set(SDL_SHARED ON CACHE BOOL "" FORCE)    # SDLActivity loads libSDL2.so, then libmain.so
      set(SDL_STATIC OFF CACHE BOOL "" FORCE)
      set(ZDROID_SDL2_TARGET SDL2)
    else()
      set(SDL_SHARED OFF CACHE BOOL "" FORCE)
      set(SDL_STATIC ON CACHE BOOL "" FORCE)
      set(ZDROID_SDL2_TARGET SDL2-static)
    endif()
    set(SDL_TEST OFF CACHE BOOL "" FORCE)
    add_subdirectory(${ZDROID_SDL2_SOURCE_DIR} sdl2 EXCLUDE_FROM_ALL)
  else()
    find_package(SDL2 CONFIG QUIET)
    if(SDL2_FOUND)
      set(ZDROID_SDL2_TARGET SDL2::SDL2)
    else()
      message(WARNING "SDL2 not found: skipping the viewer (use -DZDROID_SDL2_SOURCE_DIR=<SDL2 checkout>)")
    endif()
  endif()
  if(ZDROID_SDL2_TARGET)
    if(ZDROID_OTTERUI)
      # the adapter between the OtterUI runtime and SDL (src/otter/otter_host.*)
      add_library(zdroid_otter STATIC src/otter/otter_host.cpp)
      target_include_directories(zdroid_otter PUBLIC src/otter PRIVATE third_party/otterui/src)
      target_link_libraries(zdroid_otter PUBLIC otterui_rt ${ZDROID_SDL2_TARGET})
      set(ZDROID_OTTER_LIBS zdroid_otter)
    else()
      set(ZDROID_OTTER_LIBS "")
    endif()
    # viewer sources: the loader screens (zdroid_viewer.cpp) + the UI layer + the Play screen
    set(ZDROID_VIEWER_SOURCES src/app/zdroid_viewer.cpp src/app/ui.cpp src/app/play.cpp src/app/play_hud.cpp src/app/play_menu.cpp src/app/play_lesson.cpp src/app/play_training.cpp src/app/play_replay.cpp src/app/gallery.cpp src/app/fighter_pick.cpp src/app/lesson_hud.cpp src/app/lessons_screen.cpp src/app/credits.cpp src/app/menu.cpp src/app/game_ui.cpp src/app/menu_scene.cpp src/app/glyph_line.cpp src/app/movelist_dialog.cpp src/app/audio.cpp src/app/splash.cpp src/app/loading_find.cpp src/app/launcher_icon.cpp src/app/boot_splash.cpp src/app/opening.cpp src/app/charselect.cpp src/app/attract.cpp src/app/logo_reel.cpp src/app/char_sprite.cpp src/app/custom_cards.cpp src/app/pad_draw.cpp src/app/pad_editor.cpp src/app/controls_screen.cpp src/app/pc_host.cpp src/app/mods_screen.cpp src/app/replays_screen.cpp src/app/spark_fx.cpp src/app/fx32.cpp src/app/fireworks.cpp src/app/fight_sound.cpp src/app/bar_fill.cpp src/app/colour_editor.cpp src/app/app_paths.cpp src/app/zg_progress.cpp src/app/story_mode.cpp src/app/confirm_dialog.cpp src/app/err_overlay.cpp src/app/fx_gl.cpp src/app/stage3d_gfx.cpp src/app/shadow_layer.cpp)
    if(ZDROID_OTTERUI)
      list(APPEND ZDROID_VIEWER_SOURCES src/app/otter_compare.cpp src/app/otter_list.cpp src/app/otter_scene.cpp)
    endif()
    if(ANDROID)
      # SDLActivity calls SDL_main() inside a library that must be called "main"
      add_library(main SHARED ${ZDROID_VIEWER_SOURCES})
      target_link_libraries(main PRIVATE zengine_core ${ZDROID_SDL2_TARGET} log)
      if(ZDROID_OTTERUI)
        target_link_libraries(main PRIVATE ${ZDROID_OTTER_LIBS})
        target_compile_definitions(main PRIVATE ZDROID_OTTERUI=1)
      endif()
    else()
      add_executable(zdroid_viewer ${ZDROID_VIEWER_SOURCES})
      target_link_libraries(zdroid_viewer PRIVATE zengine_core ${ZDROID_SDL2_TARGET})
      if(ZDROID_OTTERUI)
        target_link_libraries(zdroid_viewer PRIVATE ${ZDROID_OTTER_LIBS})
        target_compile_definitions(zdroid_viewer PRIVATE ZDROID_OTTERUI=1)
      endif()
      if(TARGET SDL2main)
        target_link_libraries(zdroid_viewer PRIVATE SDL2main)
      elseif(TARGET SDL2::SDL2main)
        target_link_libraries(zdroid_viewer PRIVATE SDL2::SDL2main)
      endif()
      if(NOT WIN32)
        target_link_libraries(zdroid_viewer PRIVATE dl)
      endif()
      if(ZDROID_BUILD_TESTS)
        # Exercise the team and stage selectors against the game's UI using a software renderer.
        add_executable(zdroid_charselect_tests tests/test_charselect.cpp src/app/charselect.cpp
          src/app/char_sprite.cpp src/app/custom_cards.cpp src/app/game_ui.cpp src/app/ui.cpp)
        target_include_directories(zdroid_charselect_tests PRIVATE src/app)
        target_link_libraries(zdroid_charselect_tests PRIVATE zengine_core ${ZDROID_SDL2_TARGET})
        if(TARGET SDL2main)
          target_link_libraries(zdroid_charselect_tests PRIVATE SDL2main)
        elseif(TARGET SDL2::SDL2main)
          target_link_libraries(zdroid_charselect_tests PRIVATE SDL2::SDL2main)
        endif()
        if(NOT WIN32)
          target_link_libraries(zdroid_charselect_tests PRIVATE dl)
        endif()
        add_test(NAME zdroid_charselect_tests COMMAND zdroid_charselect_tests)
        set_tests_properties(zdroid_charselect_tests PROPERTIES SKIP_RETURN_CODE 77
          ENVIRONMENT "ZDROID_TEST_DATA=${ZDROID_TEST_DATA}")
        # audio: wav loop chunk, decoding and the mixer (driven by hand, no sound device needed)
        add_executable(zdroid_audio_tests tests/test_audio.cpp src/app/audio.cpp)
        target_include_directories(zdroid_audio_tests PRIVATE src/app)
        target_link_libraries(zdroid_audio_tests PRIVATE zengine_core ${ZDROID_SDL2_TARGET})
        if(NOT WIN32)
          target_link_libraries(zdroid_audio_tests PRIVATE dl)
        endif()
        # the start-up screen's search for the game's own loading screen (Sprites/loading_<lang>.*): plain files, no SDL
        add_executable(zdroid_loadfind_tests tests/test_loading_find.cpp src/app/loading_find.cpp)
        target_include_directories(zdroid_loadfind_tests PRIVATE src/app)
        # desktop features, SDL side (pc_host.*): saved bindings, the pad hub with no pad, the video options on a dummy window, F12, the FPS counter
        if(NOT WIN32)   # (the test makes a temp folder with mkdtemp)
          add_executable(zdroid_pchost_tests tests/test_pc_host.cpp src/app/pc_host.cpp src/app/app_paths.cpp)
          target_include_directories(zdroid_pchost_tests PRIVATE src/app)
          target_link_libraries(zdroid_pchost_tests PRIVATE zengine_core ${ZDROID_SDL2_TARGET} dl)
          add_test(NAME zdroid_pchost_tests COMMAND zdroid_pchost_tests)
        endif()
        # hit / block sparks: the state -> picture table, placement, and (with ZDROID_TEST_DATA) the effect objects of hitspark.foit
        add_executable(zdroid_spark_tests tests/test_spark_fx.cpp src/app/spark_fx.cpp)
        target_include_directories(zdroid_spark_tests PRIVATE src/app)
        target_link_libraries(zdroid_spark_tests PRIVATE zengine_core ${ZDROID_SDL2_TARGET})
        if(NOT WIN32)
          target_link_libraries(zdroid_spark_tests PRIVATE dl)
        endif()
        add_test(NAME zdroid_spark_tests COMMAND zdroid_spark_tests)
        set_tests_properties(zdroid_spark_tests PROPERTIES ENVIRONMENT "ZDROID_TEST_DATA=${ZDROID_TEST_DATA}")
        # the Lua host of the training / tutorial / trial lessons (no game data: a fake fight with bare objects)
        add_executable(zdroid_lua_tests tests/test_lua_host.cpp)
        target_include_directories(zdroid_lua_tests PRIVATE src/core)
        target_link_libraries(zdroid_lua_tests PRIVATE zengine_core)
        add_test(NAME zdroid_lua_tests COMMAND zdroid_lua_tests)
        # developer tool: runs one lesson script on a real fight (game data needed; not a test)
        add_executable(zdroid_lesson_probe tests/lesson_probe.cpp)
        target_include_directories(zdroid_lesson_probe PRIVATE src/core)
        target_link_libraries(zdroid_lesson_probe PRIVATE zengine_core)
        # sides of a picture on a screen wider than 16:9 (software renderer on an off-screen surface)
        add_executable(zdroid_barfill_tests tests/test_bar_fill.cpp src/app/bar_fill.cpp)
        target_include_directories(zdroid_barfill_tests PRIVATE src/app)
        target_link_libraries(zdroid_barfill_tests PRIVATE zengine_core ${ZDROID_SDL2_TARGET})
        if(NOT WIN32)
          target_link_libraries(zdroid_barfill_tests PRIVATE dl)
        endif()
        add_test(NAME zdroid_barfill_tests COMMAND zdroid_barfill_tests)
        set_tests_properties(zdroid_barfill_tests PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy")
        # the seven-segment error / RAM display (software renderer on an off-screen surface)
        add_executable(zdroid_overlay_tests tests/test_err_overlay.cpp src/app/err_overlay.cpp src/app/ui.cpp)
        target_include_directories(zdroid_overlay_tests PRIVATE src/app)
        target_link_libraries(zdroid_overlay_tests PRIVATE zengine_core ${ZDROID_SDL2_TARGET})
        if(NOT WIN32)
          target_link_libraries(zdroid_overlay_tests PRIVATE dl)
        endif()
        # the model of Extras -> Mods: the rows of each tab, the status of a folder, what a switch writes (no renderer needed)
        add_executable(zdroid_mods_screen_tests tests/test_mods_screen.cpp src/app/mods_screen.cpp src/app/ui.cpp)
        target_include_directories(zdroid_mods_screen_tests PRIVATE src/app)
        target_link_libraries(zdroid_mods_screen_tests PRIVATE zengine_core ${ZDROID_SDL2_TARGET})
        if(NOT WIN32)
          target_link_libraries(zdroid_mods_screen_tests PRIVATE dl)
        endif()
        add_test(NAME zdroid_mods_screen_tests COMMAND zdroid_mods_screen_tests)
        set_tests_properties(zdroid_mods_screen_tests PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy")
        # the loader's opening slides: the timeline, the embedded PNGs decoding, what is drawn (software renderer on a surface)
        add_executable(zdroid_opening_tests tests/test_opening.cpp src/app/opening.cpp)
        target_include_directories(zdroid_opening_tests PRIVATE src/app)
        target_link_libraries(zdroid_opening_tests PRIVATE zengine_core ${ZDROID_SDL2_TARGET})
        if(NOT WIN32)
          target_link_libraries(zdroid_opening_tests PRIVATE dl)
        endif()
        add_test(NAME zdroid_opening_tests COMMAND zdroid_opening_tests)
        set_tests_properties(zdroid_opening_tests PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy")
        # the floor shadow layer: overlapping silhouettes stay one even tone, fade with height (software renderer on an off-screen surface)
        add_executable(zdroid_shadow_tests tests/test_shadow_layer.cpp src/app/shadow_layer.cpp)
        target_include_directories(zdroid_shadow_tests PRIVATE src/app)
        target_link_libraries(zdroid_shadow_tests PRIVATE zengine_core ${ZDROID_SDL2_TARGET})
        add_test(NAME zdroid_shadow_tests COMMAND zdroid_shadow_tests)
        if(NOT WIN32)
          target_link_libraries(zdroid_shadow_tests PRIVATE dl)
        endif()
        # the PAFX programs inside SDL's real GLES2 renderer (needs Mesa / EGL surfaceless; prints SKIP without it)
        add_executable(zdroid_fx_gl_tests tests/test_fx_gl.cpp src/app/fx_gl.cpp)
        target_include_directories(zdroid_fx_gl_tests PRIVATE src/app)
        target_link_libraries(zdroid_fx_gl_tests PRIVATE zengine_core ${ZDROID_SDL2_TARGET})
        if(NOT WIN32)
          target_link_libraries(zdroid_fx_gl_tests PRIVATE dl)
        endif()
        add_test(NAME zdroid_fx_gl_tests COMMAND zdroid_fx_gl_tests)
        set_tests_properties(zdroid_fx_gl_tests PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=offscreen;EGL_PLATFORM=surfaceless;SDL_AUDIODRIVER=dummy")
        add_test(NAME zdroid_overlay_tests COMMAND zdroid_overlay_tests)
        set_tests_properties(zdroid_overlay_tests PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy")
        add_test(NAME zdroid_loadfind_tests COMMAND zdroid_loadfind_tests)
        add_test(NAME zdroid_audio_tests COMMAND zdroid_audio_tests)
        set_tests_properties(zdroid_audio_tests PROPERTIES ENVIRONMENT "SDL_AUDIODRIVER=dummy;ZDROID_TEST_MUSIC=${ZDROID_TEST_MUSIC}")
      endif()
      if(ZDROID_BUILD_TESTS AND ZDROID_TEST_CHAR)
        # headless render of the Browse and Home screens (SDL dummy video driver + software renderer)
        foreach(scr menu browse home play fighters padedit mods)
          add_test(NAME viewer_smoke_${scr}
                   COMMAND zdroid_viewer ${ZDROID_TEST_CHAR} --smoke ${CMAKE_CURRENT_BINARY_DIR}/smoke_${scr}.png
                           --screen ${scr} --char annie --frame 1)
          set_tests_properties(viewer_smoke_${scr} PROPERTIES
            ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy;HOME=${CMAKE_CURRENT_BINARY_DIR}"
            PASS_REGULAR_EXPRESSION "smoke: wrote")
        endforeach()
      endif()
    endif()
  endif()
endif()
