#include "position.h"
#include "zobrist.h"
#include <cctype>
#include <sstream>
#include <stdexcept>

namespace berkelium {
namespace bb = bitboard;
namespace {

// Rights cleared when a piece moves from, or is captured on, a square.
int castling_mask(Square s) {
  switch (s) {
    case SQ_E1: return ~(WHITE_OO | WHITE_OOO);
    case SQ_H1: return ~WHITE_OO;
    case SQ_A1: return ~WHITE_OOO;
    case SQ_E8: return ~(BLACK_OO | BLACK_OOO);
    case SQ_H8: return ~BLACK_OO;
    case SQ_A8: return ~BLACK_OOO;
    default: return ~0;
  }
}
Piece piece_from_char(char c) {
  switch (c) {
    case 'P': return W_PAWN; case 'N': return W_KNIGHT; case 'B': return W_BISHOP;
    case 'R': return W_ROOK; case 'Q': return W_QUEEN; case 'K': return W_KING;
    case 'p': return B_PAWN; case 'n': return B_KNIGHT; case 'b': return B_BISHOP;
    case 'r': return B_ROOK; case 'q': return B_QUEEN; case 'k': return B_KING;
    default: return NO_PIECE;
  }
}
}  // namespace

void Position::put_piece(Piece p, Square s) {
  board_[s] = p;
  by_type_[type_of(p)] |= bb::square_bb(s);
  by_color_[color_of(p)] |= bb::square_bb(s);
  key_ ^= zobrist::piece_square[p][s];
}
void Position::remove_piece(Square s) {
  Piece p = board_[s];
  board_[s] = NO_PIECE;
  by_type_[type_of(p)] &= ~bb::square_bb(s);
  by_color_[color_of(p)] &= ~bb::square_bb(s);
  key_ ^= zobrist::piece_square[p][s];
}
void Position::move_piece(Square from, Square to) {
  Piece p = board_[from];
  remove_piece(from);
  put_piece(p, to);
}

void Position::set_fen(const std::string& fen) {
  bitboard::init();
  zobrist::init();
  *this = Position();
  history_.reserve(512);
  std::istringstream in(fen);
  std::string board_part, side_part, castling_part, ep_part;
  if (!(in >> board_part >> side_part >> castling_part >> ep_part))
    throw std::invalid_argument("bad FEN: " + fen);
  in >> halfmove_ >> fullmove_;

  int rank = 7, file = 0;
  for (char c : board_part) {
    if (c == '/') { --rank; file = 0; }
    else if (std::isdigit((unsigned char)c)) file += c - '0';
    else {
      Piece p = piece_from_char(c);
      if (p == NO_PIECE || rank < 0 || file > 7)
        throw std::invalid_argument("bad FEN board: " + fen);
      put_piece(p, make_square(file++, rank));
    }
  }
  side_ = side_part == "b" ? BLACK : WHITE;
  if (side_ == BLACK) key_ ^= zobrist::side;
  castling_ = NO_CASTLING;
  for (char c : castling_part) {
    if (c == 'K') castling_ |= WHITE_OO;
    else if (c == 'Q') castling_ |= WHITE_OOO;
    else if (c == 'k') castling_ |= BLACK_OO;
    else if (c == 'q') castling_ |= BLACK_OOO;
  }
  key_ ^= zobrist::castling[castling_];
  ep_ = SQ_NONE;
  if (ep_part.size() == 2 && ep_part[0] >= 'a' && ep_part[0] <= 'h')
    ep_ = make_square(ep_part[0] - 'a', ep_part[1] - '1');
  if (ep_ != SQ_NONE) key_ ^= zobrist::en_passant_file[file_of(ep_)];
}

std::string Position::fen() const {
  std::string out;
  for (int rank = 7; rank >= 0; --rank) {
    int empty = 0;
    for (int file = 0; file < 8; ++file) {
      Piece p = board_[make_square(file, rank)];
      if (p == NO_PIECE) { ++empty; continue; }
      if (empty) { out += char('0' + empty); empty = 0; }
      out += " PNBRQK  pnbrqk"[p];
    }
    if (empty) out += char('0' + empty);
    if (rank) out += '/';
  }
  out += side_ == WHITE ? " w " : " b ";
  std::string c;
  if (castling_ & WHITE_OO) c += 'K';
  if (castling_ & WHITE_OOO) c += 'Q';
  if (castling_ & BLACK_OO) c += 'k';
  if (castling_ & BLACK_OOO) c += 'q';
  out += c.empty() ? "-" : c;
  out += ' ';
  out += ep_ == SQ_NONE ? "-" : square_to_string(ep_);
  out += ' ' + std::to_string(halfmove_) + ' ' + std::to_string(fullmove_);
  return out;
}

Bitboard Position::attackers_to(Square s, Bitboard occ) const {
  return (bb::pawn_attacks(BLACK, s) & pieces(WHITE, PAWN)) |
         (bb::pawn_attacks(WHITE, s) & pieces(BLACK, PAWN)) |
         (bb::knight_attacks(s) & pieces(KNIGHT)) |
         (bb::bishop_attacks(s, occ) & (pieces(BISHOP) | pieces(QUEEN))) |
         (bb::rook_attacks(s, occ) & (pieces(ROOK) | pieces(QUEEN))) |
         (bb::king_attacks(s) & pieces(KING));
}

void Position::do_move(Move m) {
  history_.push_back({NO_PIECE, castling_, ep_, halfmove_, key_});
  StateInfo& st = history_.back();
  const Color us = side_;
  const Square from = m.from(), to = m.to();
  const Piece pc = board_[from];

  if (ep_ != SQ_NONE) key_ ^= zobrist::en_passant_file[file_of(ep_)];
  ep_ = SQ_NONE;
  ++halfmove_;
  if (type_of(pc) == PAWN) halfmove_ = 0;

  if (m.type() == CASTLING) {
    Square rook_from, rook_to;
    if (to == SQ_G1) { rook_from = SQ_H1; rook_to = SQ_F1; }
    else if (to == SQ_C1) { rook_from = SQ_A1; rook_to = SQ_D1; }
    else if (to == SQ_G8) { rook_from = SQ_H8; rook_to = SQ_F8; }
    else { rook_from = SQ_A8; rook_to = SQ_D8; }
    move_piece(from, to);
    move_piece(rook_from, rook_to);
  } else if (m.type() == EN_PASSANT) {
    Square cap_sq = make_square(file_of(to), rank_of(from));
    st.captured = board_[cap_sq];
    remove_piece(cap_sq);
    move_piece(from, to);
    halfmove_ = 0;
  } else {
    if (board_[to] != NO_PIECE) {
      st.captured = board_[to];
      remove_piece(to);
      halfmove_ = 0;
    }
    if (m.type() == PROMOTION) {
      remove_piece(from);
      put_piece(make_piece(us, m.promotion()), to);
    } else {
      move_piece(from, to);
      // Double pawn push sets the en passant square.
      if (type_of(pc) == PAWN && (int(to) - int(from) == 16 || int(from) - int(to) == 16)) {
        ep_ = Square((int(from) + int(to)) / 2);
        key_ ^= zobrist::en_passant_file[file_of(ep_)];
      }
    }
  }

  key_ ^= zobrist::castling[castling_];
  castling_ &= castling_mask(from) & castling_mask(to);
  key_ ^= zobrist::castling[castling_];

  if (us == BLACK) ++fullmove_;
  side_ = ~side_;
  key_ ^= zobrist::side;
}

void Position::undo_move(Move m) {
  StateInfo st = history_.back();
  history_.pop_back();
  side_ = ~side_;
  if (side_ == BLACK) --fullmove_;
  const Square from = m.from(), to = m.to();

  if (m.type() == CASTLING) {
    Square rook_from, rook_to;
    if (to == SQ_G1) { rook_from = SQ_H1; rook_to = SQ_F1; }
    else if (to == SQ_C1) { rook_from = SQ_A1; rook_to = SQ_D1; }
    else if (to == SQ_G8) { rook_from = SQ_H8; rook_to = SQ_F8; }
    else { rook_from = SQ_A8; rook_to = SQ_D8; }
    move_piece(to, from);
    move_piece(rook_to, rook_from);
  } else if (m.type() == EN_PASSANT) {
    move_piece(to, from);
    put_piece(st.captured, make_square(file_of(to), rank_of(from)));
  } else if (m.type() == PROMOTION) {
    remove_piece(to);
    put_piece(make_piece(side_, PAWN), from);
    if (st.captured != NO_PIECE) put_piece(st.captured, to);
  } else {
    move_piece(to, from);
    if (st.captured != NO_PIECE) put_piece(st.captured, to);
  }

  castling_ = st.castling;
  ep_ = st.ep;
  halfmove_ = st.halfmove;
  key_ = st.key;  // exact restore; incremental key is verified in tests
}

}  // namespace berkelium
