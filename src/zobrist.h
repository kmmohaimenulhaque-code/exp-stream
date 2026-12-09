#pragma once
#include "types.h"

namespace berkelium::zobrist {

// Deterministic keys (fixed seed): the same position hashes identically in
// every build, which keeps transposition-table tests reproducible.
extern Key piece_square[PIECE_NB][SQUARE_NB];
extern Key side;
extern Key castling[CASTLING_NB];
extern Key en_passant_file[8];

void init();

}  // namespace berkelium::zobrist
