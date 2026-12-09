#pragma once
#include <cstdint>
#include <string>

// Squares are LERF: A1=0, B1=1, ..., H1=7, A2=8, ..., H8=63.
// White pawns therefore move +8, black pawns -8.
namespace berkelium {

using Bitboard = std::uint64_t;
using Key = std::uint64_t;  // Zobrist hash
using Value = int;          // centipawns, side-to-move relative in search

enum Color : int { WHITE = 0, BLACK = 1, COLOR_NB = 2 };
constexpr Color operator~(Color c) { return Color(c ^ 1); }

enum PieceType : int {
  NO_PIECE_TYPE = 0, PAWN = 1, KNIGHT = 2, BISHOP = 3,
  ROOK = 4, QUEEN = 5, KING = 6, PIECE_TYPE_NB = 7
};

// Piece = (color << 3) | pieceType, so type = p & 7, color = p >> 3.
enum Piece : int {
  NO_PIECE = 0,
  W_PAWN = 1, W_KNIGHT = 2, W_BISHOP = 3, W_ROOK = 4, W_QUEEN = 5, W_KING = 6,
  B_PAWN = 9, B_KNIGHT = 10, B_BISHOP = 11, B_ROOK = 12, B_QUEEN = 13, B_KING = 14,
  PIECE_NB = 15
};
constexpr Piece make_piece(Color c, PieceType pt) { return Piece((c << 3) | pt); }
constexpr PieceType type_of(Piece p) { return PieceType(p & 7); }
constexpr Color color_of(Piece p) { return Color(p >> 3); }

enum Square : int {
  SQ_A1, SQ_B1, SQ_C1, SQ_D1, SQ_E1, SQ_F1, SQ_G1, SQ_H1,
  SQ_A2, SQ_B2, SQ_C2, SQ_D2, SQ_E2, SQ_F2, SQ_G2, SQ_H2,
  SQ_A3, SQ_B3, SQ_C3, SQ_D3, SQ_E3, SQ_F3, SQ_G3, SQ_H3,
  SQ_A4, SQ_B4, SQ_C4, SQ_D4, SQ_E4, SQ_F4, SQ_G4, SQ_H4,
  SQ_A5, SQ_B5, SQ_C5, SQ_D5, SQ_E5, SQ_F5, SQ_G5, SQ_H5,
  SQ_A6, SQ_B6, SQ_C6, SQ_D6, SQ_E6, SQ_F6, SQ_G6, SQ_H6,
  SQ_A7, SQ_B7, SQ_C7, SQ_D7, SQ_E7, SQ_F7, SQ_G7, SQ_H7,
  SQ_A8, SQ_B8, SQ_C8, SQ_D8, SQ_E8, SQ_F8, SQ_G8, SQ_H8,
  SQ_NONE = 64, SQUARE_NB = 64
};
constexpr Square make_square(int file, int rank) { return Square(rank * 8 + file); }
constexpr int file_of(Square s) { return s & 7; }
constexpr int rank_of(Square s) { return s >> 3; }
constexpr Square relative_square(Color c, Square s) {
  return c == WHITE ? s : Square(s ^ 56);  // vertical flip for Black
}
inline std::string square_to_string(Square s) {
  return {char('a' + file_of(s)), char('1' + rank_of(s))};
}

// Castling rights bitmask, also the index into the Zobrist castling table.
enum CastlingRights : int {
  NO_CASTLING = 0, WHITE_OO = 1, WHITE_OOO = 2, BLACK_OO = 4, BLACK_OOO = 8,
  ANY_CASTLING = 15, CASTLING_NB = 16
};

// Move encoding in 16 bits:
//   bits  0-5  from square
//   bits  6-11 to square
//   bits 12-13 promotion piece offset (KNIGHT=0 .. QUEEN=3)
//   bits 14-15 move type: 0 normal, 1 promotion, 2 en passant, 3 castling
enum MoveType : int { NORMAL = 0, PROMOTION = 1, EN_PASSANT = 2, CASTLING = 3 };

struct Move {
  std::uint16_t data = 0;
  constexpr Move() = default;
  constexpr Move(Square from, Square to) : data(std::uint16_t(from | (to << 6))) {}
  template <MoveType T>
  static constexpr Move make(Square from, Square to, PieceType promo = KNIGHT) {
    return Move(std::uint16_t(from | (to << 6) | ((promo - KNIGHT) << 12) | (T << 14)));
  }
  explicit constexpr Move(std::uint16_t d) : data(d) {}
  constexpr Square from() const { return Square(data & 63); }
  constexpr Square to() const { return Square((data >> 6) & 63); }
  constexpr MoveType type() const { return MoveType(data >> 14); }
  constexpr PieceType promotion() const { return PieceType(((data >> 12) & 3) + KNIGHT); }
  constexpr bool is_ok() const { return data != 0; }
  constexpr bool operator==(Move m) const { return data == m.data; }
  std::string to_uci() const {
    std::string s = square_to_string(from()) + square_to_string(to());
    if (type() == PROMOTION) s += "nbrq"[promotion() - KNIGHT];
    return s;
  }
};
constexpr Move MOVE_NONE{};

constexpr Value VALUE_INFINITE = 32000;
constexpr Value VALUE_MATE = 31000;
constexpr Value VALUE_DRAW = 0;
constexpr int MAX_PLY = 256;

}  // namespace berkelium
