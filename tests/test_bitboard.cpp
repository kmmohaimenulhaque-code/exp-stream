#include "bitboard.h"
#include "zobrist.h"
#include <cstdio>
#include <set>

using namespace berkelium;
namespace bb = berkelium::bitboard;

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; \
  std::printf("FAIL %s:%d ", __FILE__, __LINE__); std::printf(__VA_ARGS__); \
  std::printf("\n"); } } while (0)

// Independent slow ray walker: the reference the magic tables must match.
static Bitboard slow_slider(Square s, Bitboard occ, const int dirs[][2]) {
  Bitboard att = 0;
  for (int i = 0; i < 4; ++i) {
    int f = file_of(s), r = rank_of(s);
    while (true) {
      f += dirs[i][0]; r += dirs[i][1];
      if (f < 0 || f > 7 || r < 0 || r > 7) break;
      att |= bb::square_bb(make_square(f, r));
      if (occ & bb::square_bb(make_square(f, r))) break;
    }
  }
  return att;
}

int main() {
  bb::init();
  zobrist::init();

  // Leapers, spot checks with known counts.
  CHECK(bb::popcount(bb::knight_attacks(SQ_B1)) == 3, "Nb1 attacks");
  CHECK(bb::popcount(bb::knight_attacks(SQ_D4)) == 8, "Nd4 attacks");
  CHECK(bb::popcount(bb::king_attacks(SQ_E1)) == 5, "Ke1 attacks");
  CHECK(bb::popcount(bb::king_attacks(SQ_A1)) == 3, "Ka1 attacks");
  CHECK(bb::pawn_attacks(WHITE, SQ_E4) ==
        (bb::square_bb(SQ_D5) | bb::square_bb(SQ_F5)), "white pawn e4");
  CHECK(bb::pawn_attacks(BLACK, SQ_E5) ==
        (bb::square_bb(SQ_D4) | bb::square_bb(SQ_F4)), "black pawn e5");
  CHECK(bb::pawn_attacks(WHITE, SQ_A2) == bb::square_bb(SQ_B3), "white pawn a2");

  // Magic sliders vs slow reference: every square, empty/full/random occ.
  constexpr int BDIRS[4][2] = {{1,1},{1,-1},{-1,1},{-1,-1}};
  constexpr int RDIRS[4][2] = {{1,0},{-1,0},{0,1},{0,-1}};
  std::uint64_t rng = 0x123456789ABCDEFULL;
  auto next = [&] { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return rng; };
  long long checked = 0;
  for (int s = 0; s < 64; ++s) {
    for (int trial = 0; trial < 2002; ++trial) {
      Bitboard occ = trial == 0 ? 0 : trial == 1 ? ~Bitboard(0) : next() & next();
      occ &= ~bb::square_bb(Square(s));
      CHECK(bb::bishop_attacks(Square(s), occ) == slow_slider(Square(s), occ, BDIRS),
            "bishop %s occ %llx", square_to_string(Square(s)).c_str(),
            (unsigned long long)occ);
      CHECK(bb::rook_attacks(Square(s), occ) == slow_slider(Square(s), occ, RDIRS),
            "rook %s occ %llx", square_to_string(Square(s)).c_str(),
            (unsigned long long)occ);
      checked += 2;
      if (failures > 5) return 1;
    }
  }
  std::printf("magic slider checks: %lld\n", checked);

  // Between / line.
  CHECK(bb::between(SQ_A1, SQ_H8) ==
        (bb::square_bb(SQ_B2) | bb::square_bb(SQ_C3) | bb::square_bb(SQ_D4) |
         bb::square_bb(SQ_E5) | bb::square_bb(SQ_F6) | bb::square_bb(SQ_G7)),
        "between a1 h8");
  CHECK(bb::between(SQ_E2, SQ_E4) == bb::square_bb(SQ_E3), "between e2 e4");
  CHECK(bb::between(SQ_A1, SQ_B3) == 0, "between unaligned");
  CHECK(bb::popcount(bb::line(SQ_C3, SQ_F6)) == 8, "line c3 f6 is full diagonal");

  // Move encoding round trip.
  Move m = Move::make<PROMOTION>(SQ_E7, SQ_E8, QUEEN);
  CHECK(m.from() == SQ_E7 && m.to() == SQ_E8 && m.type() == PROMOTION &&
        m.promotion() == QUEEN && m.to_uci() == "e7e8q", "promotion move");
  CHECK(Move(SQ_E2, SQ_E4).to_uci() == "e2e4", "normal move uci");

  // Zobrist keys: all nonzero (except the defined zeros) and distinct.
  std::set<Key> keys;
  for (int p = 1; p < PIECE_NB; ++p) {
    if (p == 7 || p == 8) continue;  // unused piece codes
    for (int s = 0; s < 64; ++s) keys.insert(zobrist::piece_square[p][s]);
  }
  CHECK(keys.size() == 12u * 64u, "zobrist piece keys distinct: %zu", keys.size());
  CHECK(!keys.count(0), "zobrist keys nonzero");

  std::printf(failures ? "FAILED (%d)\n" : "ALL PASS\n", failures);
  return failures ? 1 : 0;
}
