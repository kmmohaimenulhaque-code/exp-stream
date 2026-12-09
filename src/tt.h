#pragma once
#include "types.h"
#include <cstddef>
#include <vector>

namespace berkelium {

enum TTFlag : std::uint8_t { TT_NONE = 0, TT_EXACT = 1, TT_LOWER = 2, TT_UPPER = 3 };

struct TTEntry {
  Key key = 0;
  Value value = 0;
  Move move = MOVE_NONE;
  std::int16_t depth = -1;
  TTFlag flag = TT_NONE;
  std::uint8_t age = 0;
};

// Single-entry-per-slot transposition table, sized by the UCI Hash option.
// Replacement is depth-preferred, with entries from older searches (age)
// always replaceable. Mate scores are stored ply-independent.
class TranspositionTable {
 public:
  void resize(std::size_t megabytes);
  void clear();
  void new_search() { age_ = std::uint8_t(age_ + 1); }

  // Returns nullptr on a miss. On a hit the value is already adjusted to
  // the current ply (mate distance).
  const TTEntry* probe(Key key, int ply, Value& value) const;
  void store(Key key, int depth, Value value, TTFlag flag, Move move, int ply);

  int hashfull() const;  // per mille, sampled
  std::size_t size() const { return entries_.size(); }

 private:
  std::vector<TTEntry> entries_;
  std::size_t mask_ = 0;
  std::uint8_t age_ = 0;
};

inline constexpr Value VALUE_MATE_IN_MAX_PLY = VALUE_MATE - MAX_PLY;
inline bool is_mate_score(Value v) {
  return v >= VALUE_MATE_IN_MAX_PLY || v <= -VALUE_MATE_IN_MAX_PLY;
}
// Plies to mate for a mate score (positive: side to move mates).
inline int mate_distance(Value v) {
  return v > 0 ? VALUE_MATE - v : -(VALUE_MATE + v);
}

}  // namespace berkelium
