#include "uci.h"
#include "evaluate.h"
#include "movegen.h"
#include "search.h"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <mutex>
#include <sstream>
#include <thread>

namespace berkelium {
namespace {

std::mutex out_mutex;
void print_line(const std::string& line) {
  std::lock_guard<std::mutex> lock(out_mutex);
  std::cout << line << '\n' << std::flush;
}

std::string score_string(Value score) {
  if (is_mate_score(score)) {
    int plies = mate_distance(score);
    int moves = (std::abs(plies) + 1) / 2;
    return "mate " + std::to_string(plies >= 0 ? moves : -moves);
  }
  return "cp " + std::to_string(score);
}

void print_info(const SearchResult& r, int hashfull) {
  std::ostringstream out;
  std::int64_t nps = r.time_ms > 0 ? std::int64_t(r.nodes) * 1000 / r.time_ms
                                   : std::int64_t(r.nodes) * 1000;
  out << "info depth " << r.depth << " seldepth " << r.seldepth << " score "
      << score_string(r.score) << " nodes " << r.nodes << " nps " << nps
      << " time " << r.time_ms << " hashfull " << hashfull;
  if (!r.pv.empty()) {
    out << " pv";
    for (Move m : r.pv) out << ' ' << m.to_uci();
  }
  print_line(out.str());
}

struct Engine {
  Position pos;
  std::vector<Key> game_history;  // keys before the current position
  Searcher searcher;
  std::thread worker;
  // UCI options. Threads > 1 is accepted and stored but search stays
  // single-threaded until Lazy SMP (Phase 6); EvalFile / SyzygyPath are
  // stored and unused until NNUE (Phase 5) / tablebases (Phase 6).
  int hash_mb = 64;
  int threads = 1;
  std::string eval_file;
  std::string syzygy_path;

  Engine() { pos.set_fen(START_FEN); }

  void stop_search() {
    if (worker.joinable()) {
      searcher.request_stop();
      worker.join();
    }
  }

