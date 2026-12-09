# Benchmarking

Fastchess v1.8.3-alpha is installed at `scripts/bin/fastchess`
(set `FASTCHESS=scripts/bin/fastchess`). Ordo/BayesElo not installed.

Opening book: `scripts/books/8moves_v3.pgn` (34,700 openings, from
official-stockfish/books). Books are not committed.

- `run_gauntlet.sh`: our build vs UCI_LimitStrength anchors 2400/2800/3190 (UCI_Elo max).
  Sanity check only. Anchors are Lichess-calibrated, and 1,000 games per
  anchor is roughly +/-22 Elo at 95% confidence.
- `run_sprt.sh`: new vs base, elo0=0 elo1=5 alpha=beta=0.05. This is the
  gate every net or search change must pass before it ships.

Hardware note: this box has 4 cores, so concurrency 2 with 1 thread per
engine. Bullet 10+0.1 gauntlets will take hours for 3,000 games; run them
overnight or accept wider error bars with fewer games.

## Sanity results 2026-12-09 (5+0.05, 1 thread, 64MB, adjudication on)

- Fork (full strength) vs from-scratch Berkelium: 20-0-0 in 20 games.
  Pipeline smoke test only; the gap is far too large to measure Elo.
- Fork (full strength) vs UCI_Elo 3190 anchor: 95 wins, 0 losses, 5 draws
  in 100 games. Not a rating: 100 games, bullet TC where LimitStrength
  calibration is loose, and adjudication. It proves no crashes, no time
  losses, and full strength is far above the 3190 anchor.
