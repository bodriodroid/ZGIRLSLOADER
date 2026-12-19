#include "replay_store.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <system_error>

namespace fs = std::filesystem;

namespace zengine {
namespace replay {

namespace {
std::string path(const std::string& dir, int n, const char* ext) {
    std::string d = dir;
    if (!d.empty() && d.back() != '/' && d.back() != '\\') d += '/';
    return d + baseName(n) + ext;
}

bool readAll(const std::string& p, std::string& out) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return true;
}

bool writeAll(const std::string& p, const void* data, size_t n) {
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write(static_cast<const char*>(data), static_cast<std::streamsize>(n));
    return static_cast<bool>(f);
}
}  // namespace

std::vector<int> numbers(const std::string& dir) {
    std::vector<int> ini, rnd, out;
    std::error_code ec;
    if (dir.empty() || !fs::is_directory(dir, ec)) return out;
    for (const auto& e : fs::directory_iterator(dir, ec)) {
        const std::string name = e.path().filename().string();
        const int n = numberOf(name);
        if (n < 0) continue;
        if (e.path().extension() == ".ini") ini.push_back(n);
        else if (e.path().extension() == ".rnd") rnd.push_back(n);
    }
    std::sort(ini.begin(), ini.end());
    std::sort(rnd.begin(), rnd.end());
    std::set_intersection(ini.begin(), ini.end(), rnd.begin(), rnd.end(), std::back_inserter(out));
    return out;
}

std::vector<Entry> list(const std::string& dir) {
    std::vector<Entry> out;
    std::vector<int> n = numbers(dir);
    std::reverse(n.begin(), n.end());
    for (int i : n) {
        std::string text;
        Entry e;
        e.number = i;
        if (readAll(path(dir, i, ".ini"), text) && readIni(text, e.head)) out.push_back(std::move(e));
    }
    return out;
}

int save(const std::string& dir, Header head, const std::vector<Frame>& frames, int keep) {
    std::error_code ec;
    if (dir.empty()) return -1;
    fs::create_directories(dir, ec);
    if (!fs::is_directory(dir, ec)) return -1;
    // numbers taken by either file, so a half-written pair is never overwritten
    std::vector<int> taken;
    for (const auto& e : fs::directory_iterator(dir, ec)) {
        const int n = numberOf(e.path().filename().string());
        if (n >= 0) taken.push_back(n);
    }
    const int n = nextNumber(taken);
    head.ticks = static_cast<uint32_t>(frames.size());
    const std::vector<uint8_t> bytes = packInputs(frames);
    const std::string ini = writeIni(head);
    // the inputs first: a replay is listed only once its set-up exists
    if (!writeAll(path(dir, n, ".rnd"), bytes.data(), bytes.size()) || !writeAll(path(dir, n, ".ini"), ini.data(), ini.size())) {
        fs::remove(path(dir, n, ".rnd"), ec);
        fs::remove(path(dir, n, ".ini"), ec);
        return -1;
    }
    for (int old : toPrune(numbers(dir), keep)) remove(dir, old);
    return n;
}

bool load(const std::string& dir, int number, Header& head, std::vector<Frame>& frames) {
    std::string text, raw;
    if (!readAll(path(dir, number, ".ini"), text) || !readIni(text, head)) return false;
    if (!readAll(path(dir, number, ".rnd"), raw)) return false;
    if (!unpackInputs(std::vector<uint8_t>(raw.begin(), raw.end()), frames)) return false;
    return true;
}

bool remove(const std::string& dir, int number) {
    std::error_code ec;
    const bool a = fs::remove(path(dir, number, ".ini"), ec);
    const bool b = fs::remove(path(dir, number, ".rnd"), ec);
    return a || b;
}

}  // namespace replay
}  // namespace zengine
