#include "vfs.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <set>
#include <unordered_map>

#include "image_any.h"
#include "vault.h"

namespace fs = std::filesystem;

namespace zengine {

namespace {

char lowerAscii(char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; }

std::string lowerCopy(std::string_view s) {
    std::string r(s);
    for (char& c : r) c = lowerAscii(c);
    return r;
}

const std::set<std::string>& skipDirs() {
    static const std::set<std::string> s = {"extract", "build", "analysis", "analysis_v2", "skgsteam", "mods"};
    return s;
}

std::string baseName(const std::string& key) {
    size_t p = key.rfind('/');
    return p == std::string::npos ? key : key.substr(p + 1);
}

// ".ext" = the file ends with it; anything else = the file's own name (case-insensitive)
bool skipMatches(const std::string& lowRel, const std::string& rule) {
    if (rule.empty()) return false;
    if (rule[0] == '.') return lowRel.size() >= rule.size() && lowRel.compare(lowRel.size() - rule.size(), rule.size(), rule) == 0;
    return baseName(lowRel) == rule;
}

}  // namespace

std::string normalizeKey(std::string_view path) {
    std::string out;
    out.reserve(path.size());
    for (char c : path) {
        if (c == '\\') c = '/';
        c = lowerAscii(c);
        if (c == '/' && !out.empty() && out.back() == '/') continue;  // collapse "//"
        out.push_back(c);
    }
    size_t start = 0;
    while (start < out.size()) {
        if (out[start] == '/') ++start;
        else if (out.compare(start, 2, "./") == 0) start += 2;
        else break;
    }
    out.erase(0, start);
    return out;
}

bool readFile(const std::string& path, std::vector<uint8_t>& out) {
    if (vault::isVirtualPath(path)) return vault::readVirtual(path, out);
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    out.clear();
    uint8_t buf[1 << 16];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) out.insert(out.end(), buf, buf + n);
    bool ok = !std::ferror(f);
    std::fclose(f);
    return ok;
}

size_t Vfs::mount(const std::string& dir) {
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) return 0;
    const int order = static_cast<int>(mounts_.size());
    mounts_.push_back(dir);

    // Collect first and sort so the index does not depend on directory iteration order.
    std::vector<std::pair<std::string, std::string>> found;  // {relative key path, real path}
    fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end;
    for (; !ec && it != end; it.increment(ec)) {
        const fs::directory_entry& de = *it;
        std::error_code ec2;
        if (de.is_directory(ec2)) {
            if (skipDirs().count(lowerCopy(de.path().filename().string()))) it.disable_recursion_pending();
            continue;
        }
        if (!de.is_regular_file(ec2)) continue;
        std::string rel = fs::relative(de.path(), dir, ec2).generic_string();
        if (ec2 || rel.empty() || lowerCopy(rel) == ".zipsrc") continue;
        found.emplace_back(std::move(rel), de.path().string());
    }
    std::sort(found.begin(), found.end());

    for (const auto& [rel, real] : found) addFile(real, rel, order);
    return found.size();
}

bool Vfs::prefer(const Entry& e, int order, size_t depth, bool alias) {
    if (order != e.mountOrder) return order > e.mountOrder;
    if (alias != e.alias) return !alias;
    return depth < e.depth;
}

void Vfs::indexKey(const std::string& key, const std::string& real, int order, bool alias) {
    // index under every path suffix: "a/b/c.txt", "b/c.txt", "c.txt"
    const size_t parts = static_cast<size_t>(std::count(key.begin(), key.end(), '/')) + 1;
    size_t pos = 0;
    while (true) {
        // depth = total path parts of the FILE, so shallower files win for a shared suffix
        const std::string suffix = key.substr(pos);
        auto ins = bySuffix_.emplace(suffix, Entry{real, order, parts, alias});
        if (!ins.second) {
            Entry& e = ins.first->second;
            if (prefer(e, order, parts, alias)) e = Entry{real, order, parts, alias};
        }
        size_t slash = key.find('/', pos);
        if (slash == std::string::npos) break;
        pos = slash + 1;
    }
}

