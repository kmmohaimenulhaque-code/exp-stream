#include "search.h"
#include "evaluate.h"
#include "movegen.h"
#include <algorithm>
#include <cstring>

namespace berkelium {
namespace {
constexpr int MAX_DEPTH = 100;
constexpr int SCORE_TT_MOVE = 10'000'000;
constexpr int SCORE_CAPTURE = 1'000'000;
constexpr int SCORE_PROMOTION = 900'000;
constexpr int SCORE_KILLER_1 = 800'000;
constexpr int SCORE_KILLER_2 = 790'000;

bool is_capture(const Position& pos, Move m) {
  return pos.piece_on(m.to()) != NO_PIECE || m.type() == EN_PASSANT;
}
}  // namespace

void Searcher::clear_history() {
  std::memset(killers_, 0, sizeof(killers_));
  std::memset(history_, 0, sizeof(history_));
}

bool Searcher::out_of_time() {
  if (stop_.load(std::memory_order_relaxed)) return true;
  if (node_limit_ > 0 && std::int64_t(nodes_) >= node_limit_) return true;
  if (hard_limit_ms_ >= 0) {
    auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                       std::chrono::steady_clock::now() - start_)
                       .count();
    if (elapsed >= hard_limit_ms_) return true;
  }
  return false;
}

bool Searcher::is_repetition(const Position& pos, int ply) const {
  const int halfmove = pos.halfmove_clock();
  if (halfmove < 4) return false;  // a repetition needs at least 4 plies
  const Key key = pos.key();
  for (int i = ply - 2; i >= 0 && ply - i <= halfmove; i -= 2)
    if (key_stack_[i] == key) return true;
  // Positions from before the root (the actual game). The key includes the
  // side to move, so any match is a genuine repetition of this position.
  const int before_root = halfmove - ply;
  if (before_root > 0) {
    std::size_t n = std::min<std::size_t>(game_history_.size(), before_root);
    for (std::size_t i = 0; i < n; ++i)
      if (game_history_[game_history_.size() - 1 - i] == key) return true;
  }
  return false;
}

void Searcher::order_moves(const Position& pos, MoveList& list, int scores[],
                           Move tt_move, int ply) const {
  for (int i = 0; i < list.size; ++i) {
    Move m = list.moves[i];
    int score;
    if (m == tt_move) {
      score = SCORE_TT_MOVE;
    } else if (is_capture(pos, m)) {
      PieceType victim = m.type() == EN_PASSANT
                             ? PAWN
                             : type_of(pos.piece_on(m.to()));
      PieceType attacker = type_of(pos.piece_on(m.from()));
      score = SCORE_CAPTURE + PIECE_VALUE[victim] * 32 - PIECE_VALUE[attacker] / 32;
      if (m.type() == PROMOTION) score += PIECE_VALUE[m.promotion()];
    } else if (m.type() == PROMOTION) {
      score = SCORE_PROMOTION + PIECE_VALUE[m.promotion()];
    } else if (ply < MAX_PLY && m == killers_[ply][0]) {
      score = SCORE_KILLER_1;
    } else if (ply < MAX_PLY && m == killers_[ply][1]) {
      score = SCORE_KILLER_2;
    } else {
      score = history_[pos.side_to_move()][m.from()][m.to()];
    }
    scores[i] = score;
  }
}

// Pick the highest-scored remaining move (selection sort, one step).
static void pick_next(MoveList& list, int scores[], int i) {
  int best = i;
  for (int j = i + 1; j < list.size; ++j)
    if (scores[j] > scores[best]) best = j;
  std::swap(list.moves[i], list.moves[best]);
  std::swap(scores[i], scores[best]);
}

