// replay_store.h - the Replays folder: round_%04d.ini (set-up, text) + round_%04d.rnd (inputs, binary), see replay.h.
// std::filesystem only, so it is unit tested with a temporary folder.
#pragma once
#include <string>
#include <vector>

#include "replay.h"

namespace zengine {
namespace replay {

struct Entry {
    int number = 0;
    Header head;
};

constexpr int kKeep = 40;   // how many replays the folder keeps; saving one more drops the oldest

// The numbers that have both files, ascending.
std::vector<int> numbers(const std::string& dir);
// Every replay whose set-up reads, newest first.
std::vector<Entry> list(const std::string& dir);
// Writes the next free number (header.ticks is set from `frames`) and prunes the folder to `keep`; the number, -1 = it could not be written.
int save(const std::string& dir, Header head, const std::vector<Frame>& frames, int keep = kKeep);
bool load(const std::string& dir, int number, Header& head, std::vector<Frame>& frames);
bool remove(const std::string& dir, int number);

}  // namespace replay
}  // namespace zengine
