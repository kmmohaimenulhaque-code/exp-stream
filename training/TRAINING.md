# Berkelium Chess NNUE training plan (Kaggle)

Status: prepared, **not pushed, not run**. Nothing here burns Kaggle GPU
quota until the user explicitly says go in the main chat.

## Why not Unsloth

Unsloth accelerates LLM fine-tuning (transformers, LoRA, 4-bit). An NNUE is
not an LLM: it is a sparse embedding table feeding a small MLP, trained on
position evaluations, not text. Unsloth has nothing to accelerate here.
The correct tools are purpose-built NNUE trainers: **nnue-pytorch**
(official Stockfish trainer) or **bullet** (Rust + CUDA).

## Architecture compatibility (verified 2026-12-09)

Our fork is Stockfish @ `feb944e2` with embedded net
`nn-6abd563d6cfa.nnue` (132 MB). Reading `engine/src/nnue/` directly, the
current architecture (SFNNv20-era) is:

- Features: `FullThreats` (59,808 inputs) + `PP_3Wide` pawn pairs
  (4,560 inputs) + `K32H3` piece-square (3 blocks x 22,528 = 67,584 inputs)
- L1 = 1024, L2 = 32, L3 = 32, 192 layer stacks, squared+clipped ReLU
  pairs, skip connection, int8 threat/pair weights, FT quantisation scale 255

Trainer support, checked against source, not assumed:

- **nnue-pytorch master** (`4582ecc`, 2026-11-30) supports this exact
  configuration: it ships `full_threats.py`, `pp_3wide.py` and `k32h3.py`,
  its tests call `Full_Threats+PP_3Wide+K32H3^` at 1024/32/32 the
  "production config", and defaults are L1=1024, L2=32. **This is the
  chosen trainer.** Pin the commit; the architecture changes every few
  months and trainer/engine must match exactly or the net will not load.
- **bullet** is faster per position but is a general NNUE library: it does
  not ship Stockfish's exact feature sets, layer-stack table, quantisation
  scheme or `.nnue` serialisation. Using it for a drop-in Stockfish net
  means writing and validating all of that ourselves (other engines do
  exactly this for their own formats). Parked unless we ever design our
  own architecture.

### Fine-tuning the shipped net is possible but not trivial

- `train.py --resume-from-model` takes a `.pt` checkpoint, not a `.nnue`.
  `serialize.py` can convert `.nnue -> .pt`, so the path exists.
- But the `.nnue` is quantised (int8/int16): dequantising loses precision,
  optimiser state is gone, and factorised/virtual weights (`K32H3^`) have
  to be reconstructed. The shipped net may also have FT permutation
  applied for inference speed.
- **Gate 0, before any training:** round-trip the shipped net
  `.nnue -> .pt -> .nnue` with `serialize.py`, load it via `EvalFile`,
  and confirm bench node count and evals match the original. If the
  round-trip is lossy in a way that costs strength, fine-tuning starts
  from a weakened net and the whole plan changes.
- Expectation setting: the shipped net was trained on hundreds of GB of
  data with a large compute budget (the upstream threats recipe dataset
  alone is 800+ GB). A few Kaggle sessions will not beat it by training
  longer on less data. Realistic goals, in order: (1) prove the pipeline
  end to end, (2) fine-tune for a style/book specialisation and measure
  it honestly, (3) only claim a strength gain if SPRT says so.

## Data sources and licensing

- **Stockfish/Leela binpacks** (the standard NNUE training data, e.g. the
  collections at robotmoon.com/nnue-training-data and the vondele/nettest
  threats recipe): derived from LCZero and Stockfish self-play data,
  published under **ODbL-1.0** (contents DbCL-1.0). Attribution and
  share-alike obligations apply to redistributed databases; keep the
  licence notices with any dataset we publish.
- **Self-play datagen** with our fork: positions labelled by search score
  + game result. Cleanest licensing (our own generated data, engine is
  GPLv3), but CPU-bound: this 4-core box generates far less data than a
  GPU consumes. Useful for specialisation sets, not bulk training.
