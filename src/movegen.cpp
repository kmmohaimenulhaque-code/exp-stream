#include "movegen.h"

namespace berkelium {
namespace bb = bitboard;

MoveList generate_pseudo(const Position& pos, bool captures_only) {
  MoveList list;
  const Color us = pos.side_to_move();
  const Bitboard own = pos.pieces(us);
  const Bitboard enemy = pos.pieces(~us);
  const Bitboard occ = own | enemy;
  const Bitboard empty = ~occ;

  // --- Pawns ---
  const int up = us == WHITE ? 8 : -8;
  const Bitboard pawns = pos.pieces(us, PAWN);
  const Bitboard promo_rank = us == WHITE ? bb::rank_bb(7) : bb::rank_bb(0);
  const Bitboard start_rank = us == WHITE ? bb::rank_bb(1) : bb::rank_bb(6);

  auto add_pawn_move = [&](Square from, Square to) {
    if (bb::square_bb(to) & promo_rank) {
      for (PieceType pt : {QUEEN, ROOK, BISHOP, KNIGHT})
        list.add(Move::make<PROMOTION>(from, to, pt));
    } else if (!captures_only) {
      list.add(Move(from, to));
    }
  };

  Bitboard single = bb::shift(pawns, up) & empty;
  Bitboard b = single;
  while (b) {
    Square to = bb::pop_lsb(b);
    add_pawn_move(Square(to - up), to);
  }
  if (!captures_only) {
    Bitboard dbl = bb::shift(single & bb::shift(start_rank, up), up) & empty;
    while (dbl) {
      Square to = bb::pop_lsb(dbl);
      list.add(Move(Square(to - 2 * up), to));
    }
  }
  for (int dir : {up - 1, up + 1}) {
    // Mask the file the pawn would wrap around from.
    Bitboard src = pawns & ~(dir == up - 1 ? bb::FILE_A : bb::FILE_H);
    Bitboard caps = bb::shift(src, dir) & enemy;
    while (caps) {
      Square to = bb::pop_lsb(caps);
      Square from = Square(to - dir);
      if (bb::square_bb(to) & promo_rank) {
        for (PieceType pt : {QUEEN, ROOK, BISHOP, KNIGHT})
          list.add(Move::make<PROMOTION>(from, to, pt));
      } else {
        list.add(Move(from, to));
      }
    }
  }
  if (pos.ep_square() != SQ_NONE) {
    Bitboard attackers = bb::pawn_attacks(~us, pos.ep_square()) & pawns;
    while (attackers)
      list.add(Move::make<EN_PASSANT>(bb::pop_lsb(attackers), pos.ep_square()));
  }

  // --- Pieces ---
  const Bitboard targets = captures_only ? enemy : ~own;
  for (PieceType pt : {KNIGHT, BISHOP, ROOK, QUEEN, KING}) {
    Bitboard pieces = pos.pieces(us, pt);
    while (pieces) {
      Square from = bb::pop_lsb(pieces);
      Bitboard att = bb::attacks(pt, from, occ) & targets;
      while (att) list.add(Move(from, bb::pop_lsb(att)));
    }
  }

  // --- Castling (fully legal check here) ---
  if (!captures_only) {
    auto castle = [&](int right, Square king_from, Square king_to,
                      Bitboard must_be_empty, Square pass) {
      if (!(pos.castling_rights() & right)) return;
      if (occ & must_be_empty) return;
      if (pos.is_attacked(king_from, ~us) || pos.is_attacked(pass, ~us) ||
          pos.is_attacked(king_to, ~us))
        return;
      list.add(Move::make<CASTLING>(king_from, king_to));
    };
    if (us == WHITE) {
      castle(WHITE_OO, SQ_E1, SQ_G1,
             bb::square_bb(SQ_F1) | bb::square_bb(SQ_G1), SQ_F1);
      castle(WHITE_OOO, SQ_E1, SQ_C1,
             bb::square_bb(SQ_D1) | bb::square_bb(SQ_C1) | bb::square_bb(SQ_B1),
             SQ_D1);
    } else {
      castle(BLACK_OO, SQ_E8, SQ_G8,
             bb::square_bb(SQ_F8) | bb::square_bb(SQ_G8), SQ_F8);
      castle(BLACK_OOO, SQ_E8, SQ_C8,
             bb::square_bb(SQ_D8) | bb::square_bb(SQ_C8) | bb::square_bb(SQ_B8),
             SQ_D8);
    }
  }
  return list;
}

MoveList generate_legal(Position& pos) {
  MoveList pseudo = generate_pseudo(pos);
  MoveList legal;
  for (Move m : pseudo)
    if (pos.legal_after(m)) legal.add(m);
  return legal;
}

std::uint64_t perft(Position& pos, int depth) {
  if (depth == 0) return 1;
  MoveList list = generate_pseudo(pos);
  std::uint64_t nodes = 0;
  for (Move m : list) {
    pos.do_move(m);
    if (!pos.is_attacked(pos.king_square(~pos.side_to_move()),
                         pos.side_to_move()))
      nodes += depth == 1 ? 1 : perft(pos, depth - 1);
    pos.undo_move(m);
  }
  return nodes;
}

}  // namespace berkelium
