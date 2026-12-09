#pragma once
#include "types.h"
#include <bit>
#include <string>

namespace berkelium::bitboard {

inline constexpr Bitboard square_bb(Square s) { return Bitboard(1) << s; }
inline int popcount(Bitboard b) { return std::popcount(b); }
inline Square lsb(Bitboard b) { return Square(std::countr_zero(b)); }
inline Square pop_lsb(Bitboard& b) {
  Square s = lsb(b);
  b &= b - 1;
  return s;
}
inline Bitboard shift(Bitboard b, int d) {
  return d > 0 ? b << d : b >> (-d);
}

inline constexpr Bitboard FILE_A = 0x0101010101010101ULL;
inline constexpr Bitboard FILE_H = FILE_A << 7;
inline constexpr Bitboard RANK_1 = 0xFFULL;
inline constexpr Bitboard RANK_8 = RANK_1 << 56;
inline constexpr Bitboard file_bb(int f) { return FILE_A << f; }
inline constexpr Bitboard rank_bb(int r) { return RANK_1 << (8 * r); }

void init();  // builds leaper tables + magic tables; call once at startup

Bitboard pawn_attacks(Color c, Square s);
Bitboard knight_attacks(Square s);
Bitboard king_attacks(Square s);
Bitboard bishop_attacks(Square s, Bitboard occ);
Bitboard rook_attacks(Square s, Bitboard occ);
inline Bitboard queen_attacks(Square s, Bitboard occ) {
  return bishop_attacks(s, occ) | rook_attacks(s, occ);
}
Bitboard attacks(PieceType pt, Square s, Bitboard occ);

// Squares strictly between two aligned squares (0 if not aligned), and the
// full line through them. Used for check evasion and pin detection.
Bitboard between(Square a, Square b);
Bitboard line(Square a, Square b);

std::string pretty(Bitboard b);

}  // namespace berkelium::bitboard