- **Lichess evaluated positions / games**: CC0 for the game database;
  evals are Stockfish-generated. Supplement only.
- Kaggle constraint: ~20 GB saved disk in `/kaggle/working`. The full
  upstream dataset does not fit. Plan on a **small binpack subset**
  (single-digit GB, streamed or attached as a Kaggle Dataset) and accept
  a weaker net, or fine-tune briefly from the shipped net. Do not plan a
  from-scratch production net on Kaggle storage.

## Kaggle GPU choice

- Options: 1x P100 (16 GB) or 2x T4 (16 GB each), 4 CPU cores, ~29 GB RAM,
  ~30 GPU-hours/week quota, 12 h max session.
- **Choose T4 x2.** nnue-pytorch supports multi-GPU (`--gpus 0,1`), the
  data loader is CPU-hungry, and two cards give more aggregate throughput
  for the same quota hour. P100 is the fallback if T4 capacity queues.
- VRAM: upstream says 8 GB minimum, tight; 16 GB per card is comfortable.
  Default batch size is 131,072 and default epoch size is ~1.07B
  positions; both must be scaled down for Kaggle (see
  `training_config.yaml`). Measure positions/sec in the first run before
  committing a full session.
- The C++ data loader must be compiled in the notebook
  (`./setup_script.sh`); the smoke test deliberately stops before that.

## Checkpointing to Hugging Face

- HF account: `Mhaquehaque`. Target repo:
  `Mhaquehaque/berkelium-chess-nnue` (create on first upload).
- Every training notebook uploads, at minimum at session end and ideally
  every N epochs: the `.ckpt`/`.pt` checkpoint (resume), the exported
  `.nnue`, the exact config, trainer commit, data manifest (source,
  licence, position count), and training log tail.
- The HF token goes in **Kaggle Secrets** (`HF_TOKEN`), read via
  `kaggle_secrets.UserSecretsClient`. Never in the notebook, never in git.
- Kaggle sessions die at 12 h and quota is weekly: a run that cannot
  resume from an HF checkpoint does not start.

## SPRT gate before any net ships

No net replaces the embedded default, gets published as "stronger", or
goes into the Space/Lichess bot unless it passes, locally with Fastchess:

1. Load check: `EvalFile` loads, bench completes, no crashes.
2. Sanity match vs the shipped net, 100 games bullet: no time losses,
   score in a sane range.
3. **SPRT** (`scripts/run_sprt.sh`, elo0=0, elo1=5, alpha=beta=0.05,
   8moves_v3 book) vs the shipped net. Ship only on H1. H0 or unfinished
   means the shipped net stays, whatever the training loss said.
4. Publish to HF with the SPRT result, config and data provenance in the
   model card. A net that fails SPRT can still be published as an
   experiment, labelled as such, never as an improvement.

## Files here

- `kaggle_smoke_test.ipynb`: private notebook; checks CUDA, clones
  nnue-pytorch at the pinned commit, verifies versions and feature
  support, then stops. No training, no data download.
- `kaggle_push_payload.json`: exact `POST /kernels/push` body for that
  notebook (private, GPU + internet enabled). Push command is in the
  main-chat report; do not push without the user's explicit go.
- `training_config.yaml`: scaled-down training config skeleton.
- `datagen_config.yaml`: self-play data generation skeleton.

## Sources

- nnue-pytorch: https://github.com/official-stockfish/nnue-pytorch
  (checked at commit 4582ecc; README hardware/dataset notes, config.py,
  model/modules/features/)
- Architecture history:
  https://official-stockfish.github.io/docs/nnue-pytorch-wiki/docs/nnue_architecture_history.html
- bullet: https://github.com/jw1912/bullet
- Kaggle GPU quotas/hardware: Kaggle notebook documentation
  (P100 or T4x2, ~30 GPU-h/week, 12 h sessions)
