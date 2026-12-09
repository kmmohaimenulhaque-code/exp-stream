#pragma once
#include "bitboard.h"
#include <string>
#include <vector>

namespace berkelium {

inline constexpr const char* START_FEN =
    "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";

struct StateInfo {
  Piece captured = NO_PIECE;
  int castling = NO_CASTLING;
  Square ep = SQ_NONE;
  int halfmove = 0;
  Key key = 0;
};

class Position {
 public:
  void set_fen(const std::string& fen);
  std::string fen() const;

  Color side_to_move() const { return side_; }
  Piece piece_on(Square s) const { return board_[s]; }
  Bitboard pieces() const { return by_color_[WHITE] | by_color_[BLACK]; }
  Bitboard pieces(Color c) const { return by_color_[c]; }
  Bitboard pieces(PieceType pt) const { return by_type_[pt]; }
  Bitboard pieces(Color c, PieceType pt) const { return by_color_[c] & by_type_[pt]; }
  Square king_square(Color c) const {
    return bitboard::lsb(pieces(c, KING));
  }
  int castling_rights() const { return castling_; }
  Square ep_square() const { return ep_; }
  int halfmove_clock() const { return halfmove_; }
  Key key() const { return key_; }

  Bitboard attackers_to(Square s, Bitboard occ) const;
  bool is_attacked(Square s, Color by) const {
    return attackers_to(s, pieces()) & pieces(by);
  }
  bool in_check() const { return is_attacked(king_square(side_), ~side_); }

  // Move must be pseudo-legal (from movegen). Legality (own king safety)
  // is the caller's check after do_move, except castling which movegen
  // only emits when fully legal.
  void do_move(Move m);
  void undo_move(Move m);
  bool legal_after(Move m) {  // do, test, undo; true if legal
    do_move(m);
    bool ok = !is_attacked(king_square(~side_), side_);
    undo_move(m);
    return ok;
  }

 private:
  void put_piece(Piece p, Square s);
  void remove_piece(Square s);
  void move_piece(Square from, Square to);

  Piece board_[SQUARE_NB] = {};
  Bitboard by_type_[PIECE_TYPE_NB] = {};
  Bitboard by_color_[COLOR_NB] = {};
  Color side_ = WHITE;
  int castling_ = NO_CASTLING;
  Square ep_ = SQ_NONE;
  int halfmove_ = 0;
  int fullmove_ = 1;
  Key key_ = 0;
  std::vector<StateInfo> history_;
};

}  // namespace berkelium
