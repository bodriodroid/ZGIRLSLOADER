// image_any.h - one entry point for every picture the app reads as a texture.
//
// The game's own textures are .dds (dds.h).  Anything else a player or a mod author drops into a folder or a pack -- .png, .jpg,
// .bmp, .tga, .gif, .psd (flattened), .pgm/.ppm -- is read here and handed back in the same shape (DdsImage: straight RGBA8, top-down).
// The kind is taken from the file's first bytes, never from its name, so a PNG saved as "foo.dds" (or the other way round) still loads.
//
//   .dds            dds.h
//   .png            png_read.h (own reader); interlaced / unusual PNGs fall through to stb_image
//   the rest        stb_image v2.34 (third_party/stb), baseline + progressive JPEG, BMP, TGA, GIF (first frame), PSD, PNM
//
// Limits: 16384 x 16384 and 64 Mpixels (checked from the header before any pixel is decoded).  Nothing is written.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "dds.h"

namespace zengine {

enum class ImageKind : int { Unknown = 0, Dds, Png, Jpeg, Bmp, Tga, Gif, Psd, Pnm };

// The container named by the first bytes.  TGA has no magic number: it is only reported when the 18-byte header is a plausible one.
ImageKind sniffImage(const uint8_t* data, size_t size);
const char* imageKindName(ImageKind k);

// True for the file extensions (lowercase or not, with the dot) the app reads in place of a .dds: .png .jpg .jpeg .bmp .tga .gif .psd .ppm .pgm.
bool isImageExtension(std::string_view ext);
// "ui/foo.PNG" -> "ui/foo.dds" (same folder, same stem); "" when `path` does not end in one of those extensions.
std::string ddsAliasOf(std::string_view path);

// Decodes any of the kinds above.  With maxSize > 0 the result is halved (box filter) while its larger side stays >= maxSize, the way
// decodeDds picks a smaller mip.  `out.format` is DdsFormat::Unknown for the non-DDS kinds, mipLevels = 1.
bool decodeImageAny(const std::vector<uint8_t>& data, DdsImage& out, std::string* err = nullptr, int maxSize = 0);

struct Palette;
// Palettes can also be replaced by a picture. DDS keeps its packed light flags, ordinary images use straight alpha.
bool decodePaletteImage(const std::vector<uint8_t>& data, Palette& out, std::string* err = nullptr);

}  // namespace zengine
