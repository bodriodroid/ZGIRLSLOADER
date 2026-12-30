// test_image_any.cpp - src/core/image_any.*: every picture format the app reads as a texture (.png own reader + stb fallback for the
// interlaced ones, .jpg .bmp .tga raw and RLE .gif .psd .ppm, and .dds passing through), the refusals, the maxSize shrink, and the Vfs
// rule that a picture answers to the ".dds" name of the same stem (packs, overrides, mount order).
// The pictures are bytes made by tests/gen_image_any_data.py (tests/image_any_data.h).
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "image_any.h"
#include "gamedata.h"
#include "image_any_data.h"
#include "vfs.h"

using namespace zengine;
namespace fs = std::filesystem;

static int g_fail = 0, g_n = 0;
#define CHECK(c)                                                \
    do {                                                        \
        ++g_n;                                                  \
        if (!(c)) {                                             \
            ++g_fail;                                           \
            std::printf("  FAIL line %d: %s\n", __LINE__, #c);  \
        }                                                       \
    } while (0)

template <size_t N>
static std::vector<uint8_t> bytes(const unsigned char (&a)[N]) {
    return std::vector<uint8_t>(a, a + N);
}

template <size_t N>
static bool sameRgba(const DdsImage& im, const unsigned char (&exp)[N]) {
    return im.width == IMG_W && im.height == IMG_H && im.rgba.size() == N && std::memcmp(im.rgba.data(), exp, N) == 0;
}

// every channel within `tol` of (r,g,b,a) over the whole picture
static bool allNear(const DdsImage& im, int r, int g, int b, int a, int tol) {
    if (im.rgba.empty()) return false;
    for (size_t i = 0; i + 3 < im.rgba.size(); i += 4) {
        const int d[4] = {im.rgba[i] - r, im.rgba[i + 1] - g, im.rgba[i + 2] - b, im.rgba[i + 3] - a};
        for (int c : d)
            if (c > tol || c < -tol) return false;
    }
    return true;
}

static bool writeFile(const fs::path& p, const std::string& body) {
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    std::ofstream f(p, std::ios::binary);
    f << body;
    return static_cast<bool>(f);
}

static std::string lowerStr(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    return s;
}

int main() {
    // ---- sniffing
    {
        const auto png = bytes(kPngRgba), jpg = bytes(kJpegSolid), bmp = bytes(kBmp24), gif = bytes(kGif), psd = bytes(kPsd), ppm = bytes(kPpm),
                   dds = bytes(kDds32), tga = bytes(kTgaRaw);
        CHECK(sniffImage(png.data(), png.size()) == ImageKind::Png);
        CHECK(sniffImage(jpg.data(), jpg.size()) == ImageKind::Jpeg);
        CHECK(sniffImage(bmp.data(), bmp.size()) == ImageKind::Bmp);
        CHECK(sniffImage(gif.data(), gif.size()) == ImageKind::Gif);
        CHECK(sniffImage(psd.data(), psd.size()) == ImageKind::Psd);
        CHECK(sniffImage(ppm.data(), ppm.size()) == ImageKind::Pnm);
        CHECK(sniffImage(dds.data(), dds.size()) == ImageKind::Dds);
        CHECK(sniffImage(tga.data(), tga.size()) == ImageKind::Tga);
        const uint8_t junk[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20};
        CHECK(sniffImage(junk, sizeof junk) == ImageKind::Unknown);
        CHECK(sniffImage(junk, 0) == ImageKind::Unknown);
        CHECK(std::string(imageKindName(ImageKind::Jpeg)) == "jpeg");
    }

    // ---- exact formats
    {
        DdsImage im;
        std::string err;
        CHECK(decodeImageAny(bytes(kPngRgba), im, &err) && sameRgba(im, kExpAlpha));
        CHECK(decodeImageAny(bytes(kPngInterlaced), im, &err) && sameRgba(im, kExpAlpha));   // the own reader refuses Adam7; stb reads it
        CHECK(decodeImageAny(bytes(kBmp24), im, &err) && sameRgba(im, kExpOpaque));
        CHECK(decodeImageAny(bytes(kTgaRaw), im, &err) && sameRgba(im, kExpAlpha));
        CHECK(decodeImageAny(bytes(kTgaRle), im, &err) && sameRgba(im, kExpAlpha));
        CHECK(decodeImageAny(bytes(kGif), im, &err) && sameRgba(im, kExpPal));
        CHECK(decodeImageAny(bytes(kPpm), im, &err) && sameRgba(im, kExpOpaque));
        CHECK(decodeImageAny(bytes(kPsd), im, &err) && sameRgba(im, kExpOpaque));
        CHECK(decodeImageAny(bytes(kDds32), im, &err) && sameRgba(im, kExpAlpha));
        CHECK(im.format == DdsFormat::BGRA8);
        CHECK(decodeImageAny(bytes(kPngRgba), im, &err) && im.format == DdsFormat::Unknown && im.mipLevels == 1);
    }

    {
        Palette png, dds;
        CHECK(decodePaletteImage(bytes(kPngRgba), png) && decodePaletteImage(bytes(kDds32), dds));
        CHECK(png.tones == IMG_W && png.bands == IMG_H && png.rgb == dds.rgb);
        CHECK(png.alpha.size() == IMG_W * IMG_H);
        bool correct = true;
        for (size_t i = 0; i < png.alpha.size(); ++i)
            if (png.alpha[i] != (128u | (kExpAlpha[4 * i + 3] >> 1))) correct = false;
        CHECK(correct);
        CHECK(!decodePaletteImage({}, png));
        CharacterAssets hero;
        hero.palettes = {{"1p", "one"}, {"2p", "two"}, {"5p", "five"}, {"mod:example", "extra"}};
        CHECK(mirrorColours(hero, "", {}).empty());
        CHECK(mirrorColours(hero, "", {"two"}).empty());
        CHECK(mirrorColours(hero, "one", {""}) == std::vector<int>({1, 2}));
        CHECK(mirrorColours(hero, "two", {"two"}) == std::vector<int>({0, 2}));
        CHECK(mirrorColours(hero, "", {"two", "", "five"}).empty());
        CHECK(mirrorColours(hero, "", {"five", "one"}) == std::vector<int>({1}));
        CHECK(mirrorColours(hero, "extra", {"extra"}) == std::vector<int>({0, 1, 2}));
        hero.palettes.resize(1);
        CHECK(mirrorColours(hero, "", {""}).empty());
    }

    // ---- JPEG (lossy: a flat colour stays within a few levels)
    {
        DdsImage im;
        CHECK(decodeImageAny(bytes(kJpegSolid), im) && im.width == 16 && im.height == 16 && allNear(im, 200, 40, 90, 255, 8));
    }

    // ---- the kind comes from the bytes, not from a name: a "foo.dds" that holds a PNG is read as a PNG (nothing here looks at a name)
    // ---- refusals
    {
        DdsImage im;
        std::string err;
        CHECK(!decodeImageAny({}, im, &err) && !err.empty());
        err.clear();
        CHECK(!decodeImageAny(std::vector<uint8_t>(64, 0x41), im, &err) && !err.empty());
        std::vector<uint8_t> cut = bytes(kJpegSolid);
        cut.resize(cut.size() / 3);
        CHECK(!decodeImageAny(cut, im, &err) || im.width == 16);   // a cut JPEG may come back partly grey; it must not crash
        std::vector<uint8_t> cutPng = bytes(kPngRgba);
        cutPng.resize(cutPng.size() - 40);
        err.clear();
        CHECK(!decodeImageAny(cutPng, im, &err));
        // a PNG whose header claims 20000 x 20000
        std::vector<uint8_t> big = bytes(kPngRgba);
        big[16] = 0;
        big[17] = 0;
        big[18] = 0x4e;
        big[19] = 0x20;
        big[20] = 0;
        big[21] = 0;
        big[22] = 0x4e;
        big[23] = 0x20;
        err.clear();
        CHECK(!decodeImageAny(big, im, &err));
    }

    // ---- maxSize: halved while the larger side stays >= maxSize
    {
        DdsImage im;
        CHECK(decodeImageAny(bytes(kJpegSolid), im, nullptr, 8) && im.width == 8 && im.height == 8 && im.rgba.size() == 8u * 8u * 4u);
        CHECK(decodeImageAny(bytes(kJpegSolid), im, nullptr, 5) && im.width == 8);    // 16 -> 8 (8/2 = 4 < 5 stops)
        CHECK(decodeImageAny(bytes(kJpegSolid), im, nullptr, 100) && im.width == 16);   // already smaller than the limit: untouched
        CHECK(decodeImageAny(bytes(kPngRgba), im, nullptr, 4) && im.width == 4 && im.height == 3);
        CHECK(decodeImageAny(bytes(kPngRgba), im, nullptr, 0) && im.width == IMG_W);
    }

    // ---- extensions
    {
        CHECK(isImageExtension(".png") && isImageExtension(".PNG") && isImageExtension(".jpeg") && isImageExtension(".Tga") && isImageExtension(".gif"));
        CHECK(!isImageExtension(".dds") && !isImageExtension(".txt") && !isImageExtension("png") && !isImageExtension(""));
        CHECK(ddsAliasOf("ui/Logo.PNG") == "ui/Logo.dds");
        CHECK(ddsAliasOf("a.b/c") == "");
        CHECK(ddsAliasOf("a.b/c.jpg") == "a.b/c.dds");
        CHECK(ddsAliasOf("ui/logo.dds").empty());
        CHECK(ddsAliasOf("ui\\logo.bmp") == "ui\\logo.dds");
        CHECK(ddsAliasOf(".png").empty());
    }

    // ---- Vfs: a picture answers to the .dds name
    {
        const fs::path root = fs::temp_directory_path() / ("zg_img_any_" + std::to_string(static_cast<long>(std::time(nullptr))) + "_" + std::to_string(g_n));
        std::error_code ec;
        fs::remove_all(root, ec);
        const std::string PNG(reinterpret_cast<const char*>(kPngRgba), sizeof kPngRgba);
        const std::string DDS(reinterpret_cast<const char*>(kDds32), sizeof kDds32);
        CHECK(writeFile(root / "game/ui/logo.dds", DDS));
        CHECK(writeFile(root / "game/ui/other.dds", DDS));
        CHECK(writeFile(root / "pack/logo.png", PNG));                        // replaces logo.dds by name
        CHECK(writeFile(root / "pack/brand_new.png", PNG));                   // no .dds of that name in the game at all
        CHECK(writeFile(root / "both/ui/same.dds", DDS));
        CHECK(writeFile(root / "both/ui/same.png", PNG));                     // same mount: the real .dds wins
        CHECK(writeFile(root / "late/ui/other.JPG", PNG));                    // a later mount beats an earlier one
        CHECK(writeFile(root / "ovr/mine.bmp", PNG));

        Vfs v;
        CHECK(v.mount((root / "game").string()) == 2);
        std::string real;
        CHECK(v.resolve("ui/logo.dds", &real) && lowerStr(real).find("game/ui/logo.dds") != std::string::npos);

        // pack: by name
        CHECK(v.mountByName((root / "pack").string(), {}) == 2);
        CHECK(v.resolve("ui/logo.dds", &real) && lowerStr(real).find("pack/logo.png") != std::string::npos);
        CHECK(v.resolve("logo.dds", &real) && lowerStr(real).find("pack/logo.png") != std::string::npos);
        CHECK(v.resolve("logo.png", &real) && lowerStr(real).find("pack/logo.png") != std::string::npos);
        CHECK(v.resolve("ui/other.dds", &real) && lowerStr(real).find("game/ui/other.dds") != std::string::npos);   // untouched
        CHECK(v.resolve("brand_new.dds", &real) && lowerStr(real).find("pack/brand_new.png") != std::string::npos);
        bool seen = false;
        for (const std::string& f : v.findByName("logo.dds"))
            if (lowerStr(f).find("pack/logo.png") != std::string::npos) seen = true;
        CHECK(seen);

        // inside one mount a real .dds beats a picture of the same name
        Vfs w;
        CHECK(w.mount((root / "both").string()) == 2);
        CHECK(w.resolve("ui/same.dds", &real) && lowerStr(real).find("same.dds") != std::string::npos);
        CHECK(w.resolve("same.png", &real) && lowerStr(real).find("same.png") != std::string::npos);

        // a later mount (even a .JPG in capitals) beats the game's .dds
        CHECK(v.mount((root / "late").string()) == 1);
        CHECK(v.resolve("ui/other.dds", &real) && lowerStr(real).find("late/ui/other.jpg") != std::string::npos);

        // overrides: a rule whose game path is a picture name, and one whose real file is a picture
        CHECK(v.mountOverrides({{"ui/mine.bmp", (root / "ovr/mine.bmp").string()}, {"ui/logo.dds", (root / "ovr/mine.bmp").string()}}) == 2);
        CHECK(v.resolve("ui/mine.dds", &real) && lowerStr(real).find("ovr/mine.bmp") != std::string::npos);
        CHECK(v.resolve("ui/logo.dds", &real) && lowerStr(real).find("ovr/mine.bmp") != std::string::npos);

        // the real files decode through the one entry point whatever their name
        std::vector<uint8_t> data;
        CHECK(v.read("ui/logo.dds", data));
        DdsImage im;
        CHECK(decodeImageAny(data, im) && sameRgba(im, kExpAlpha));
        fs::remove_all(root, ec);
    }

    std::printf("image_any: %d checks, %d failed\n", g_n, g_fail);
    return g_fail ? 1 : 0;
}
