# Berkelium NNUE Run 1 — Kaggle training report (2026-12-09)

Kernel: https://www.kaggle.com/code/kmmohaimenulhaque/berkelium-nnue-train-run1
(private, version 2; v1 failed fast on base-net download UA block, fixed with curl + fallback URL)
Status: **complete**. Runtime 25,740.6 s elapsed in-kernel (~7.15 h), 2× Tesla T4, torch 2.11.0+cu130.
No Elo claim: SPRT gate (load check, 100-game sanity, Fastchess SPRT elo0=0/elo1=5) still required before any use.

## Gate 0 — PASS, exact
- Base net `nn-6abd563d6cfa.nnue`: 138,360,528 bytes,
  sha256 `6abd563d6cfaffd0d648c21bfd0417a90984907ea824c45cf21da6d211a708df`
- Round-trip `.nnue -> .pt -> .nnue` (nnue-pytorch 4582ecc, `Full_Threats+PP_3Wide+K32H3^`):
  138,360,528 bytes, identical sha256, byte_diff 0, exact_match true.
- Serialisation pipeline is therefore lossless for the shipped net.

## Data
- Source: Hugging Face `official-stockfish/master-binpacks` (ODbL-1.0),
  `fishpack32.binpack` + `farseerT76.binpack`, 11,720,488,406 bytes total (~11.7 GB).
- Positions seen (loader counters, final epoch): total 2,113,007,616 sampled,
  unique 1,267,299,132.

## Training config
Fine-tune from Gate-0 `base.pt` (`--resume-from-model`), nnue-pytorch pinned
`4582ecc6542b10e603db24b5c930abc2018e6271`, features `Full_Threats+PP_3Wide+K32H3^`,
L1/L2/L3 = 1024/32/32, GPUs 0,1 (T4x2), batch 65,536, epoch-size 67,108,864,
max-epochs 80, max-time 7 h (hit the time cap), lr 1e-4, lambda 1.0 -> 0.7,
validation-size 1,048,576, network-save-period 4, save-top-k 2, seed 42, num-workers 2.
Completed 31 epochs (0-30), 63,488 steps, train returncode 0.
Checkpoints in kernel output: epoch=23, epoch=27, last.

## Loss curve (metrics.csv)
- Epoch 0: train_loss_epoch 0.002612, val_loss_epoch 0.002617 (best val of the run).
- Epoch 10: train 0.00281, val 0.002808. Epoch 20: val ~0.0032 (see metrics).
- Epoch 30: train 0.003680, val 0.003786.
- Loss rose monotonically (+44% val). Part of this is the lambda anneal
  (1.0 -> ~0.78 by epoch 30) shifting the target from eval toward game result,
  which raises the loss floor; but a rising val loss from epoch 0 also means
  this fine-tune did not improve fit on held-out positions. Treat the exported
  net as a pipeline proof, likely not stronger; SPRT decides.

## Exported net
- `nets/berkelium-run1.nnue`: 138,360,543 bytes (15 bytes larger than base —
  description string), sha256
  `bcb3963a7a7e61d7dcd36055e021d22b19cc2c0b94c2c2b98194b4eeff0a1d39`.
  Downloaded from kernel output and hash-verified locally against summary.json.
- Also local: `run1_summary.json`, `run1_train.log`, `run1_metrics.csv`.
- Kernel artifacts remain at `/kaggle/working/berkelium_nnue_run1/`
  (base.pt, roundtrip.nnue, checkpoints, tfevents) via kernel output files.

## Next
1. Load check in the fork engine (EvalFile), 100-game sanity vs shipped net.
2. Fastchess SPRT elo0=0 / elo1=5 / alpha=beta=0.05 vs `nn-6abd563d6cfa.nnue`;
   ship only on H1. Given the val-loss trend, expect H0.
3. If run 2: lower lr (e.g. 2e-5), keep lambda closer to 1.0 or anneal slower,
   consider early stopping on val loss, and raise --data-loader-queue-size
   (loader reported BURSTY, step waited for data ~33% of each epoch).
