#include "tt.h"
#include <algorithm>

namespace berkelium {

void TranspositionTable::resize(std::size_t megabytes) {
  std::size_t count = megabytes * 1024 * 1024 / sizeof(TTEntry);
  std::size_t pow2 = 1;
  while (pow2 * 2 <= count) pow2 *= 2;  // mask indexing needs a power of 2
  entries_.assign(pow2, TTEntry{});
  mask_ = pow2 - 1;
  age_ = 0;
}

void TranspositionTable::clear() {
  std::fill(entries_.begin(), entries_.end(), TTEntry{});
  age_ = 0;
}

const TTEntry* TranspositionTable::probe(Key key, int ply, Value& value) const {
  if (entries_.empty()) return nullptr;
  const TTEntry& e = entries_[key & mask_];
  if (e.flag == TT_NONE || e.key != key) return nullptr;
  value = e.value;
  if (is_mate_score(value))
    value += value > 0 ? -ply : ply;  // stored ply-independent, restore
  return &e;
}

void TranspositionTable::store(Key key, int depth, Value value, TTFlag flag,
                               Move move, int ply) {
  if (entries_.empty()) return;
  TTEntry& e = entries_[key & mask_];
  // Keep a deeper entry from this search unless it is for this position.
  if (e.flag != TT_NONE && e.key != key && e.age == age_ && e.depth > depth)
    return;
  if (is_mate_score(value)) value += value > 0 ? ply : -ply;
  const bool same_key = e.key == key;
  e.key = key;
  e.value = value;
  e.depth = std::int16_t(depth);
  e.flag = flag;
  e.age = age_;
  if (move.is_ok() || !same_key) e.move = move;  // keep old move on a re-store
}

int TranspositionTable::hashfull() const {
  if (entries_.empty()) return 0;
  int used = 0;
  std::size_t sample = std::min<std::size_t>(entries_.size(), 1000);
  for (std::size_t i = 0; i < sample; ++i)
    if (entries_[i].flag != TT_NONE && entries_[i].age == age_) ++used;
  return int(used * 1000 / sample);
}

}  // namespace berkelium
