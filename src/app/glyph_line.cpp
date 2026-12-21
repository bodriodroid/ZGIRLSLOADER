#include "glyph_line.h"

#include <string>
#include <vector>

namespace zengine {

namespace {

// text with a dark outline drawn from four offsets: the spotlights at the bottom wash plain text out
void shadowLabel(GameUi& g, const GbsFont& f, const std::string& s, float x, float y, float w, float h, int align, Col c, float scale, float alpha) {
    const Col shade{0, 0, 0, 255};
    for (const float o : {-2.0f, 2.0f}) {
        g.drawLabelText(f, s, x + o, y, w, h, align, true, shade, scale, 0.85f * alpha);
        g.drawLabelText(f, s, x, y + o, w, h, align, true, shade, scale, 0.85f * alpha);
    }
    g.drawLabelText(f, s, x, y, w, h, align, true, c, scale, alpha);
}

// The game's hint rows are strings with button tokens, e.g. "{gu}{gd} Menu Select | {glk}{glp} Accept | {gmk}{gmp} Cancel".
// The PC edition draws the tokens as button icons; the arrow ones are small triangles here, the face buttons are the
// game's own Textures/Buttons/*.dds (A/X accept, B/Y cancel, Start for the news key).
struct GlyphItem {
    bool glyph = false;
    std::string s;   // text, or the token name without braces
};

std::vector<GlyphItem> parseGlyphLine(const std::string& tpl) {
    std::vector<GlyphItem> out;
    std::string cur;
    auto flush = [&]() {
        size_t a = 0, b = cur.size();
        while (a < b && cur[a] == ' ') ++a;
        while (b > a && cur[b - 1] == ' ') --b;
        if (b > a) out.push_back({false, cur.substr(a, b - a)});
        cur.clear();
    };
    for (size_t i = 0; i < tpl.size(); ++i) {
        if (tpl[i] == '{') {
            const size_t e = tpl.find('}', i);
            if (e != std::string::npos) {
                flush();
                out.push_back({true, tpl.substr(i + 1, e - i - 1)});
                i = e;
                continue;
            }
        }
        cur += tpl[i];
    }
    flush();
    return out;
}

const char* glyphTexture(const std::string& tok) {
    if (tok == "glk") return "Textures/Buttons/A01.png";
    if (tok == "glp") return "Textures/Buttons/X01.png";
    if (tok == "gmk") return "Textures/Buttons/B01.png";
    if (tok == "gmp") return "Textures/Buttons/Y01.png";
    if (tok == "srtg") return "Textures/Buttons/start_diagramonly.png";
    if (tok == "ghp") return "Textures/Buttons/LB01.png";   // the gallery's "Previous Page" / "Next Page": the shoulder buttons
    if (tok == "ghk") return "Textures/Buttons/RB01.png";
    return nullptr;
}

bool isArrowToken(const std::string& t) { return t == "gl" || t == "gr" || t == "gu" || t == "gd"; }

void drawArrowGlyph(GameUi& g, const std::string& t, float x, float y, float sz, Col c) {
    // a pointing triangle (rows of fillRect) with a short shaft
    const int n = 5;
    const float step = sz / (2.0f * n);
    for (int k = 0; k < n; ++k) {
        const float len = step * (2.0f * k + 1.0f);
        const float off = (sz - len) * 0.5f;
        if (t == "gu") g.fillRect(x + off, y + k * step * 1.0f, len, step + 0.5f, c);
        else if (t == "gd") g.fillRect(x + off, y + sz * 0.5f + (n - 1 - k) * step, len, step + 0.5f, c);
        else if (t == "gl") g.fillRect(x + k * step, y + off, step + 0.5f, len, c);
        else g.fillRect(x + sz * 0.5f + (n - 1 - k) * step, y + off, step + 0.5f, len, c);
    }
}

float itemsWidth(GameUi& g, const GbsFont& f, const std::vector<GlyphItem>& items, float iconH, float scale) {
    float w = 0;
    for (size_t i = 0; i < items.size(); ++i) {
        const GlyphItem& it = items[i];
        float iw = 0;
        if (!it.glyph) iw = g.textWidth(f, it.s, scale);
        else if (const char* tex = glyphTexture(it.s)) {
            int tw = 0, th = 0;
            if (g.texture(tex, &tw, &th) && th > 0) iw = iconH * static_cast<float>(tw) / static_cast<float>(th);
        } else if (isArrowToken(it.s)) iw = iconH * 0.85f;
        if (iw <= 0) continue;
        w += iw + (i + 1 < items.size() ? (it.glyph && items[i + 1].glyph ? 2.0f : 8.0f) : 0.0f);
    }
    return w;
}

}  // namespace

float glyphLineWidth(GameUi& g, const GbsFont& f, const std::string& tpl, float scale) {
    return itemsWidth(g, f, parseGlyphLine(tpl), 26.0f * scale, scale);
}

// Draws the row ending at rightX (canvas px), vertically centred in [y, y+h].  Returns the left edge it started at.
float drawGlyphLine(GameUi& g, const GbsFont& f, const std::string& tpl, float rightX, float y, float h, Col c, float scale) {
    const std::vector<GlyphItem> items = parseGlyphLine(tpl);
    const float iconH = 26.0f * scale;
    float x = rightX - itemsWidth(g, f, items, iconH, scale);
    const float left = x;
    for (size_t i = 0; i < items.size(); ++i) {
        const GlyphItem& it = items[i];
        float iw = 0;
        if (!it.glyph) {
            iw = g.textWidth(f, it.s, scale);
            shadowLabel(g, f, it.s, x, y, iw + 12.0f, h, 0, c, scale, 1.0f);
        } else if (const char* tex = glyphTexture(it.s)) {
            int tw = 0, th = 0;
            if (SDL_Texture* t = g.texture(tex, &tw, &th)) {
                iw = iconH * static_cast<float>(tw) / static_cast<float>(th);
                g.drawTexture(t, x, y + (h - iconH) * 0.5f, iw, iconH);
            }
        } else if (isArrowToken(it.s)) {
            iw = iconH * 0.85f;
            const float sz = iconH * 0.8f;
            drawArrowGlyph(g, it.s, x + (iw - sz) * 0.5f + 1.0f, y + (h - sz) * 0.5f + 4.0f, sz, Col{0, 0, 0, 200});
            drawArrowGlyph(g, it.s, x + (iw - sz) * 0.5f, y + (h - sz) * 0.5f + 3.0f, sz, Col{232, 220, 170, 255});
        }
        if (iw > 0) x += iw + (i + 1 < items.size() ? (it.glyph && items[i + 1].glyph ? 2.0f : 8.0f) : 0.0f);
    }
    return left;
}

}  // namespace zengine
