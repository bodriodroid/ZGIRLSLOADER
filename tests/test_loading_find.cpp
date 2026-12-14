// The start-up screen finds the game's own loading screen (loading_<lang>.spr.msb + .dds, in the Sprites folder) without indexing the data.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "loading_find.h"

namespace fs = std::filesystem;
using zengine::findLoadingFiles;

static int g_fail = 0;
#define CHECK(c)                                                                  \
    do {                                                                          \
        if (!(c)) {                                                               \
            std::printf("  FAIL line %d: %s\n", __LINE__, #c);                    \
            ++g_fail;                                                             \
        }                                                                         \
    } while (0)

static void touch(const fs::path& p) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << "x";
}

int main() {
    const fs::path root = fs::temp_directory_path() / "zdroid_loadfind_test";
    fs::remove_all(root);

    std::printf("[the Sprites folder under the data root, any case]\n");
    touch(root / "a" / "Data" / "Sprites" / "Loading_EN.spr.msb");
    touch(root / "a" / "Data" / "Sprites" / "LOADING_EN.DDS");
    touch(root / "a" / "Data" / "Sprites" / "loading_es.spr.msb");   // (the Spanish pair is incomplete: its .dds is missing)
    std::string msb, dds;
    CHECK(findLoadingFiles({(root / "a").string()}, "en", msb, dds));
    CHECK(fs::path(msb).filename() == "Loading_EN.spr.msb" && fs::path(dds).filename() == "LOADING_EN.DDS");
    msb.clear();
    dds.clear();
    CHECK(findLoadingFiles({(root / "a").string()}, "es", msb, dds));   // no complete Spanish pair: English
    CHECK(fs::path(msb).filename() == "Loading_EN.spr.msb");
    touch(root / "a" / "Data" / "Sprites" / "loading_es.dds");
    CHECK(findLoadingFiles({(root / "a").string()}, "es", msb, dds));   // now the language's own
    CHECK(fs::path(msb).filename() == "loading_es.spr.msb" && fs::path(dds).filename() == "loading_es.dds");

    std::printf("[several roots, hidden and unpacked folders, nothing there]\n");
    touch(root / "b" / ".hidden" / "loading_en.spr.msb");
    touch(root / "b" / ".hidden" / "loading_en.dds");
    touch(root / "b" / "mods" / "loading_en.spr.msb");
    touch(root / "b" / "mods" / "loading_en.dds");
    CHECK(!findLoadingFiles({(root / "b").string()}, "en", msb, dds));
    CHECK(!findLoadingFiles({}, "en", msb, dds));
    CHECK(!findLoadingFiles({(root / "does_not_exist").string()}, "en", msb, dds));
    CHECK(findLoadingFiles({(root / "b").string(), (root / "a").string()}, "en", msb, dds));   // the second root has it
    CHECK(msb.find("/a/") != std::string::npos);

    std::printf("[a pair split over two folders is not a pair]\n");
    touch(root / "c" / "x" / "loading_en.spr.msb");
    touch(root / "c" / "y" / "loading_en.dds");
    CHECK(!findLoadingFiles({(root / "c").string()}, "en", msb, dds));

    std::printf("[too deep: not searched]\n");
    touch(root / "d" / "1" / "2" / "3" / "4" / "5" / "loading_en.spr.msb");
    touch(root / "d" / "1" / "2" / "3" / "4" / "5" / "loading_en.dds");
    CHECK(!findLoadingFiles({(root / "d").string()}, "en", msb, dds));

    fs::remove_all(root);
    std::printf("%s\n", g_fail ? "FAILED" : "ok");
    return g_fail ? 1 : 0;
}