  void start_search(const SearchLimits& limits) {
    stop_search();
    Position root = pos;
    std::vector<Key> history = game_history;
    searcher.prepare_search();  // before spawn: an early stop is not lost
    worker = std::thread([this, root, history, limits] {
      Position p = root;
      SearchResult r = searcher.search(p, limits, history, print_info);
      print_line("bestmove " +
                 (r.best.is_ok() ? r.best.to_uci() : std::string("(none)")));
    });
  }
};

void set_position(Engine& e, std::istringstream& in) {
  e.stop_search();
  std::string token;
  in >> token;
  std::string fen = START_FEN;
  if (token == "fen") {
    fen.clear();
    while (in >> token && token != "moves") {
      if (!fen.empty()) fen += ' ';
      fen += token;
    }
  } else {
    in >> token;  // consume "moves" if present
  }
  try {
    e.pos.set_fen(fen);
  } catch (const std::exception& ex) {
    print_line(std::string("info string bad fen: ") + ex.what());
    e.pos.set_fen(START_FEN);
    e.game_history.clear();
    return;
  }
  e.game_history.clear();
  std::string move_str;
  while (in >> move_str) {
    MoveList legal = generate_legal(e.pos);
    Move found = MOVE_NONE;
    for (Move m : legal)
      if (m.to_uci() == move_str) found = m;
    if (!found.is_ok()) {
      print_line("info string illegal move in position command: " + move_str);
      break;
    }
    e.game_history.push_back(e.pos.key());
    e.pos.do_move(found);
  }
}

SearchLimits parse_go(std::istringstream& in) {
  SearchLimits limits;
  std::string token;
  while (in >> token) {
    auto next_int = [&] {
      long long v = 0;
      in >> v;
      return v;
    };
    if (token == "depth") limits.depth = int(next_int());
    else if (token == "nodes") limits.nodes = next_int();
    else if (token == "movetime") limits.movetime_ms = int(next_int());
    else if (token == "wtime") limits.wtime_ms = int(next_int());
    else if (token == "btime") limits.btime_ms = int(next_int());
    else if (token == "winc") limits.winc_ms = int(next_int());
    else if (token == "binc") limits.binc_ms = int(next_int());
    else if (token == "movestogo") limits.movestogo = int(next_int());
    else if (token == "infinite") limits.infinite = true;
    // ponder / searchmoves / mate: accepted and ignored for now.
  }
  return limits;
}

void set_option(Engine& e, std::istringstream& in) {
  std::string token, name, value;
  in >> token;  // "name"
  while (in >> token && token != "value") {
    if (!name.empty()) name += ' ';
    name += token;
  }
  std::getline(in, value);
  std::size_t first = value.find_first_not_of(" \t");
  value = first == std::string::npos ? "" : value.substr(first);
  auto lower = [](std::string s) {
    for (char& c : s) c = char(std::tolower((unsigned char)c));
    return s;
  };
  name = lower(name);
  if (name == "hash") {
    e.stop_search();
    e.hash_mb = std::clamp(std::atoi(value.c_str()), 1, 4096);
    e.searcher.resize_hash(std::size_t(e.hash_mb));
  } else if (name == "threads") {
    e.threads = std::clamp(std::atoi(value.c_str()), 1, 256);
    if (e.threads > 1)
      print_line("info string Threads=" + std::to_string(e.threads) +
                 " accepted; search is single-threaded until Phase 6 "
                 "(Lazy SMP)");
  } else if (name == "evalfile") {
    e.eval_file = value;
    print_line("info string EvalFile stored; NNUE arrives in Phase 5");
  } else if (name == "syzygypath") {
    e.syzygy_path = value;
    print_line("info string SyzygyPath stored; tablebases arrive in Phase 6");
  }
}

const char* BENCH_FENS[] = {
    START_FEN,
    "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
    "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
    "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1",
    "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8",
    "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10",
    "r1bqkbnr/pppp1ppp/2n5/4p3/4P3/5N2/PPPP1PPP/RNBQKB1R w KQkq - 2 3",
    "8/5k2/3p4/1p1Pp2p/pP2Pp1P/P4P1K/8/8 b - - 0 1",
};

}  // namespace

void run_bench(int depth) {
  Searcher searcher;
  std::uint64_t total_nodes = 0;
  std::int64_t total_ms = 0;
  int i = 0;
  for (const char* fen : BENCH_FENS) {
    Position pos;
    pos.set_fen(fen);
    searcher.clear();
    SearchLimits limits;
    limits.depth = depth;
    SearchResult r = searcher.search(pos, limits, {});
    total_nodes += r.nodes;
    total_ms += r.time_ms;
    std::ostringstream out;
    out << "bench " << ++i << " depth " << r.depth << " score "
        << score_string(r.score) << " nodes " << r.nodes << " time "
        << r.time_ms << " bestmove "
        << (r.best.is_ok() ? r.best.to_uci() : "(none)");
    print_line(out.str());
  }
  std::ostringstream out;
  out << "bench total depth " << depth << " nodes " << total_nodes
      << " time " << total_ms << " nps "
      << (total_ms > 0 ? total_nodes * 1000 / std::uint64_t(total_ms) : 0);
  print_line(out.str());
}

int uci_loop() {
  Engine e;
  std::string line;
  while (std::getline(std::cin, line)) {
    std::istringstream in(line);
    std::string cmd;
    if (!(in >> cmd)) continue;
    if (cmd == "uci") {
      print_line("id name Berkelium Chess 0.3");
      print_line("id author MHA");
      print_line("option name Hash type spin default 64 min 1 max 4096");
      print_line("option name Threads type spin default 1 min 1 max 256");
      print_line("option name EvalFile type string default <empty>");
      print_line("option name SyzygyPath type string default <empty>");
      print_line("uciok");
    } else if (cmd == "isready") {
      print_line("readyok");
    } else if (cmd == "ucinewgame") {
      e.stop_search();
      e.searcher.clear();
      e.pos.set_fen(START_FEN);
      e.game_history.clear();
    } else if (cmd == "position") {
      set_position(e, in);
    } else if (cmd == "go") {
      e.start_search(parse_go(in));
    } else if (cmd == "stop") {
      e.stop_search();
    } else if (cmd == "setoption") {
      set_option(e, in);
    } else if (cmd == "bench") {
      e.stop_search();
      int depth = 9;
      in >> depth;
      run_bench(depth);
    } else if (cmd == "perft") {
      e.stop_search();
      int depth = 5;
      in >> depth;
      Position p = e.pos;
      auto t0 = std::chrono::steady_clock::now();
      std::uint64_t nodes = perft(p, depth);
      auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now() - t0)
                    .count();
      print_line("perft depth " + std::to_string(depth) + " nodes " +
                 std::to_string(nodes) + " time " + std::to_string(ms) +
                 " nps " +
                 std::to_string(ms > 0 ? nodes * 1000 / std::uint64_t(ms)
                                       : nodes));
    } else if (cmd == "d") {
      print_line("fen " + e.pos.fen());
    } else if (cmd == "eval") {
      print_line("eval cp " + std::to_string(evaluate(e.pos)) +
                 " (side to move)");
    } else if (cmd == "quit") {
      e.stop_search();
      return 0;
    }
    // Unknown commands are ignored, per UCI convention.
  }
  e.stop_search();  // EOF
  return 0;
}

}  // namespace berkelium
