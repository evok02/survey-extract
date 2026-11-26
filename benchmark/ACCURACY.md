# Ground-Truth Accuracy (Layout-A, Hungarian Assignment)

| Batch | Exact-Match | B10 | B9 | B8 |
|---|---|---|---|---|
| Coh1Sem1 | **97.0%** (646/666) | 95.9% | 98.4% | 100.0% |
| Coh1Sem2 | **98.2%** (654/666) | 98.1% | 98.4% | 98.6% |
| Coh2Sem1 | **98.5%** (1253/1272) | 98.4% | 98.6% | 99.2% |

**Overall: 98.04% (2553/2604)**

## Ablation Study (Release `-O2`, 150 DPI, 188 pages)

| Configuration | Coh1Sem1 1-mark / Blanks | Coh2Sem1 1-mark / >1-mark | Overall Exact-Match |
|---|---|---|---|
| Consensus grid only (`--no-snap --fixed-bg`) | 82.0% / 0 (1 blank FP) | 74.7% / 17.9% | *(blank FP blocks 1:1 batch pairing)* |
| Consensus + per-page snap (`--fixed-bg`) | 96.4% / 1 (0 FP) | 96.9% / 2.1% | **97.35%** (2535/2604) |
| **Full (consensus + snap + adaptive bg)** | **91.6% / 1 (0 FP)** | **92.3% / 1.4%** | **98.04%** (2553/2604) |
