#pragma once

namespace berkelium {

// UCI loop: stdin is read on the calling thread, search runs on a worker
// thread, so stop/quit/isready are answered while a search is running.
// Also handles the non-UCI bench / perft / d / eval commands.
// Returns the process exit code.
int uci_loop();

// Fixed-depth search over a small position set; prints nodes and nps.
void run_bench(int depth);

}  // namespace berkelium
