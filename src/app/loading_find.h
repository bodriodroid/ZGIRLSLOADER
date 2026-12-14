// loading_find.h - finds the game's own loading screen (loading_<lang>.spr.msb + .dds, usually in the Sprites folder) on disk WITHOUT indexing the
// data: the loader's start-up screen is up before the index exists, and it wants the real picture, not one of its own.  No SDL, thread-safe.
#pragma once

#include <string>
#include <vector>

namespace zengine {
// Looks in `dirs` for loading_<lang> (then loading_en): a bounded walk (depth 4, `budgetMs`) that takes the first folder holding BOTH files,
// names compared case-insensitively ("Sprites/", "data/sprites/", the folder itself ...).  Folders that are never game data (unpacked_gfs, mods,
// extract, build ...) are skipped; the ones named like the game's own (sprites, data, ui) are tried first at each level.
bool findLoadingFiles(const std::vector<std::string>& dirs, const std::string& lang, std::string& msbPath, std::string& ddsPath, int budgetMs = 900);
}  // namespace zengine
