#!/usr/bin/env bash
# Gauntlet: our build vs UCI_LimitStrength anchors. Elo from this is a
# sanity check, not a rating: UCI_Elo anchors are Lichess-calibrated and
# 1,000 games gives roughly +/-22 Elo at 95% confidence, not +/-10.
set -euo pipefail
cd "$(dirname "$0")/.."

FASTCHESS="${FASTCHESS:-fastchess}"
ENGINE="${ENGINE:-engine/src/stockfish}"
ANCHOR_ENGINE="${ANCHOR_ENGINE:-$ENGINE}"
BOOK="${BOOK:-scripts/books/8moves_v3.pgn}"
GAMES="${GAMES:-1000}"          # per anchor
TC="${TC:-10+0.1}"
THREADS="${THREADS:-1}"         # per engine; concurrency below uses cores
CONCURRENCY="${CONCURRENCY:-2}" # 4 cores here: 2 games x 2 engines x 1 thread
HASH="${HASH:-64}"
OUT="${OUT:-scripts/results/gauntlet-$(date +%Y%m%d-%H%M%S).pgn}"
mkdir -p scripts/results

command -v "$FASTCHESS" >/dev/null || { echo "fastchess not found (set FASTCHESS=)"; exit 1; }
[ -x "$ENGINE" ] || { echo "engine not built: $ENGINE"; exit 1; }
[ -f "$BOOK" ] || { echo "opening book missing: $BOOK (see scripts/README.md)"; exit 1; }

for ELO in 2400 2800 3190  # UCI_Elo max is 3190 in current Stockfish; do
  echo "=== anchor UCI_Elo=$ELO, $GAMES games, TC $TC ==="
  "$FASTCHESS" \
    -engine cmd="$ENGINE" name=Berkelium option.Threads="$THREADS" option.Hash="$HASH" \
    -engine cmd="$ANCHOR_ENGINE" name="Anchor$ELO" option.Threads="$THREADS" \
      option.Hash="$HASH" option.UCI_LimitStrength=true option.UCI_Elo="$ELO" \
    -each tc="$TC" \
    -openings file="$BOOK" format=pgn order=random \
    -rounds $((GAMES / 2)) -repeat -recover \
    -concurrency "$CONCURRENCY" \
    -pgnout file="$OUT" \
    -ratinginterval 50
done
echo "Games: $OUT"
echo "Rate with ordo/bayeselo if installed; fastchess prints Elo +/- error per match."
