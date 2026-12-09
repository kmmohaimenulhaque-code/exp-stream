#include "zobrist.h"

namespace berkelium::zobrist {

Key piece_square[PIECE_NB][SQUARE_NB];
Key side;
Key castling[CASTLING_NB];
Key en_passant_file[8];

void init() {
  static bool done = false;
  if (done) return;
  done = true;
  std::uint64_t state = 0xC0FFEE5EED123456ULL;
  auto next = [&] {
    std::uint64_t z = (state += 0x9E3779B97F4A7C15ULL);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
  };
  for (int p = 0; p < PIECE_NB; ++p)
    for (int s = 0; s < SQUARE_NB; ++s)
      piece_square[p][s] = (p == NO_PIECE) ? 0 : next();
  side = next();
  castling[NO_CASTLING] = 0;
  for (int i = 1; i < CASTLING_NB; ++i) castling[i] = next();
  for (auto& k : en_passant_file) k = next();
}

}  // namespace berkelium::zobrist
