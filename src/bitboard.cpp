#include "bitboard.h"
#include <array>
#include <cstring>

namespace berkelium::bitboard {
namespace {

Bitboard PawnAttacks[COLOR_NB][SQUARE_NB];
Bitboard KnightAttacks[SQUARE_NB];
Bitboard KingAttacks[SQUARE_NB];
Bitboard Between[SQUARE_NB][SQUARE_NB];
Bitboard Line[SQUARE_NB][SQUARE_NB];

struct Magic {
  Bitboard mask = 0;
  Bitboard magic = 0;
  Bitboard* attacks = nullptr;
  int shift = 0;
  int index(Bitboard occ) const {
    return int(((occ & mask) * magic) >> shift);
  }
};
Magic BishopMagics[SQUARE_NB];
Magic RookMagics[SQUARE_NB];
Bitboard BishopTable[0x1480];   // 5248 entries, sum of 2^bits over squares
Bitboard RookTable[0x19000];    // 102400 entries

// Deterministic PRNG so magic search (and therefore the tables) is identical
// on every machine and every run.
struct SplitMix64 {
  std::uint64_t state;
  explicit SplitMix64(std::uint64_t seed) : state(seed) {}
  std::uint64_t next() {
    std::uint64_t z = (state += 0x9E3779B97F4A7C15ULL);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
  }
  // Sparse randoms make good magics far more likely.
  std::uint64_t sparse() { return next() & next() & next(); }
};

Bitboard ray_attacks(Square s, Bitboard occ, const int dirs[][2], int n) {
  Bitboard attacks = 0;
  for (int i = 0; i < n; ++i) {
    int f = file_of(s), r = rank_of(s);
    while (true) {
      f += dirs[i][0];
      r += dirs[i][1];
      if (f < 0 || f > 7 || r < 0 || r > 7) break;
      Square to = make_square(f, r);
      attacks |= square_bb(to);
      if (occ & square_bb(to)) break;
    }
  }
  return attacks;
}
constexpr int BISHOP_DIRS[4][2] = {{1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
constexpr int ROOK_DIRS[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};

// Relevant occupancy: ray squares excluding the board edge, where a blocker
// cannot change the attack set.
Bitboard relevant_mask(Square s, const int dirs[][2]) {
  Bitboard mask = 0;
  for (int i = 0; i < 4; ++i) {
    int f = file_of(s), r = rank_of(s);
    while (true) {
      int nf = f + dirs[i][0], nr = r + dirs[i][1];
      if (nf < 0 || nf > 7 || nr < 0 || nr > 7) break;
      f = nf; r = nr;
      // Exclude only the final square of the ray: a blocker there cannot
      // change the attack set, every earlier square can.
      int beyond_f = f + dirs[i][0], beyond_r = r + dirs[i][1];
      if (beyond_f < 0 || beyond_f > 7 || beyond_r < 0 || beyond_r > 7) break;
      mask |= square_bb(make_square(f, r));
    }
  }
  return mask;
}

void init_magics(Magic magics[], Bitboard table[], const int dirs[][2],
                 std::uint64_t seed) {
  SplitMix64 rng(seed);
  int offset = 0;
  Bitboard occs[4096], refs[4096];
  for (int s = 0; s < SQUARE_NB; ++s) {
    Magic& m = magics[s];
    m.mask = relevant_mask(Square(s), dirs);
    int bits = popcount(m.mask);
    m.shift = 64 - bits;
    m.attacks = table + offset;
    offset += 1 << bits;

    // Enumerate every occupancy subset of the mask (carry-rippler trick).
    int n = 0;
    Bitboard subset = 0;
    do {
      occs[n] = subset;
      refs[n] = ray_attacks(Square(s), subset, dirs, 4);
      ++n;
      subset = (subset - m.mask) & m.mask;
    } while (subset);

    // Search for a magic that maps each occupancy to a slot holding the
    // correct attack set. Collisions are fine when attack sets agree.
    while (true) {
      m.magic = rng.sparse();
      if (popcount((m.mask * m.magic) & 0xFF00000000000000ULL) < 6) continue;
      std::memset(m.attacks, 0, sizeof(Bitboard) * (1 << bits));
      bool ok = true;
      for (int i = 0; i < n && ok; ++i) {
        Bitboard& slot = m.attacks[m.index(occs[i])];
        if (slot == 0) slot = refs[i];
        else if (slot != refs[i]) ok = false;
      }
      if (ok) break;
    }
  }
}

Bitboard leaper_attacks(Square s, const int dirs[][2], int n) {
  Bitboard attacks = 0;
  for (int i = 0; i < n; ++i) {
    int f = file_of(s) + dirs[i][0], r = rank_of(s) + dirs[i][1];
    if (f >= 0 && f < 8 && r >= 0 && r < 8) attacks |= square_bb(make_square(f, r));
  }
  return attacks;
}

}  // namespace

void init() {
  static bool done = false;
  if (done) return;
  done = true;

  constexpr int KNIGHT_DIRS[8][2] = {{1,2},{2,1},{2,-1},{1,-2},{-1,-2},{-2,-1},{-2,1},{-1,2}};
  constexpr int KING_DIRS[8][2] = {{1,0},{1,1},{0,1},{-1,1},{-1,0},{-1,-1},{0,-1},{1,-1}};
  for (int s = 0; s < SQUARE_NB; ++s) {
    KnightAttacks[s] = leaper_attacks(Square(s), KNIGHT_DIRS, 8);
    KingAttacks[s] = leaper_attacks(Square(s), KING_DIRS, 8);
    PawnAttacks[WHITE][s] = leaper_attacks(Square(s), (const int[][2]){{-1,1},{1,1}}, 2);
    PawnAttacks[BLACK][s] = leaper_attacks(Square(s), (const int[][2]){{-1,-1},{1,-1}}, 2);
  }

  init_magics(BishopMagics, BishopTable, BISHOP_DIRS, 0xB15B00B5ULL);
  init_magics(RookMagics, RookTable, ROOK_DIRS, 0x80085EEDULL);

  for (int a = 0; a < SQUARE_NB; ++a)
    for (int b = 0; b < SQUARE_NB; ++b) {
      Bitboard att = queen_attacks(Square(a), 0);
      if (!(att & square_bb(Square(b)))) { Between[a][b] = Line[a][b] = 0; continue; }
      // Walk from a to b collecting the squares in between.
      int df = (file_of(Square(b)) > file_of(Square(a))) - (file_of(Square(b)) < file_of(Square(a)));
      int dr = (rank_of(Square(b)) > rank_of(Square(a))) - (rank_of(Square(b)) < rank_of(Square(a)));
      Bitboard between = 0;
      int f = file_of(Square(a)) + df, r = rank_of(Square(a)) + dr;
      while (make_square(f, r) != Square(b)) {
        between |= square_bb(make_square(f, r));
        f += df; r += dr;
      }
      Between[a][b] = between;
      Bitboard line = square_bb(Square(a)) | between | square_bb(Square(b));
      f = file_of(Square(a)) - df; r = rank_of(Square(a)) - dr;
      while (f >= 0 && f < 8 && r >= 0 && r < 8) {
        line |= square_bb(make_square(f, r)); f -= df; r -= dr;
      }
      f = file_of(Square(b)) + df; r = rank_of(Square(b)) + dr;
      while (f >= 0 && f < 8 && r >= 0 && r < 8) {
        line |= square_bb(make_square(f, r)); f += df; r += dr;
      }
      Line[a][b] = line;
    }
}

Bitboard pawn_attacks(Color c, Square s) { return PawnAttacks[c][s]; }
Bitboard knight_attacks(Square s) { return KnightAttacks[s]; }
Bitboard king_attacks(Square s) { return KingAttacks[s]; }
Bitboard bishop_attacks(Square s, Bitboard occ) {
  const Magic& m = BishopMagics[s];
  return m.attacks[m.index(occ)];
}
Bitboard rook_attacks(Square s, Bitboard occ) {
  const Magic& m = RookMagics[s];
  return m.attacks[m.index(occ)];
}
Bitboard attacks(PieceType pt, Square s, Bitboard occ) {
  switch (pt) {
    case KNIGHT: return knight_attacks(s);
    case BISHOP: return bishop_attacks(s, occ);
    case ROOK: return rook_attacks(s, occ);
    case QUEEN: return queen_attacks(s, occ);
    case KING: return king_attacks(s);
    default: return 0;
  }
}
Bitboard between(Square a, Square b) { return Between[a][b]; }
Bitboard line(Square a, Square b) { return Line[a][b]; }

std::string pretty(Bitboard b) {
  std::string out;
  for (int r = 7; r >= 0; --r) {
    out += char('1' + r);
    out += ' ';
    for (int f = 0; f < 8; ++f)
      out += (b & square_bb(make_square(f, r))) ? " X" : " .";
    out += '\n';
  }
  out += "   a b c d e f g h\n";
  return out;
}

}  // namespace berkelium::bitboard