void Vfs::addFile(const std::string& real, const std::string& rel, int order) {
    files_.push_back(real);
    const std::string key = normalizeKey(rel);
    {
        std::vector<std::string>& full = fullByName_[baseName(key)];
        if (std::find(full.begin(), full.end(), key) == full.end()) full.push_back(key);
    }
    indexKey(key, real, order, false);
    byName_[baseName(key)].push_back({real, order, 0, false});
    const std::string alias = ddsAliasOf(key);   // "ui/logo.png" -> "ui/logo.dds"
    if (!alias.empty()) {
        indexKey(alias, real, order, true);
        byName_[baseName(alias)].push_back({real, order, 0, true});
    }
}

size_t Vfs::mountByName(const std::string& dir, const std::vector<std::string>& skipExt, std::vector<std::string>* skipped) {
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) return 0;
    const int order = static_cast<int>(mounts_.size());
    mounts_.push_back(dir);
    std::unordered_map<std::string, std::vector<std::string>> keysByName;   // built before the pack's own files go in
    for (const auto& kv : bySuffix_) keysByName[baseName(kv.first)].push_back(kv.first);
    std::vector<std::pair<std::string, std::string>> found;
    fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end;
    for (; !ec && it != end; it.increment(ec)) {
        const fs::directory_entry& de = *it;
        std::error_code ec2;
        if (de.is_directory(ec2)) {
            if (skipDirs().count(lowerCopy(de.path().filename().string()))) it.disable_recursion_pending();
            continue;
        }
        if (!de.is_regular_file(ec2)) continue;
        std::string rel = fs::relative(de.path(), dir, ec2).generic_string();
        if (ec2 || rel.empty() || lowerCopy(rel) == ".zipsrc") continue;
        found.emplace_back(std::move(rel), de.path().string());
    }
    std::sort(found.begin(), found.end());
    size_t taken = 0;
    for (const auto& [rel, real] : found) {
        const std::string low = lowerCopy(rel);
        bool skip = false;
        for (const std::string& ext : skipExt)
            if (skipMatches(low, lowerCopy(ext))) skip = true;
        if (skip) {
            if (skipped) skipped->push_back(rel);
            continue;
        }
        addFile(real, rel, order);
        ++taken;
        const std::string key = normalizeKey(rel);
        const size_t parts = static_cast<size_t>(std::count(key.begin(), key.end(), '/')) + 1;
        // the file's own name, and -- for a picture -- the .dds name it stands for
        std::vector<std::string> names{baseName(key)};
        const std::string alias = ddsAliasOf(key);
        if (!alias.empty()) names.push_back(baseName(alias));
        for (size_t ni = 0; ni < names.size(); ++ni) {
            const auto named = keysByName.find(names[ni]);
            if (named == keysByName.end()) continue;
            for (const std::string& k : named->second) {
                Entry& e = bySuffix_[k];
                if (prefer(e, order, parts, ni > 0)) e = Entry{real, order, parts, ni > 0};
            }
        }
    }
    return taken;
}

size_t Vfs::mountOverrides(const std::vector<Override>& rules) {
    if (rules.empty()) return 0;
    const int order = static_cast<int>(mounts_.size());
    mounts_.push_back("<overrides>");
    // Register the whole batch first. A short rule can then match a longer key introduced earlier
    // in this very batch. Only the last spelling of an identical game path contributes suffixes.
    std::unordered_map<std::string, size_t> last;
    size_t n = 0;
    for (size_t i = 0; i < rules.size(); ++i) {
        const auto key = normalizeKey(rules[i].game);
        if (key.empty() || rules[i].real.empty()) continue;
        last[key] = i;
        ++n;
    }
    for (size_t i = 0; i < rules.size(); ++i) {
        const auto it = last.find(normalizeKey(rules[i].game));
        if (it != last.end() && it->second == i) addFile(rules[i].real, it->first, order);
    }
    std::unordered_map<std::string, std::vector<std::string>> keysByName;
    for (const auto& kv : bySuffix_) keysByName[baseName(kv.first)].push_back(kv.first);
    for (size_t i = 0; i < rules.size(); ++i) {
        const auto it = last.find(normalizeKey(rules[i].game));
        if (it == last.end() || it->second != i) continue;
        const std::string& key = it->first;
        const size_t parts = static_cast<size_t>(std::count(key.begin(), key.end(), '/')) + 1;
        auto apply = [&](const std::string& target, bool alias) {
            for (const auto& k : keysByName.at(baseName(target))) {
                if (k.size() < target.size()) continue;
                const size_t pos = k.size() - target.size();
                if ((pos && k[pos - 1] != '/') || k.compare(pos, target.size(), target) != 0) continue;
                Entry& e = bySuffix_.at(k);
                if (e.mountOrder == order && !e.alias && alias) continue;
                e = Entry{rules[i].real, order, parts, alias};
            }
        };
        apply(key, false);
        const std::string alias = ddsAliasOf(key);
        if (!alias.empty()) apply(alias, true);
    }
    return n;
}

