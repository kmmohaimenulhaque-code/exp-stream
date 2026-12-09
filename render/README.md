# Berkelium Chess on Render

Berkelium Chess is a derivative of [Stockfish](https://github.com/official-stockfish/Stockfish)
(GPLv3), rebranded via `engine/rebrand.patch` applied to the pinned upstream commit
`feb944e2d7a5549e46a7fa741422e2729b4be706` during the Docker build. Corresponding source
is that upstream commit plus the patch in this repo.

- `engine/` - Docker web service: native Stockfish (AVX2, embedded big NNUE net) behind
  a small Python API. `GET /health`, `POST /move {fen, elo|null, movetime_ms}`.
  Deployed as five free Render services (512 MB each) for round-robin load sharing.
- `ui/` - static site: board UI fetching moves realtime from the five engine services,
  with wake-up retries (free services sleep after 15 idle minutes).

Difficulty: UCI_Elo 1320-3190, or full strength.
