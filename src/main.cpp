#include "bitboard.h"
#include "movegen.h"
#include "uci.h"
#include "zobrist.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

using namespace berkelium;

// Usage:
//   berkelium              UCI loop on stdin/stdout
//   berkelium bench [depth]
//   berkelium perft <depth> [fen]
int main(int argc, char** argv) {
  bitboard::init();
  zobrist::init();

  if (argc > 1 && std::strcmp(argv[1], "bench") == 0) {
    run_bench(argc > 2 ? std::atoi(argv[2]) : 9);
    return 0;
  }
  if (argc > 1 && std::strcmp(argv[1], "perft") == 0) {
    int depth = argc > 2 ? std::atoi(argv[2]) : 5;
    std::string fen = START_FEN;
    if (argc > 3) {
      fen.clear();
      for (int i = 3; i < argc; ++i) {
        if (!fen.empty()) fen += ' ';
        fen += argv[i];
      }
    }
    Position pos;
    pos.set_fen(fen);
    auto t0 = std::chrono::steady_clock::now();
    std::uint64_t nodes = perft(pos, depth);
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                  std::chrono::steady_clock::now() - t0)
                  .count();
    std::printf("perft depth %d nodes %llu time %lld nps %llu\n", depth,
                (unsigned long long)nodes, (long long)ms,
                (unsigned long long)(ms > 0 ? nodes * 1000 / ms : nodes));
    return 0;
  }
  if (argc > 1) {
    std::fprintf(stderr, "usage: %s [bench [depth] | perft <depth> [fen]]\n",
                 argv[0]);
    return 2;
  }
  return uci_loop();
}
