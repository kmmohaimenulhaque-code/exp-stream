#include "movegen.h"
#include <chrono>
#include <cstdio>
#include <cstring>

using namespace berkelium;

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; \
  std::printf("FAIL "); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

struct PerftCase { const char* fen; int depth; std::uint64_t expected; };

// Standard perft suite (Chess Programming Wiki). Full depths run with
// --full; default depths keep ctest fast.
static const PerftCase QUICK[] = {
  {START_FEN, 5, 4865609ULL},
  {"r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", 4, 4085603ULL},
  {"8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", 6, 11030083ULL},
  {"r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1", 5, 15833292ULL},
  {"rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8", 4, 2103487ULL},
  {"r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10", 4, 3894594ULL},
};
static const PerftCase FULL[] = {
  {START_FEN, 6, 119060324ULL},
  {"r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", 5, 193690690ULL},
  {"8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", 7, 178633661ULL},
  {"r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1", 5, 15833292ULL},
  {"rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8", 5, 89941194ULL},
  {"r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10", 5, 164075551ULL},
};

static void run_suite(const PerftCase* cases, int n, const char* name) {
  std::uint64_t total = 0;
  auto t0 = std::chrono::steady_clock::now();
  for (int i = 0; i < n; ++i) {
    Position pos;
    pos.set_fen(cases[i].fen);
    auto s = std::chrono::steady_clock::now();
    std::uint64_t got = perft(pos, cases[i].depth);
    double secs = std::chrono::duration<double>(
        std::chrono::steady_clock::now() - s).count();
    total += got;
    std::printf("perft %d depth %d: %llu (expected %llu) %.2fs %.1f Mnps %s\n",
                i + 1, cases[i].depth, (unsigned long long)got,
                (unsigned long long)cases[i].expected, secs,
                secs > 0 ? got / secs / 1e6 : 0,
                got == cases[i].expected ? "OK" : "MISMATCH");
    CHECK(got == cases[i].expected, "perft case %d", i + 1);
    CHECK(pos.fen() == cases[i].fen, "fen restored after perft %d: %s",
          i + 1, pos.fen().c_str());
  }
  double secs = std::chrono::duration<double>(
      std::chrono::steady_clock::now() - t0).count();
  std::printf("%s suite: %llu nodes in %.2fs (%.1f Mnps)\n", name,
              (unsigned long long)total, secs, total / secs / 1e6);
}

int main(int argc, char** argv) {
  bool full = argc > 1 && std::strcmp(argv[1], "--full") == 0;

  // FEN round trip + incremental key equals from-scratch key, and undo
  // restores everything, over random legal games.
  std::uint64_t rng = 0xABCDEF1234567ULL;
  auto next = [&] { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return rng; };
  for (int game = 0; game < 200; ++game) {
    Position pos;
    pos.set_fen(START_FEN);
    Move played[300];
    int ply = 0;
    for (; ply < 300; ++ply) {
      MoveList legal = generate_legal(pos);
      if (legal.size == 0) break;
      Move m = legal.moves[next() % legal.size];
      played[ply] = m;
      pos.do_move(m);
      Position fresh;
      fresh.set_fen(pos.fen());
      CHECK(fresh.key() == pos.key(), "incremental key game %d ply %d fen %s",
            game, ply, pos.fen().c_str());
      if (failures > 5) return 1;
    }
    for (int i = ply - 1; i >= 0; --i) pos.undo_move(played[i]);
    CHECK(pos.fen() == START_FEN, "undo all game %d: %s", game, pos.fen().c_str());
  }
  std::printf("random game key/undo checks: OK\n");

  if (full) run_suite(FULL, 6, "FULL");
  else run_suite(QUICK, 6, "QUICK");

  std::printf(failures ? "FAILED (%d)\n" : "ALL PASS\n", failures);
  return failures ? 1 : 0;
}
