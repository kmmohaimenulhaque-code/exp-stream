#include "evaluate.h"
#include "movegen.h"
#include "search.h"
#include <cstdio>
#include <cstdlib>

using namespace berkelium;

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; \
  std::printf("FAIL %s:%d ", __FILE__, __LINE__); std::printf(__VA_ARGS__); \
  std::printf("\n"); } } while (0)

static SearchResult search_fen(Searcher& s, const char* fen, int depth) {
  Position pos;
  pos.set_fen(fen);
  SearchLimits limits;
  limits.depth = depth;
  SearchResult r = s.search(pos, limits, {});
  std::printf("depth %d score %d nodes %llu best %s  %s\n", r.depth, r.score,
              (unsigned long long)r.nodes,
              r.best.is_ok() ? r.best.to_uci().c_str() : "(none)", fen);
  // The PV must be a legal line and start with the best move.
  if (!r.pv.empty()) {
    CHECK(r.pv[0] == r.best, "pv starts with best move");
    Position p;
    p.set_fen(fen);
    for (Move m : r.pv) {
      MoveList legal = generate_legal(p);
      bool found = false;
      for (Move lm : legal) found |= lm == m;
      CHECK(found, "pv move %s legal", m.to_uci().c_str());
      if (!found) break;
      p.do_move(m);
    }
  }
  return r;
}

int main() {
  Searcher searcher;
  searcher.resize_hash(16);

  // --- Evaluation sanity ---
  {
    Position pos;
    pos.set_fen(START_FEN);
    Value start = evaluate(pos);
    std::printf("eval startpos: %d\n", start);
    CHECK(std::abs(start) <= 30, "startpos eval near 0: %d", start);

    pos.set_fen("4k3/8/8/8/8/8/8/3QK3 w - - 0 1");  // up a queen
    Value up_queen = evaluate(pos);
    std::printf("eval up a queen (white to move): %d\n", up_queen);
    CHECK(up_queen > 700, "up a queen is clearly winning: %d", up_queen);

    pos.set_fen("3qk3/8/8/8/8/8/8/4K3 w - - 0 1");  // down a queen
    Value down_queen = evaluate(pos);
    std::printf("eval down a queen (white to move): %d\n", down_queen);
    CHECK(down_queen < -700, "down a queen is clearly losing: %d", down_queen);

    // Symmetry: mirroring colours and side to move keeps the score.
    pos.set_fen("4k3/8/8/3q4/4P3/8/8/4K3 b - - 0 1");
    Value a = evaluate(pos);
    pos.set_fen("4k3/8/8/4p3/3Q4/8/8/4K3 w - - 0 1");
    Value b = evaluate(pos);
    std::printf("eval mirror pair: %d vs %d\n", a, b);
    CHECK(a == b, "eval colour symmetry: %d vs %d", a, b);
  }

  // --- Mate in 1: Ra8# ---
  {
    SearchResult r = search_fen(searcher, "6k1/5ppp/8/8/8/8/8/R5K1 w - - 0 1", 3);
    CHECK(r.best.to_uci() == "a1a8", "mate in 1 move: %s", r.best.to_uci().c_str());
    CHECK(r.score == VALUE_MATE - 1, "mate in 1 score: %d", r.score);
  }

  // --- Mate in 2: Qd8+ Rxd8 Rxd8# (queen/rook battery on the d-file,
  //     rook on a8 defends the back rank; either battery piece can start) ---
  {
    SearchResult r =
        search_fen(searcher, "r5k1/5ppp/8/8/8/3Q4/3R4/6K1 w - - 0 1", 4);
    CHECK(r.best.to_uci() == "d3d8" || r.best.to_uci() == "d2d8",
          "mate in 2 move: %s", r.best.to_uci().c_str());
    CHECK(r.score == VALUE_MATE - 3, "mate in 2 score: %d", r.score);
  }

  // --- Winning capture: pawn takes the hanging queen ---
  {
    SearchResult r =
        search_fen(searcher, "4k3/8/8/3q4/4P3/8/8/4K3 w - - 0 1", 4);
    CHECK(r.best.to_uci() == "e4d5", "win queen move: %s", r.best.to_uci().c_str());
    CHECK(r.score > 0, "win queen score positive: %d", r.score);
  }

  // --- Checkmated / stalemated: no move, correct score ---
  {
    SearchResult r =
        search_fen(searcher, "R6k/6pp/8/8/8/8/8/6K1 b - - 0 1", 3);
    CHECK(!r.best.is_ok(), "mated: bestmove (none)");
    CHECK(r.score == -VALUE_MATE, "mated score: %d", r.score);
  }
  {
    SearchResult r =
        search_fen(searcher, "7k/5Q2/6K1/8/8/8/8/8 b - - 0 1", 3);
    CHECK(!r.best.is_ok(), "stalemated: bestmove (none)");
    CHECK(r.score == VALUE_DRAW, "stalemate score: %d", r.score);
  }

  // --- Insufficient material: drawn score, but still a legal move ---
  {
    SearchResult r = search_fen(searcher, "8/8/4k3/8/8/3NK3/8/8 w - - 0 1", 4);
    CHECK(r.best.is_ok(), "K+N vs K still moves");
    CHECK(r.score == VALUE_DRAW, "K+N vs K drawn: %d", r.score);
  }

  // --- Start position: legal best move, sane score, PV present ---
  {
    SearchResult r = search_fen(searcher, START_FEN, 8);
    CHECK(r.best.is_ok(), "startpos best move exists");
    CHECK(std::abs(r.score) < 150, "startpos score sane: %d", r.score);
    CHECK(r.pv.size() >= 4, "startpos pv length: %zu", r.pv.size());
  }

  // --- Node limit is respected (within one check interval of slack) ---
  {
    Position pos;
    pos.set_fen(START_FEN);
    SearchLimits limits;
    limits.nodes = 5000;
    SearchResult r = searcher.search(pos, limits, {});
    std::printf("node limit 5000: searched %llu nodes, best %s\n",
                (unsigned long long)r.nodes, r.best.to_uci().c_str());
    CHECK(r.best.is_ok(), "node-limited search still moves");
    CHECK(r.nodes <= 5000 + 4096, "node limit respected: %llu",
          (unsigned long long)r.nodes);
  }

  // --- Movetime: returns promptly with a legal move ---
  {
    Position pos;
    pos.set_fen(START_FEN);
    SearchLimits limits;
    limits.movetime_ms = 200;
    SearchResult r = searcher.search(pos, limits, {});
    std::printf("movetime 200ms: took %lldms depth %d best %s\n",
                (long long)r.time_ms, r.depth, r.best.to_uci().c_str());
    CHECK(r.best.is_ok(), "movetime search moves");
    CHECK(r.time_ms <= 400, "movetime respected: %lldms", (long long)r.time_ms);
  }

  std::printf(failures ? "FAILED (%d)\n" : "ALL PASS\n", failures);
  return failures ? 1 : 0;
}
