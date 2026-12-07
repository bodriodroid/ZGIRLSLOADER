// png_read.h - a small PNG reader (no libpng): the images the app embeds (src/app/opening_slides.h) and any PNG a tool hands it.
//
// Reads non-interlaced PNGs of every colour type (grey, grey + alpha, RGB, RGBA, palette with or without tRNS) at 1, 2, 4, 8 and (not
// palettes) 16 bits and gives 8-bit RGBA.  Interlaced (Adam7) files, files whose pixel data is cut short, sizes beyond the limits and
// anything that is not a PNG are refused with a reason; nothing is guessed.  Chunk CRCs and the zlib checksum are not checked (a damaged
// file shows as garbage or is refused by the decoder).
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace zengine {

struct PngImage {
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;   // w * h * 4, straight (not premultiplied) alpha
};

inline constexpr int kPngMaxSide = 16384;
inline constexpr size_t kPngMaxPixels = 64u * 1024u * 1024u;

// false = refused; `err` says why.  `out` is cleared first.
bool decodePng(const uint8_t* data, size_t len, PngImage& out, std::string* err = nullptr);

}  // namespace zengine
