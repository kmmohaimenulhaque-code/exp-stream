#pragma once
#include "movegen.h"
#include "tt.h"
#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <vector>

namespace berkelium {

// Everything a UCI `go` command can carry. Zero / false = not set.
struct SearchLimits {
  int depth = 0;
  std::int64_t nodes = 0;
  int movetime_ms = 0;
  int wtime_ms = 0, btime_ms = 0, winc_ms = 0, binc_ms = 0;
  int movestogo = 0;
  bool infinite = false;
};

struct SearchResult {
  Move best = MOVE_NONE;  // MOVE_NONE only when mated or stalemated
  Value score = 0;        // side-to-move relative, mate = VALUE_MATE - plies
  int depth = 0;          // last completed iteration
  int seldepth = 0;
  std::uint64_t nodes = 0;
  std::int64_t time_ms = 0;
  std::vector<Move> pv;
};

// Called after each completed iterative-deepening iteration (UCI info line).
using InfoCallback = std::function<void(const SearchResult&, int hashfull)>;

// Phase 3 search: iterative deepening, PVS alpha-beta, quiescence,
// transposition table, TT-move / MVV-LVA / killer / history ordering.
// No LMR/NMP/SEE/singular yet (Phase 6, SPRT-gated).
//
// Draws: stalemate, 50-move rule, insufficient material, and repetition.
// Repetition is checked against both the search stack and the game history
// handed in by the caller (keys of every position before the root), so a
// move that repeats an earlier game position scores as a draw inside the
// search, not only at the root.
class Searcher {
 public:
  Searcher() { tt_.resize(64); }

  void resize_hash(std::size_t megabytes) { tt_.resize(megabytes); }
  void clear() { tt_.clear(); clear_history(); }
  void request_stop() { stop_.store(true, std::memory_order_relaxed); }
  // Call on the input thread before spawning the search thread, so a stop
  // that arrives before the worker starts is not lost.
  void prepare_search() {
    stop_.store(false, std::memory_order_relaxed);
    prepared_ = true;
  }
  bool stopped() const { return stop_.load(std::memory_order_relaxed); }

  // game_history: Zobrist keys of the positions before the root, oldest
  // first (empty for a bare FEN). pos is restored to the root on return.
  SearchResult search(Position& pos, const SearchLimits& limits,
                      const std::vector<Key>& game_history,
                      const InfoCallback& on_info = nullptr);

 private:
  void clear_history();
  bool out_of_time();
  bool is_repetition(const Position& pos, int ply) const;
  Value qsearch(Position& pos, Value alpha, Value beta, int ply);
  Value alphabeta(Position& pos, int depth, Value alpha, Value beta, int ply);
  void order_moves(const Position& pos, MoveList& list, int scores[],
                   Move tt_move, int ply) const;

  TranspositionTable tt_;
  std::atomic<bool> stop_{false};
  bool prepared_ = false;

  std::uint64_t nodes_ = 0;
  int seldepth_ = 0;
  std::chrono::steady_clock::time_point start_;
  std::int64_t soft_limit_ms_ = -1;  // stop starting new iterations
  std::int64_t hard_limit_ms_ = -1;  // abort the current iteration
  std::int64_t node_limit_ = 0;
  std::vector<Key> game_history_;
  Key key_stack_[MAX_PLY + 1] = {};
  Move killers_[MAX_PLY][2] = {};
  int history_[COLOR_NB][SQUARE_NB][SQUARE_NB] = {};
  Move pv_table_[MAX_PLY][MAX_PLY] = {};
  int pv_length_[MAX_PLY] = {};
};

}  // namespace berkelium