size_t Vfs::mountVault(std::shared_ptr<const vault::Vault> v) {
    if (!v) return 0;
    const int order = static_cast<int>(mounts_.size());
    const int id = vault::registerVault(v);
    mounts_.push_back(vault::virtualPath(id, ""));
    // same rule as a folder: sorted, so the index does not depend on the order the entries were sealed in
    std::vector<std::string> names;
    for (const fx::PafxEntryInfo& e : v->entries()) names.push_back(e.name);
    std::sort(names.begin(), names.end());
    for (const std::string& n : names) addFile(vault::virtualPath(id, n), n, order);
    return names.size();
}

std::vector<std::string> Vfs::logicalPaths(std::string_view path) const {
    std::vector<std::string> r;
    const std::string key = normalizeKey(path);
    const auto it = fullByName_.find(baseName(key));
    if (it == fullByName_.end()) return r;
    for (const std::string& full : it->second) {
        const bool ends = full == key || (full.size() > key.size() && full.compare(full.size() - key.size(), key.size(), key) == 0 && full[full.size() - key.size() - 1] == '/');
        if (ends) r.push_back(full);
    }
    std::sort(r.begin(), r.end());
    return r;
}

bool Vfs::resolve(std::string_view path, std::string* realPath) const {
    auto it = bySuffix_.find(normalizeKey(path));
    if (it == bySuffix_.end()) return false;
    if (realPath) *realPath = it->second.real;
    return true;
}

bool Vfs::read(std::string_view path, std::vector<uint8_t>& out) const {
    std::string real;
    if (!resolve(path, &real)) return false;
    return readFile(real, out);
}

bool Vfs::readText(std::string_view path, std::string& out) const {
    std::vector<uint8_t> buf;
    if (!read(path, buf)) return false;
    out.assign(buf.begin(), buf.end());
    return true;
}

std::vector<std::string> Vfs::listByExt(std::string_view ext) const {
    const std::string e = lowerCopy(ext);
    std::vector<std::string> r;
    for (const std::string& f : files_) {
        if (f.size() >= e.size() && lowerCopy(std::string_view(f).substr(f.size() - e.size())) == e) r.push_back(f);
    }
    std::sort(r.begin(), r.end());
    r.erase(std::unique(r.begin(), r.end()), r.end());
    return r;
}

std::vector<std::string> Vfs::findByName(std::string_view name) const {
    auto it = byName_.find(normalizeKey(name));
    if (it == byName_.end()) return {};
    std::vector<std::string> r;
    for (const auto& e : it->second) r.push_back(e.real);
    std::sort(r.begin(), r.end());
    r.erase(std::unique(r.begin(), r.end()), r.end());
    return r;
}

std::vector<std::string> Vfs::namesByExt(std::string_view ext) const {
    const std::string suffix = lowerCopy(ext);
    std::vector<std::string> names;
    for (const auto& kv : byName_) {
        const auto& name = kv.first;
        if (name.size() >= suffix.size() && name.compare(name.size() - suffix.size(), suffix.size(), suffix) == 0)
            names.push_back(name);
    }
    std::sort(names.begin(), names.end());
    return names;
}

bool Vfs::pick(std::string_view name, std::string* realPath) const {
    const auto it = byName_.find(normalizeKey(name));
    if (it == byName_.end() || it->second.empty()) return false;
    const auto best = std::min_element(it->second.begin(), it->second.end(), [](const Entry& a, const Entry& b) {
        if (a.mountOrder != b.mountOrder) return a.mountOrder > b.mountOrder;
        if (a.alias != b.alias) return !a.alias;
        const bool ca = lowerCopy(a.real).find("characters") != std::string::npos;
        const bool cb = lowerCopy(b.real).find("characters") != std::string::npos;
        if (ca != cb) return ca;
        if (a.real.size() != b.real.size()) return a.real.size() < b.real.size();
        return a.real < b.real;
    });
    if (realPath) *realPath = best->real;
    return true;
}

}  // namespace zengine
