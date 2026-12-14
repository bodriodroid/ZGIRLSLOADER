#include "loading_find.h"

#include <cctype>
#include <chrono>
#include <filesystem>
#include <system_error>
#include <utility>

namespace zengine {
namespace {
std::string lowerName(const std::string& s) {
    std::string o = s;
    for (char& c : o) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return o;
}
}  // namespace

bool findLoadingFiles(const std::vector<std::string>& dirs, const std::string& lang, std::string& msbPath, std::string& ddsPath,
                              int budgetMs) {
    namespace fs = std::filesystem;
    const auto t0 = std::chrono::steady_clock::now();
    const auto over = [&] { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count() > budgetMs; };
    std::vector<std::string> stems;
    if (!lang.empty() && lang != "jp" && lang != "en") stems.push_back("loading_" + lang);
    stems.push_back("loading_en");
    // folders named like the game's own are tried before the rest of a level (the Sprites folder, usually)
    const auto likely = [](const std::string& n) { return n == "sprites" || n == "sprite" || n == "data" || n == "ui" || n == "characters"; };
    for (const std::string& stem : stems) {
        for (const std::string& root : dirs) {
            if (root.empty()) continue;
            std::vector<std::pair<std::string, int>> level{{root, 0}};
            while (!level.empty() && !over()) {
                std::vector<std::pair<std::string, int>> next, later;
                for (const auto& [dir, depth] : level) {
                    std::error_code ec;
                    std::string msb, dds;
                    std::vector<std::pair<std::string, int>> kids;
                    for (fs::directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
                        std::error_code e2;
                        const std::string name = lowerName(it->path().filename().string());
                        if (it->is_directory(e2)) {
                            if (depth >= 4 || name.empty() || name[0] == '.' || name == "unpacked_gfs" || name == "skgsteam" || name == "mods" ||
                                name == "extract" || name == "build" || name == "analysis" || name == "analysis_v2")
                                continue;
                            kids.emplace_back(it->path().string(), depth + 1);
                            if (likely(name)) next.push_back(kids.back());
                        } else if (name == stem + ".spr.msb") {
                            msb = it->path().string();
                        } else if (name == stem + ".dds") {
                            dds = it->path().string();
                        }
                    }
                    if (!msb.empty() && !dds.empty()) {
                        msbPath = msb;
                        ddsPath = dds;
                        return true;
                    }
                    for (auto& k : kids)
                        if (!likely(lowerName(fs::path(k.first).filename().string()))) later.push_back(std::move(k));
                    if (over()) break;
                }
                next.insert(next.end(), later.begin(), later.end());
                level = std::move(next);
            }
        }
    }
    return false;
}
}  // namespace zengine
