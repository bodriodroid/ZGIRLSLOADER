// otter_compare.h - draws the same scene frame with the real OtterUI runtime (src/otter) and with the app's own .gbs reader (game_ui.*), side by
// side, and measures how far apart the two pictures are.  This is how the hybrid is kept honest: the real runtime is the reference, so every
// difference is a bug in our reader (or a feature we have not built yet) and is fixed before a screen is migrated.
//
// Viewer option:  --otter-compare "Scene.gbs[:view[:anim[:tick]]]"  with --otter-out <dir> for the output (default: the working directory).
//   view  omitted = every view of the scene that has an animation;  anim omitted = the view's long animation;  tick omitted = half way through.
//   For every frame it prints the share of pixels that differ, the mean error, the box that holds the differences and the sound cues each side
//   fired up to that tick, and writes  <scene>_<view>_<tick>.png : [ real | ours | difference x4 ], each panel 640 x 360.
// Only built with ZDROID_OTTERUI.
#pragma once
#include <SDL.h>

#include <string>

#include "vfs.h"

namespace zengine {

// Returns 0 when every frame could be compared, 3 on a bad spec / scene, 2 when SDL fails.
int runOtterCompare(const Vfs& vfs, SDL_Renderer* ren, const std::string& spec, const std::string& outDir);

// --otter-list-demo: renders the OtterList component (src/app/otter_list.*) with sample rows in a few states (idle, editing + listening, scrolled)
// and writes otter_list_<n>.png (1280 x 720 each) into `outDir`.  Returns 0, 3 when Options.gbs / MediumOptions is missing, 2 on an SDL failure.
int runOtterListDemo(const Vfs& vfs, SDL_Renderer* ren, const std::string& outDir);

}  // namespace zengine