Value Searcher::qsearch(Position& pos, Value alpha, Value beta, int ply) {
  if (ply < MAX_PLY) pv_length_[ply] = 0;
  ++nodes_;
  if ((nodes_ & 2047) == 0 && out_of_time()) {
    stop_.store(true, std::memory_order_relaxed);
    return 0;
  }
  if (ply > seldepth_) seldepth_ = ply;
  if (ply >= MAX_PLY - 1) return evaluate(pos);
  if (insufficient_material(pos)) return VALUE_DRAW;
  if (pos.halfmove_clock() >= 100 && !pos.in_check()) return VALUE_DRAW;

  const bool in_check = pos.in_check();
  Value best = -VALUE_INFINITE;
  if (!in_check) {
    best = evaluate(pos);  // stand pat
    if (best >= beta) return best;
    if (best > alpha) alpha = best;
  }

  MoveList list = generate_pseudo(pos, !in_check);
  int scores[256];
  order_moves(pos, list, scores, MOVE_NONE, ply);

  int legal = 0;
  for (int i = 0; i < list.size; ++i) {
    pick_next(list, scores, i);
    Move m = list.moves[i];
    pos.do_move(m);
    if (pos.is_attacked(pos.king_square(~pos.side_to_move()),
                        pos.side_to_move())) {
      pos.undo_move(m);
      continue;
    }
    ++legal;
    Value score = -qsearch(pos, -beta, -alpha, ply + 1);
    pos.undo_move(m);
    if (stopped()) return 0;
    if (score > best) {
      best = score;
      if (score > alpha) {
        alpha = score;
        if (alpha >= beta) break;
      }
    }
  }
  if (in_check && legal == 0) return -VALUE_MATE + ply;  // checkmated
  return best;
}

Value Searcher::alphabeta(Position& pos, int depth, Value alpha, Value beta,
                          int ply) {
  if (ply < MAX_PLY) pv_length_[ply] = 0;
  if (ply > 0) {
    if (insufficient_material(pos)) return VALUE_DRAW;
    if (pos.halfmove_clock() >= 100 && !pos.in_check()) return VALUE_DRAW;
    if (is_repetition(pos, ply)) return VALUE_DRAW;
  }
  if (depth <= 0) return qsearch(pos, alpha, beta, ply);
  if (ply >= MAX_PLY - 1) return evaluate(pos);

  ++nodes_;
  if ((nodes_ & 2047) == 0 && out_of_time()) {
    stop_.store(true, std::memory_order_relaxed);
    return 0;
  }
  if (ply > seldepth_) seldepth_ = ply;
  key_stack_[ply] = pos.key();

  const Value alpha_orig = alpha;
  Move tt_move = MOVE_NONE;
  Value tt_value = 0;
  if (const TTEntry* e = tt_.probe(pos.key(), ply, tt_value)) {
    tt_move = e->move;
    // Cut off only in null-window nodes; PV nodes search fully so the
    // principal variation stays real.
    if (ply > 0 && beta - alpha == 1 && e->depth >= depth &&
        (e->flag == TT_EXACT ||
         (e->flag == TT_LOWER && tt_value >= beta) ||
         (e->flag == TT_UPPER && tt_value <= alpha)))
      return tt_value;
  }

  MoveList list = generate_pseudo(pos);
  int scores[256];
  order_moves(pos, list, scores, tt_move, ply);

  Value best = -VALUE_INFINITE;
  Move best_move = MOVE_NONE;
  int legal = 0;
  for (int i = 0; i < list.size; ++i) {
    pick_next(list, scores, i);
    Move m = list.moves[i];
    const bool quiet = !is_capture(pos, m) && m.type() != PROMOTION;
    pos.do_move(m);
    if (pos.is_attacked(pos.king_square(~pos.side_to_move()),
                        pos.side_to_move())) {
      pos.undo_move(m);
      continue;
    }
    ++legal;
    Value score;
    if (legal == 1) {
      score = -alphabeta(pos, depth - 1, -beta, -alpha, ply + 1);
    } else {
      // PVS: prove the move is no better than alpha with a null window,
      // re-search with the full window only if it might be.
      score = -alphabeta(pos, depth - 1, -alpha - 1, -alpha, ply + 1);
      if (!stopped() && score > alpha && score < beta)
        score = -alphabeta(pos, depth - 1, -beta, -alpha, ply + 1);
    }
    pos.undo_move(m);
    if (stopped()) return 0;

    if (score > best) {
      best = score;
      best_move = m;
      if (score > alpha) {
        alpha = score;
        // Record the principal variation.
        pv_table_[ply][0] = m;
        int child = ply + 1 < MAX_PLY ? pv_length_[ply + 1] : 0;
        for (int j = 0; j < child; ++j)
          pv_table_[ply][j + 1] = pv_table_[ply + 1][j];
        pv_length_[ply] = child + 1;
        if (alpha >= beta) {
          if (quiet) {
            if (killers_[ply][0] != m) {
              killers_[ply][1] = killers_[ply][0];
              killers_[ply][0] = m;
            }
            int& h = history_[pos.side_to_move()][m.from()][m.to()];
            int bonus = depth * depth;
            h += bonus - h * bonus / 16384;  // gravity, stays bounded
          }
          break;
        }
      }
    }
  }

  if (legal == 0)
    return pos.in_check() ? -VALUE_MATE + ply : VALUE_DRAW;  // mate/stalemate

  TTFlag flag = best <= alpha_orig ? TT_UPPER
                : best >= beta     ? TT_LOWER
                                   : TT_EXACT;
  tt_.store(pos.key(), depth, best, flag, best_move, ply);
  return best;
}

