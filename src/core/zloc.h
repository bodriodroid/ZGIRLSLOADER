// zloc.h - the loader's OWN text (menus, pages, toasts) in the player's language.
//
// The game's text lives in core/localization/<lang>_loc.json and is read by every screen from the game data.  Everything the loader
// adds on top (Replays, Mods, Controls, Training Options, the pause-menu extras ...) is not in those files, so it has its own:
//
//   <gameDir>/mods/LangZLoader/Z_<code>_loc.json        same shape as core's es_loc.json: one flat { "English text": "translation" }
//
// The KEY is the English text exactly as the code writes it (the same convention as core's files: "{1} Art": "{1} Arte").  A line that
// is missing falls back, in this order:
//     Z_<language>_loc.json   ->   the built-in Spanish (language es only)   ->   Z_en_loc.json   ->   the English text
//
// Z_en_loc.json and Z_es_loc.json are written next to a README the first time the folder is created, with EVERY string of the loader
// (an existing file is never overwritten, so a player's edits survive updates; strings added later are found through the fallback).
// Any other Z_<code>_loc.json dropped into the folder is another language: its "ZLoader.LanguageName" line is the name shown in the
// Language option of Settings.  Each one is a plain text file the player can write without the game's source.
//
// Call sites use  zloc::tr("English", "Spanish")  (or ZP("English", "Spanish") inside a table).  tools/zloc_extract.py reads every such pair
// out of src/ into zloc_table.inc, which is what the two template files are made from; a ctest keeps the table in step with the code.
#pragma once
#include <string>
#include <vector>

namespace zengine {
namespace zloc {

struct P {
    const char* en;
    const char* es;
};
#define ZP(en, es) ::zengine::zloc::P { en, es }

// The text in the current language.  The pointer stays valid for the life of the program (a language switch never frees one).
const char* tr(const char* en, const char* es);
inline const char* tr(const P& p) { return tr(p.en, p.es); }
// true when the player's own file for the current language has a line for this English text (the built-in text is not counted).
bool has(const char* en);

// ---- language -------------------------------------------------------------------------------------------------------------------
// "en", "es", "de", "pt-br" ...  (any code a Z_<code>_loc.json exists for; others behave as English).
void setLanguage(const std::string& code);
std::string language();

// ---- the folder -----------------------------------------------------------------------------------------------------------------
constexpr const char* kFolderName = "LangZLoader";
std::string fileNameFor(const std::string& code);          // "Z_es_loc.json"
bool validCode(const std::string& code);                    // [a-z0-9_-], 1..12 characters, lower case
std::string folderIn(const std::string& modsRoot);          // <modsRoot>/LangZLoader

// Creates the folder with Z_en_loc.json, Z_es_loc.json and README.txt (each only when missing).  false = the folder is read-only; the
// loader then runs on its built-in text.
bool ensureFolder(const std::string& folder, std::vector<std::string>* log = nullptr);

// Points the translator at `folder` and reads which languages it holds.  Safe to call again (rescans, drops what was cached).
void attach(const std::string& folder);
const std::string& folder();

struct Language {
    std::string code;
    std::string name;     // "ZLoader.LanguageName" of the file, else the code
    bool bundled = false; // en / es: the two the loader writes itself
};
// Every Z_<code>_loc.json of the folder (and en / es even when the folder is read-only), sorted by code.
std::vector<Language> languages();
// The code whose Language option label is `name` ("" when none).
std::string codeForName(const std::string& name);

// ---- templates / checks ---------------------------------------------------------------------------------------------------------
size_t builtinCount();                                      // strings in the built-in table
// The complete file for "en" (every key maps to itself) or "es" (the built-in Spanish): what ensureFolder() writes.
std::string templateJson(const std::string& code);
// How many strings of the built-in table the file of `code` has no line for (they show English / the built-in Spanish).  -1 = no file.
int missingIn(const std::string& code);
// JSON text of one string: quotes, escapes (kept UTF-8 as is).
std::string jsonString(const std::string& s);

}  // namespace zloc
}  // namespace zengine
