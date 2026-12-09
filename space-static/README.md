---
title: Berkelium Chess
emoji: ♟️
colorFrom: gray
colorTo: red
sdk: static
app_file: index.html
license: gpl-3.0
pinned: false
---

# Berkelium Chess (Stockfish derivative)

Play chess in your browser against Berkelium, a Stockfish derivative.
The engine runs 100% client-side as WebAssembly (CPU only, no server):
Stockfish.js 19 Lite, single-threaded, small NNUE network
(`nn-61e7af4bb97d.nnue`, embedded in the WASM).

- Play as White or Black
- Difficulty slider 1320–3190 (`UCI_LimitStrength` / `UCI_Elo`) plus
  Full Strength (full strength of this lite browser build; a native
  Stockfish with the big net and more threads is stronger)
- Legal-move highlights, move list, undo, resign, promotion picker

## Credits and licence (GPLv3)

- Engine: [Stockfish](https://github.com/official-stockfish/Stockfish)
  by the Stockfish developers, GPLv3.
- WASM port: [stockfish.js](https://github.com/nmrugg/stockfish.js)
  by Nathan Rugg / Chess.com, LLC, GPLv3. Engine files in `engine/`
  are the unmodified v19.0.0 lite-single release files.
- Board logic: [chess.js](https://github.com/jhlywa/chess.js), BSD-2-Clause.
- This Space's own code (`index.html`) is GPLv3. Corresponding source
  for the engine is at the Stockfish and stockfish.js repositories above.

Berkelium is a derivative work and is not entered in engine rating
lists (CCRL/TCEC/CCC) as an original engine.
