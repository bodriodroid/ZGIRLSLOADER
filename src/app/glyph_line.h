// glyph_line.h - the game's hint rows: strings with button tokens such as "{gu}{gd} Menu Select | {glk}{glp} Accept | {gmk}{gmp} Cancel",
// drawn the way the PC edition draws them (the face buttons are the game's own Textures/Buttons/*, the arrows are small triangles).
// Used by the main menu and by the Art Gallery's help line.
#pragma once
#include <string>

#include "game_ui.h"

namespace zengine {

// Draws the row ending at rightX (canvas px), vertically centred in [y, y+h].  Returns the left edge it started at (0 when nothing was drawn).
float drawGlyphLine(GameUi& g, const GbsFont& f, const std::string& tpl, float rightX, float y, float h, Col c, float scale);

// How wide that row is (canvas px), so a caller can left-align or centre it.
float glyphLineWidth(GameUi& g, const GbsFont& f, const std::string& tpl, float scale);

}  // namespace zengine
