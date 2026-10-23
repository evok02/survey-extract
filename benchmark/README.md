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

## Reference Targets (Layout-A, 29 rows / 127 cells)

| Batch | CSV Cohort/Sem | Exact-Match Target |
|---|---|---|
| `Coh1Sem1` | Cohort 1, Sem 1 (23) | >= 98.7% |
| `Coh1Sem2` | Cohort 1, Sem 3 (24) | >= 99.1% |
| `Coh2Sem1` | Cohort 2, Sem 1 (45) | >= 84.1% (tuning target) |
| **Overall** | **92 respondents** | **>= 92.7%** |
