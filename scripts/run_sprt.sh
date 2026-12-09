#!/usr/bin/env bash
# SPRT: is ENGINE_NEW actually stronger than ENGINE_BASE?
# elo0=0 elo1=5 alpha=beta=0.05. A net/search change ships only on H1.
set -euo pipefail
cd "$(dirname "$0")/.."

FASTCHESS="${FASTCHESS:-fastchess}"
ENGINE_NEW="${ENGINE_NEW:?set ENGINE_NEW to the new binary}"
ENGINE_BASE="${ENGINE_BASE:?set ENGINE_BASE to the baseline binary}"
BOOK="${BOOK:-scripts/books/8moves_v3.pgn}"
TC="${TC:-10+0.1}"
THREADS="${THREADS:-1}"
CONCURRENCY="${CONCURRENCY:-2}"
HASH="${HASH:-64}"
OUT="${OUT:-scripts/results/sprt-$(date +%Y%m%d-%H%M%S).pgn}"
mkdir -p scripts/results

command -v "$FASTCHESS" >/dev/null || { echo "fastchess not found (set FASTCHESS=)"; exit 1; }
[ -f "$BOOK" ] || { echo "opening book missing: $BOOK (see scripts/README.md)"; exit 1; }

"$FASTCHESS" \
  -engine cmd="$ENGINE_NEW" name=New option.Threads="$THREADS" option.Hash="$HASH" \
  -engine cmd="$ENGINE_BASE" name=Base option.Threads="$THREADS" option.Hash="$HASH" \
  -each tc="$TC" \
  -openings file="$BOOK" format=pgn order=random \
  -rounds 100000 -repeat -recover \
  -concurrency "$CONCURRENCY" \
  -sprt elo0=0 elo1=5 alpha=0.05 beta=0.05 \
  -pgnout file="$OUT" \
  -ratinginterval 50
echo "Games: $OUT"