SearchResult Searcher::search(Position& pos, const SearchLimits& limits,
                              const std::vector<Key>& game_history,
                              const InfoCallback& on_info) {
  if (prepared_) prepared_ = false;  // stop flag already cleared by caller
  else stop_.store(false, std::memory_order_relaxed);
  nodes_ = 0;
  seldepth_ = 0;
  game_history_ = game_history;
  tt_.new_search();
  start_ = std::chrono::steady_clock::now();
  node_limit_ = limits.nodes;

  // Time management: soft limit decides whether to start another iteration,
  // hard limit aborts one in progress. Both keep a safety margin so the
  // engine never flags.
  soft_limit_ms_ = hard_limit_ms_ = -1;
  if (!limits.infinite) {
    if (limits.movetime_ms > 0) {
      soft_limit_ms_ = hard_limit_ms_ = std::max(1, limits.movetime_ms - 5);
    } else {
      std::int64_t remaining = pos.side_to_move() == WHITE ? limits.wtime_ms
                                                           : limits.btime_ms;
      std::int64_t increment = pos.side_to_move() == WHITE ? limits.winc_ms
                                                           : limits.binc_ms;
      if (remaining > 0) {
        remaining = std::max<std::int64_t>(1, remaining - 20);  // overhead
        int mtg = limits.movestogo > 0 ? limits.movestogo : 30;
        std::int64_t soft = remaining / mtg + increment * 3 / 4;
        soft = std::clamp<std::int64_t>(soft, 1, remaining * 4 / 5);
        soft_limit_ms_ = soft;
        hard_limit_ms_ = std::clamp<std::int64_t>(soft * 3, soft,
                                                  remaining * 4 / 5);
      }
    }
  }
  const int max_depth = limits.depth > 0 ? std::min(limits.depth, MAX_DEPTH)
                                         : MAX_DEPTH;

  SearchResult result;
  MoveList legal = generate_legal(pos);
  if (legal.size == 0) {  // checkmated or stalemated: no move to give
    result.score = pos.in_check() ? -VALUE_MATE : VALUE_DRAW;
    return result;
  }
  result.best = legal.moves[0];  // fallback: always a legal move

  for (int depth = 1; depth <= max_depth; ++depth) {
    seldepth_ = 0;
    Value score = alphabeta(pos, depth, -VALUE_INFINITE, VALUE_INFINITE, 0);
    auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                       std::chrono::steady_clock::now() - start_)
                       .count();
    if (stopped() && depth > 1) break;  // discard the partial iteration
    if (pv_length_[0] > 0) {
      result.best = pv_table_[0][0];
      result.pv.assign(pv_table_[0], pv_table_[0] + pv_length_[0]);
    }
    result.score = score;
    result.depth = depth;
    result.seldepth = seldepth_;
    result.nodes = nodes_;
    result.time_ms = elapsed;
    if (on_info) on_info(result, tt_.hashfull());
    if (stopped()) break;
    if (soft_limit_ms_ >= 0 && elapsed >= soft_limit_ms_) break;
    // Clock games (soft < hard): the next iteration typically costs 3-4x
    // the last, so starting one past half the soft budget usually means
    // discarding it at the hard limit. Movetime (soft == hard) always
    // uses its full budget instead.
    if (soft_limit_ms_ >= 0 && soft_limit_ms_ < hard_limit_ms_ &&
        elapsed * 2 >= soft_limit_ms_)
      break;
    // A forced mate is fully proven once depth covers the mate distance.
    if (is_mate_score(score) && depth >= std::abs(mate_distance(score)))
      break;
  }
  result.nodes = nodes_;
  result.time_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                       std::chrono::steady_clock::now() - start_)
                       .count();
  return result;
}

}  // namespace berkelium
