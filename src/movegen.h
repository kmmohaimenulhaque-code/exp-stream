#pragma once
#include "position.h"
#include <cstdint>

namespace berkelium {

struct MoveList {
  Move moves[256];
  int size = 0;
  void add(Move m) { moves[size++] = m; }
  Move* begin() { return moves; }
  Move* end() { return moves + size; }
  const Move* begin() const { return moves; }
  const Move* end() const { return moves + size; }
};

// Pseudo-legal moves for the side to move: everything except leaving the
// own king in check. Castling is emitted only when fully legal (rights,
// empty squares, king not in or passing through check).
// captures_only=true generates captures and promotions (for quiescence).
MoveList generate_pseudo(const Position& pos, bool captures_only = false);

// Fully legal moves.
MoveList generate_legal(Position& pos);

std::uint64_t perft(Position& pos, int depth);

}  // namespace berkelium
