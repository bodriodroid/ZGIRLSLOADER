#include "image_any.h"
#include "art.h"

#include <algorithm>
#include <cstring>

#include "png_read.h"
#include "stb/stb_image.h"

namespace zengine {

namespace {

char lowerAscii(char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; }

bool startsWith(const uint8_t* d, size_t n, const char* magic, size_t m) { return n >= m && std::memcmp(d, magic, m) == 0; }

// 18-byte TGA header sanity check (TGA files have no signature).
bool plausibleTga(const uint8_t* d, size_t n) {
    if (n < 18) return false;
    const uint8_t cmapType = d[1], imgType = d[2], bpp = d[16];
    if (cmapType > 1) return false;
    if (!(imgType == 1 || imgType == 2 || imgType == 3 || imgType == 9 || imgType == 10 || imgType == 11)) return false;
    if (!(bpp == 8 || bpp == 15 || bpp == 16 || bpp == 24 || bpp == 32)) return false;
    const int w = d[12] | (d[13] << 8), h = d[14] | (d[15] << 8);
    return w > 0 && h > 0;
}

void fail(std::string* err, const std::string& why) {
    if (err) *err = why;
}

// halve while the larger side stays >= maxSize (the way decodeDds picks a smaller mip)
void shrinkTo(DdsImage& img, int maxSize) {
    if (maxSize <= 0) return;
    while (std::max(img.width, img.height) / 2 >= maxSize && img.width >= 2 && img.height >= 2) {
        const int nw = img.width / 2, nh = img.height / 2;
        img.rgba = resampleRgba(img.rgba.data(), img.width, img.height, nw, nh);
        img.width = nw;
        img.height = nh;
    }
}

bool decodeStb(const std::vector<uint8_t>& data, DdsImage& out, std::string* err) {
    if (data.size() > 0x7fffffffu) {
        fail(err, "file too large");
        return false;
    }
    const int len = static_cast<int>(data.size());
    int w = 0, h = 0, comp = 0;
    if (!stbi_info_from_memory(data.data(), len, &w, &h, &comp)) {
        fail(err, "not a picture this build reads (png, jpg, bmp, tga, gif, psd, pnm, dds)");
        return false;
    }
    if (w <= 0 || h <= 0 || w > kPngMaxSide || h > kPngMaxSide || static_cast<size_t>(w) * static_cast<size_t>(h) > kPngMaxPixels) {
        fail(err, "picture too large (" + std::to_string(w) + "x" + std::to_string(h) + "; the limit is 16384x16384 and 64 Mpixels)");
        return false;
    }
    int x = 0, y = 0, n = 0;
    stbi_uc* px = stbi_load_from_memory(data.data(), len, &x, &y, &n, 4);
    if (!px) {
        fail(err, "damaged or unsupported picture");
        return false;
    }
    out = DdsImage{};
    out.width = x;
    out.height = y;
    out.rgba.assign(px, px + static_cast<size_t>(x) * static_cast<size_t>(y) * 4);
    stbi_image_free(px);
    return true;
}

}  // namespace

ImageKind sniffImage(const uint8_t* d, size_t n) {
    if (startsWith(d, n, "DDS ", 4)) return ImageKind::Dds;
    if (startsWith(d, n, "\x89PNG\r\n\x1a\n", 8)) return ImageKind::Png;
    if (n >= 3 && d[0] == 0xFF && d[1] == 0xD8 && d[2] == 0xFF) return ImageKind::Jpeg;
    if (startsWith(d, n, "BM", 2) && n >= 26) return ImageKind::Bmp;
    if (startsWith(d, n, "GIF87a", 6) || startsWith(d, n, "GIF89a", 6)) return ImageKind::Gif;
    if (startsWith(d, n, "8BPS", 4)) return ImageKind::Psd;
    if (n >= 3 && d[0] == 'P' && (d[1] == '5' || d[1] == '6') && (d[2] == ' ' || d[2] == '\n' || d[2] == '\r' || d[2] == '\t')) return ImageKind::Pnm;
    if (plausibleTga(d, n)) return ImageKind::Tga;
    return ImageKind::Unknown;
}

const char* imageKindName(ImageKind k) {
    switch (k) {
        case ImageKind::Dds: return "dds";
        case ImageKind::Png: return "png";
        case ImageKind::Jpeg: return "jpeg";
        case ImageKind::Bmp: return "bmp";
        case ImageKind::Tga: return "tga";
        case ImageKind::Gif: return "gif";
        case ImageKind::Psd: return "psd";
        case ImageKind::Pnm: return "pnm";
        default: return "unknown";
    }
}

bool isImageExtension(std::string_view ext) {
    std::string e(ext);
    for (char& c : e) c = lowerAscii(c);
    static const char* const kExt[] = {".png", ".jpg", ".jpeg", ".bmp", ".tga", ".gif", ".psd", ".ppm", ".pgm"};
    for (const char* k : kExt)
        if (e == k) return true;
    return false;
}

std::string ddsAliasOf(std::string_view path) {
    const size_t slash = path.find_last_of("/\\");
    const size_t dot = path.find_last_of('.');
    if (dot == std::string_view::npos || (slash != std::string_view::npos && dot < slash) || dot == 0) return {};
    if (!isImageExtension(path.substr(dot))) return {};
    std::string r(path.substr(0, dot));
    r += ".dds";
    return r;
}

bool decodeImageAny(const std::vector<uint8_t>& data, DdsImage& out, std::string* err, int maxSize) {
    if (data.empty()) {
        fail(err, "empty file");
        return false;
    }
    const ImageKind kind = sniffImage(data.data(), data.size());
    if (kind == ImageKind::Dds) return decodeDds(data, out, err, maxSize);
    if (kind == ImageKind::Png) {
        PngImage png;
        std::string perr;
        if (decodePng(data.data(), data.size(), png, &perr)) {
            out = DdsImage{};
            out.width = png.w;
            out.height = png.h;
            out.rgba = std::move(png.rgba);
            shrinkTo(out, maxSize);
            return true;
        }
        // interlaced and other PNGs the small reader refuses: stb_image has the full decoder
        std::string serr;
        if (decodeStb(data, out, &serr)) {
            shrinkTo(out, maxSize);
            return true;
        }
        fail(err, perr);
        return false;
    }
    if (!decodeStb(data, out, err)) return false;
    shrinkTo(out, maxSize);
    return true;
}

bool decodePaletteImage(const std::vector<uint8_t>& data, Palette& out, std::string* err) {
    if (sniffImage(data.data(), data.size()) == ImageKind::Dds)
        return readDds(data.data(), data.size(), out, err);
    DdsImage img;
    if (!decodeImageAny(data, img, err)) return false;
    Palette pal;
    pal.tones = img.width;
    pal.bands = img.height;
    const size_t pixels = img.rgba.size() / 4;
    pal.rgb.resize(pixels * 3);
    pal.alpha.resize(pixels);
    for (size_t i = 0; i < pixels; ++i) {
        std::memcpy(pal.rgb.data() + i * 3, img.rgba.data() + i * 4, 3);
        // An image has no stage lighting bit. Mark it lit so inheritLitMask can apply the stock mask.
        pal.alpha[i] = static_cast<uint8_t>(128u | (img.rgba[i * 4 + 3] >> 1));
    }
    out = std::move(pal);
    return true;
}

}  // namespace zengine
