# Berkelium Chess

A Stockfish-derivative chess engine with a web UI, difficulty from 1320 to
full strength. GPLv3, based on [Stockfish](https://github.com/official-stockfish/Stockfish)
by the Stockfish developers (see `engine/AUTHORS`, `engine/Copying.txt`).
Upstream commit: `feb944e2d7a5549e46a7fa741422e2729b4be706`.

## Play now

- **Full-power web UI:** https://berkelium-chess-ui.onrender.com
  (native engine + big NNUE net on five free Render services; first move may
  take ~1 minute while a sleeping engine wakes)
- **Browser-only lite version:** https://huggingface.co/spaces/Mhaquehaque/berkelium-chess
- **Trained weights (experiment):** https://huggingface.co/Mhaquehaque/berkelium-chess-nnue

## How to play

Pick White or Black, set difficulty (1320–3190, or slide to **Full** for
maximum strength), click a piece then its destination square. Your moves show
in the strip below the board, Berkelium's above it. Undo and Resign buttons
are under the board.

## Quickstart: run at full power locally (one command)

```bash
git clone https://github.com/kmmohaimenulhaque-code/exp-stream.git
cd exp-stream
./setup.sh
```

`setup.sh` downloads the NNUE net (`nn-6abd563d6cfa.nnue`), detects your CPU
(AVX-512 / AVX2 / generic / Apple Silicon), builds the engine, then starts the
engine API + UI and prints the local URL
(`http://localhost:8000/?engine=http://localhost:10000`).
After setup, `./run.sh` starts it again. Windows: `.\setup.ps1`
(needs MSYS2/MinGW + Python 3). The compiled binary is not committed
(GitHub's 100 MB file limit); setup builds it in a few minutes.

## Manual engine build

```bash
curl -fL https://tests.stockfishchess.org/api/nn/nn-6abd563d6cfa.nnue -o engine/src/nn-6abd563d6cfa.nnue
make -C engine/src -j4 profile-build ARCH=x86-64-avx2   # or x86-64-avx512icl
./engine/src/stockfish   # UCI engine
```

## What's in this repo

- `engine/` — Stockfish fork source (rebranded UCI identity only)
- `render/` — web UI + engine API server (`POST /move`, `GET /health`) used by the Render deployment
- `space-static/`, `space/` — Hugging Face Space versions
- `bot/` — Lichess BOT bridge (dedicated BOT account only; see `bot/README.md`)
- `scripts/` — Fastchess gauntlet + SPRT scripts and opening book
- `src/`, `tests/`, `CMakeLists.txt` — original from-scratch C++ engine (learning/reference)
- `training/` — Kaggle NNUE training setup, notebooks and run reports
- `setup.sh`, `run.sh`, `setup.ps1` — one-command local setup

## Training

NNUE fine-tuning runs on Kaggle GPU (nnue-pytorch); see `training/`.
Run 1 (7.15 h, 2x T4) produced
[berkelium-run1.nnue](https://huggingface.co/Mhaquehaque/berkelium-chess-nnue),
but SPRT showed it ~45 Elo **weaker** than the shipped net (535 games,
9 wins / 76 losses / 450 draws), so it is not used
in the engine. Nets only ship if they pass SPRT (elo0=0, elo1=5).

## License

GPLv3. Berkelium Chess is a derivative of Stockfish; distribute source with
any binary and credit the Stockfish developers. Never enter it as an original
engine in CCRL/TCEC-style rating lists.
