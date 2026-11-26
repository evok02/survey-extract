# SurveyExtract Benchmarks

Pure-C evaluation binaries for real scanned Likert survey batches (`examples/`):

- `se-benchmark`: computes per-batch scan consistency metrics (`1 mark`, `>1 mark`,
  `0 marks`, `blank-page FP`, CPU latency) and emits `benchmark/REPORT.md`.
- `se-eval-answers`: matches extracted layout-A rows against `examples/Answers(Tabelle1).csv`
  via Hungarian bipartite assignment (handling reverse-scanned runs such as `Coh1Sem1`),
  writes `benchmark/ACCURACY.md`, and enforces `--min-accuracy` regression gates.

## Running Benchmarks

```sh
cmake --build build
ctest --test-dir build -L benchmark --output-on-failure
```

## Achieved Results (Layout-A, 29 rows / 127 cells, auto-detected grid)

| Batch | CSV Cohort/Sem | Exact-Match | B10 | B9 | B8 |
|---|---|---|---|---|---|
| `Coh1Sem1` | Cohort 1, Sem 1 (23) | **97.0%** (646/666) | 95.9% | 98.4% | 100.0% |
| `Coh1Sem2` | Cohort 1, Sem 3 (23+1 blank) | **98.2%** (654/666) | 98.1% | 98.4% | 98.6% |
| `Coh2Sem1` | Cohort 2, Sem 1 (44) | **98.5%** (1253/1272) | 98.4% | 98.6% | 99.2% |
| **Overall** | **90 filled + 2 blank** | **98.04% (2553/2604)** | — | — | — |
