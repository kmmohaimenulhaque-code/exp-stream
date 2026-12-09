---
title: Berkelium Chess
emoji: ♟️
colorFrom: gray
colorTo: yellow
sdk: docker
app_port: 7860
pinned: false
license: gpl-3.0
---

# Berkelium Chess (Stockfish derivative) ♟️

Play chess against **Berkelium Chess**, a fork of the
[Stockfish](https://github.com/official-stockfish/Stockfish) engine.
Play as White or Black, pick a difficulty from 1320 to 3190 Elo
(`UCI_LimitStrength`), or face **Full Strength**.

## Licence and source (GPLv3)

This Space runs Stockfish with a small rebrand patch
(`rebrand.patch` in this repo: UCI name/author only, no search or
evaluation changes). Stockfish is GPLv3; the full licence and AUTHORS
file ship in the image, and the Dockerfile builds from the official
source at pinned commit `feb944e2d7a5549e46a7fa741422e2729b4be706`,
so the corresponding source is exactly that commit plus the patch.

Berkelium Chess is a derivative work and is labelled as such. It is
not an original engine and must not be entered into engine rating
lists or tournaments as one.

## How it works

- Docker build: Stockfish `profile-build ARCH=x86-64-avx2` (PGO,
  embedded NNUE), portable for free CPU hardware.
- `app.py`: stdlib HTTP server + python-chess for rules, UCI to the
  engine binary. New game, undo, resign, move list in SAN.
