// png_read.cpp - see png_read.h.
#include "png_read.h"

#include <algorithm>
#include <cstdlib>

#include "zipread.h"

namespace zengine {

namespace {

bool fail(std::string* err, const char* why) {
    if (err) *err = why;
    return false;
}

uint32_t be32(const uint8_t* p) { return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | uint32_t(p[3]); }

int paeth(int a, int b, int c) {
    const int p = a + b - c;
    const int pa = std::abs(p - a), pb = std::abs(p - b), pc = std::abs(p - c);
    if (pa <= pb && pa <= pc) return a;
    return pb <= pc ? b : c;
}

// the `i`-th sample (0-based, left to right) of a scanline whose samples are `depth` bits wide
int sampleAt(const uint8_t* row, size_t i, int depth) {
    switch (depth) {
        case 8: return row[i];
        case 16: return (row[i * 2] << 8) | row[i * 2 + 1];
        default: {
            const size_t bit = i * static_cast<size_t>(depth);
            const int shift = 8 - depth - static_cast<int>(bit & 7);
            return (row[bit >> 3] >> shift) & ((1 << depth) - 1);
        }
    }
}

// a sample scaled to 8 bits
uint8_t to8(int v, int depth) {
    switch (depth) {
        case 1: return v ? 255 : 0;
        case 2: return static_cast<uint8_t>(v * 85);
        case 4: return static_cast<uint8_t>(v * 17);
        case 16: return static_cast<uint8_t>(v >> 8);
        default: return static_cast<uint8_t>(v);
    }
}

}  // namespace

bool decodePng(const uint8_t* data, size_t len, PngImage& out, std::string* err) {
    out = PngImage{};
    static const uint8_t kSig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    if (!data || len < 8 || !std::equal(kSig, kSig + 8, data)) return fail(err, "not a PNG file");

    int w = 0, h = 0, depth = 0, ctype = -1, interlace = 0;
    bool haveHdr = false, haveEnd = false;
    std::vector<uint8_t> idat, palette, trns;
    size_t pos = 8;
    while (pos + 12 <= len) {
        const uint32_t clen = be32(data + pos);
        const char* type = reinterpret_cast<const char*>(data + pos + 4);
        if (clen > len - pos - 12) return fail(err, "a chunk runs past the end of the file");
        const uint8_t* body = data + pos + 8;
        const std::string t(type, 4);
        if (t == "IHDR") {
            if (clen != 13) return fail(err, "bad IHDR");
            w = static_cast<int>(be32(body));
            h = static_cast<int>(be32(body + 4));
            depth = body[8];
            ctype = body[9];
            interlace = body[12];
            if (body[10] != 0 || body[11] != 0) return fail(err, "unknown compression / filter method");
            haveHdr = true;
        } else if (!haveHdr) {
            return fail(err, "IHDR is not the first chunk");
        } else if (t == "PLTE") {
            palette.assign(body, body + clen);
        } else if (t == "tRNS") {
            trns.assign(body, body + clen);
        } else if (t == "IDAT") {
            idat.insert(idat.end(), body, body + clen);
        } else if (t == "IEND") {
            haveEnd = true;
            break;
        }
        pos += 12 + static_cast<size_t>(clen);
    }
    if (!haveHdr) return fail(err, "no IHDR");
    if (w <= 0 || h <= 0 || w > kPngMaxSide || h > kPngMaxSide) return fail(err, "the size is out of range");
    if (static_cast<size_t>(w) * static_cast<size_t>(h) > kPngMaxPixels) return fail(err, "too many pixels");
    if (interlace != 0) return fail(err, "interlaced PNGs are not supported");

    int channels = 0;
    switch (ctype) {
        case 0: channels = 1; if (depth != 1 && depth != 2 && depth != 4 && depth != 8 && depth != 16) return fail(err, "bad bit depth"); break;
        case 2: channels = 3; if (depth != 8 && depth != 16) return fail(err, "bad bit depth"); break;
        case 3: channels = 1; if (depth != 1 && depth != 2 && depth != 4 && depth != 8) return fail(err, "bad bit depth"); break;
        case 4: channels = 2; if (depth != 8 && depth != 16) return fail(err, "bad bit depth"); break;
        case 6: channels = 4; if (depth != 8 && depth != 16) return fail(err, "bad bit depth"); break;
        default: return fail(err, "unknown colour type");
    }
    if (ctype == 3 && palette.size() < 3) return fail(err, "a palette image without a palette");
    if (idat.size() < 2) return fail(err, "no pixel data");
    (void)haveEnd;   // a file cut after the last IDAT still decodes if the pixel data is whole

    const size_t bitsPerPixel = static_cast<size_t>(channels) * static_cast<size_t>(depth);
    const size_t stride = (static_cast<size_t>(w) * bitsPerPixel + 7) / 8;
    const size_t bpp = std::max<size_t>(1, bitsPerPixel / 8);   // the filters' "previous pixel" distance in bytes
    const size_t rawSize = (stride + 1) * static_cast<size_t>(h);

    // zlib wrapper: CMF (method 8), FLG (no preset dictionary), then the raw deflate stream
    if ((idat[0] & 0x0F) != 8 || (idat[1] & 0x20) || ((idat[0] << 8) | idat[1]) % 31 != 0) return fail(err, "bad zlib header");
    std::vector<uint8_t> raw;
    std::string ierr;
    if (!zipread::inflate(idat.data() + 2, idat.size() - 2, raw, rawSize, &ierr)) return fail(err, "the pixel data does not inflate");
    if (raw.size() < rawSize) return fail(err, "the pixel data is cut short");

    // undo the filters in place, row by row
    std::vector<uint8_t> zero(stride, 0);
    for (int y = 0; y < h; ++y) {
        uint8_t* row = raw.data() + static_cast<size_t>(y) * (stride + 1);
        const int f = row[0];
        uint8_t* cur = row + 1;
        const uint8_t* up = y > 0 ? raw.data() + static_cast<size_t>(y - 1) * (stride + 1) + 1 : zero.data();
        if (f > 4) return fail(err, "unknown filter type");
        for (size_t i = 0; i < stride; ++i) {
            const int a = i >= bpp ? cur[i - bpp] : 0;
            const int b = up[i];
            const int c = i >= bpp ? up[i - bpp] : 0;
            int v = cur[i];
            switch (f) {
                case 1: v += a; break;
                case 2: v += b; break;
                case 3: v += (a + b) / 2; break;
                case 4: v += paeth(a, b, c); break;
                default: break;
            }
            cur[i] = static_cast<uint8_t>(v);
        }
    }

    // a single transparent grey / RGB value (tRNS of colour types 0 and 2)
    int keyGrey = -1, keyR = -1, keyG = -1, keyB = -1;
    if (ctype == 0 && trns.size() >= 2) keyGrey = (trns[0] << 8) | trns[1];
    if (ctype == 2 && trns.size() >= 6) {
        keyR = (trns[0] << 8) | trns[1];
        keyG = (trns[2] << 8) | trns[3];
        keyB = (trns[4] << 8) | trns[5];
    }

    out.w = w;
    out.h = h;
    out.rgba.assign(static_cast<size_t>(w) * static_cast<size_t>(h) * 4, 255);
    for (int y = 0; y < h; ++y) {
        const uint8_t* row = raw.data() + static_cast<size_t>(y) * (stride + 1) + 1;
        uint8_t* dst = out.rgba.data() + static_cast<size_t>(y) * static_cast<size_t>(w) * 4;
        for (int x = 0; x < w; ++x, dst += 4) {
            const size_t px = static_cast<size_t>(x);
            switch (ctype) {
                case 0: {
                    const int g = sampleAt(row, px, depth);
                    dst[0] = dst[1] = dst[2] = to8(g, depth);
                    if (g == keyGrey) dst[3] = 0;
                    break;
                }
                case 2: {
                    const int r = sampleAt(row, px * 3, depth), g = sampleAt(row, px * 3 + 1, depth), b = sampleAt(row, px * 3 + 2, depth);
                    dst[0] = to8(r, depth);
                    dst[1] = to8(g, depth);
                    dst[2] = to8(b, depth);
                    if (r == keyR && g == keyG && b == keyB) dst[3] = 0;
                    break;
                }
                case 3: {
                    const size_t idx = static_cast<size_t>(sampleAt(row, px, depth));
                    if (idx * 3 + 2 < palette.size()) {
                        dst[0] = palette[idx * 3];
                        dst[1] = palette[idx * 3 + 1];
                        dst[2] = palette[idx * 3 + 2];
                    } else {
                        dst[0] = dst[1] = dst[2] = 0;
                    }
                    if (idx < trns.size()) dst[3] = trns[idx];
                    break;
                }
                case 4:
                    dst[0] = dst[1] = dst[2] = to8(sampleAt(row, px * 2, depth), depth);
                    dst[3] = to8(sampleAt(row, px * 2 + 1, depth), depth);
                    break;
                default:   // 6
                    dst[0] = to8(sampleAt(row, px * 4, depth), depth);
                    dst[1] = to8(sampleAt(row, px * 4 + 1, depth), depth);
                    dst[2] = to8(sampleAt(row, px * 4 + 2, depth), depth);
                    dst[3] = to8(sampleAt(row, px * 4 + 3, depth), depth);
                    break;
            }
        }
    }
    return true;
}

}  // namespace zengine
