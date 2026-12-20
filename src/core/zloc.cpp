#include "zloc.h"

#include <algorithm>
#include <cstdio>
#include <deque>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string_view>
#include <unordered_map>

#include "menu_data.h"

namespace fs = std::filesystem;

namespace zengine {
namespace zloc {

namespace {

// Every string of the loader as {English, built-in Spanish}.  Written by tools/zloc_extract.py from the pairs in src/.
const P kTable[] = {
#include "zloc_table.inc"
};
constexpr size_t kTableN = sizeof(kTable) / sizeof(kTable[0]);

constexpr const char* kNameKey = "ZLoader.LanguageName";

struct State {
    std::mutex m;
    std::string lang = "en";
    std::string folder;
    std::map<std::string, std::unique_ptr<Localization>> files;   // code -> what Z_<code>_loc.json said (null: no such file)
    std::unordered_map<std::string_view, const char*> cache;       // English text -> the answer in `lang`
    std::deque<std::string> pool;                                   // owns every string handed out (never shrinks)
    std::vector<Language> langs;
};

State& st() {
    static State s;
    return s;
}

bool readAll(const fs::path& p, std::string& out) {
    std::FILE* f = std::fopen(p.string().c_str(), "rb");
    if (!f) return false;
    out.clear();
    char buf[8192];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
    std::fclose(f);
    return true;
}

bool writeAll(const fs::path& p, const std::string& text) {
    std::FILE* f = std::fopen(p.string().c_str(), "wb");
    if (!f) return false;
    const bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size();
    std::fclose(f);
    return ok;
}

std::string lowerOf(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// The file of `code`, loaded on first use.  Caller holds the lock.
const Localization* fileOf(State& s, const std::string& code) {
    auto it = s.files.find(code);
    if (it != s.files.end()) return it->second.get();
    std::unique_ptr<Localization> loc;
    std::string text;
    if (!s.folder.empty() && validCode(code) && readAll(fs::path(s.folder) / fileNameFor(code), text)) {
        loc = std::make_unique<Localization>();
        std::string err;
        if (!loc->parseJson(text, &err)) std::printf("[zloc] %s: %s (using what was read)\n", fileNameFor(code).c_str(), err.c_str());
    }
    const Localization* r = loc.get();
    s.files.emplace(code, std::move(loc));
    return r;
}

const char* keep(State& s, const std::string& v) {
    s.pool.push_back(v);
    return s.pool.back().c_str();
}

void scan(State& s) {
    s.langs.clear();
    std::set<std::string> seen;
    std::error_code ec;
    if (!s.folder.empty() && fs::is_directory(s.folder, ec)) {
        for (fs::directory_iterator it(s.folder, ec), end; !ec && it != end; it.increment(ec)) {
            std::error_code e2;
            if (!it->is_regular_file(e2)) continue;
            const std::string n = it->path().filename().string();
            if (n.size() < 12 || n.compare(0, 2, "Z_") != 0 || n.compare(n.size() - 9, 9, "_loc.json") != 0) continue;
            const std::string code = n.substr(2, n.size() - 2 - 9);
            if (!validCode(code) || !seen.insert(code).second) continue;
            Language l;
            l.code = code;
            l.bundled = code == "en" || code == "es";
            const Localization* f = fileOf(s, code);
            l.name = f ? f->trOr(kNameKey, code) : code;
            if (l.name.empty()) l.name = code;
            s.langs.push_back(l);
        }
    }
    for (const char* c : {"en", "es"})
        if (seen.insert(c).second) s.langs.push_back({c, std::string(c) == "en" ? "English" : "Español", true});
    std::sort(s.langs.begin(), s.langs.end(), [](const Language& a, const Language& b) { return a.code < b.code; });
}

std::string templateFor(const std::string& code) {
    const bool es = code == "es";
    std::string o = "{\n  " + jsonString(kNameKey) + ": " + jsonString(es ? "Español" : "English");
    std::set<std::string> seen;
    for (size_t i = 0; i < kTableN; ++i) {
        const std::string en = kTable[i].en;
        if (!seen.insert(en).second) continue;
        o += ",\n  " + jsonString(en) + ": " + jsonString(es ? kTable[i].es : kTable[i].en);
    }
    o += "\n}\n";
    return o;
}

const char* kReadme =
    "LangZLoader - the loader's own text, one file per language\n"
    "==========================================================\n\n"
    "Z_en_loc.json   English        Z_es_loc.json   Espanol\n\n"
    "Same format as core's es_loc.json: one flat JSON object, the KEY is the English text exactly as the loader writes it and the VALUE is the\n"
    "translation.  Keep the key, keep placeholders such as %d, %s and {1} where they are, and keep \\n for line breaks.\n"
    "These files translate what the loader adds (Replays, Mods, Controls, Training Options, the pause-menu extras ...).  The game's own text\n"
    "still comes from core/localization/<lang>_loc.json.\n\n"
    "Edit a file and restart the loader: your changes win over the built-in text and are never overwritten by an update.  A line you leave\n"
    "out (or a string added by a newer version) falls back to Z_en_loc.json and then to the English text.\n\n"
    "ANOTHER LANGUAGE\n"
    "  1. Copy Z_en_loc.json to Z_<code>_loc.json  (code = lower case letters / digits / - / _, for example Z_ca_loc.json, Z_pt-br_loc.json).\n"
    "  2. Translate the values.  Set the first line, \"ZLoader.LanguageName\", to the name you want to see in Settings > Language.\n"
    "  3. Restart: the language is in the list.  For the game's own text in that language add a <code>_loc.json to a resource pack.\n"
    "     (de, fr, it, pt, jp are already in the list: their Z_<code>_loc.json just has to exist.)\n\n"
    "Carpeta de idiomas del cargador: cada archivo Z_<codigo>_loc.json traduce los textos propios del cargador. Para un idioma nuevo copia\n"
    "Z_en_loc.json como Z_<codigo>_loc.json, traduce los valores y cambia \"ZLoader.LanguageName\" por el nombre que saldra en Ajustes > Idioma.\n";

}  // namespace

// ---------------------------------------------------------------------------------------------------------------- lookup

const char* tr(const char* en, const char* es) {
    if (!en) return "";
    State& s = st();
    std::lock_guard<std::mutex> lock(s.m);
    const auto hit = s.cache.find(std::string_view(en));
    if (hit != s.cache.end()) return hit->second;
    const std::string key(en);
    const char* answer = nullptr;
    if (const Localization* f = fileOf(s, s.lang); f && f->has(key)) answer = keep(s, f->tr(key));
    if (!answer && s.lang == "es" && es) answer = es;   // a literal of the program: lives forever
    if (!answer && s.lang != "es")
        if (const Localization* f = fileOf(s, "en"); f && f->has(key)) answer = keep(s, f->tr(key));
    if (!answer) answer = en;
    const char* k = keep(s, key);
    s.cache.emplace(std::string_view(k), answer);
    return answer;
}

bool has(const char* en) {
    if (!en) return false;
    State& s = st();
    std::lock_guard<std::mutex> lock(s.m);
    const Localization* f = fileOf(s, s.lang);
    return f && f->has(en);
}

void setLanguage(const std::string& code) {
    State& s = st();
    std::lock_guard<std::mutex> lock(s.m);
    const std::string c = lowerOf(code);
    const std::string want = validCode(c) ? c : std::string("en");
    if (want == s.lang) return;
    s.lang = want;
    s.cache.clear();
}

std::string language() {
    State& s = st();
    std::lock_guard<std::mutex> lock(s.m);
    return s.lang;
}

// ---------------------------------------------------------------------------------------------------------------- folder

std::string fileNameFor(const std::string& code) { return "Z_" + code + "_loc.json"; }

bool validCode(const std::string& code) {
    if (code.empty() || code.size() > 12) return false;
    for (char c : code)
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_')) return false;
    return true;
}

std::string folderIn(const std::string& modsRoot) { return (fs::path(modsRoot) / kFolderName).string(); }

bool ensureFolder(const std::string& folder, std::vector<std::string>* log) {
    if (folder.empty()) return false;
    std::error_code ec;
    const bool existed = fs::is_directory(folder, ec);
    fs::create_directories(folder, ec);
    if (!fs::is_directory(folder, ec)) return false;
    if (!existed && log) log->push_back("created " + folder);
    bool ok = true;
    auto missing = [&](const char* name, const std::string& text) {
        const fs::path p = fs::path(folder) / name;
        if (fs::exists(p, ec)) return;
        if (writeAll(p, text)) {
            if (log) log->push_back(std::string("wrote ") + name);
        } else {
            ok = false;
        }
    };
    missing("Z_en_loc.json", templateFor("en"));
    missing("Z_es_loc.json", templateFor("es"));
    missing("README.txt", kReadme);
    return ok;
}

void attach(const std::string& folder) {
    State& s = st();
    std::lock_guard<std::mutex> lock(s.m);
    s.folder = folder;
    s.files.clear();
    s.cache.clear();
    scan(s);
}

const std::string& folder() { return st().folder; }

std::vector<Language> languages() {
    State& s = st();
    std::lock_guard<std::mutex> lock(s.m);
    if (s.langs.empty()) scan(s);
    return s.langs;
}

std::string codeForName(const std::string& name) {
    if (name.empty()) return std::string();
    for (const Language& l : languages())
        if (l.name == name) return l.code;
    return std::string();
}

// ---------------------------------------------------------------------------------------------------------------- templates

size_t builtinCount() {
    std::set<std::string> seen;
    for (size_t i = 0; i < kTableN; ++i) seen.insert(kTable[i].en);
    return seen.size();
}

std::string templateJson(const std::string& code) { return templateFor(code); }

int missingIn(const std::string& code) {
    State& s = st();
    std::lock_guard<std::mutex> lock(s.m);
    const Localization* f = fileOf(s, code);
    if (!f) return -1;
    std::set<std::string> seen;
    int n = 0;
    for (size_t i = 0; i < kTableN; ++i)
        if (seen.insert(kTable[i].en).second && !f->has(kTable[i].en)) ++n;
    return n;
}

std::string jsonString(const std::string& v) {
    std::string o = "\"";
    for (char ch : v) {
        const unsigned char c = static_cast<unsigned char>(ch);
        switch (c) {
            case '"': o += "\\\""; break;
            case '\\': o += "\\\\"; break;
            case '\n': o += "\\n"; break;
            case '\r': o += "\\r"; break;
            case '\t': o += "\\t"; break;
            default:
                if (c < 0x20) {
                    char b[8];
                    std::snprintf(b, sizeof b, "\\u%04x", c);
                    o += b;
                } else {
                    o += ch;
                }
        }
    }
    return o + "\"";
}

}  // namespace zloc
}  // namespace zengine
