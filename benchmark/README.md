# SurveyExtract Benchmarks

Pure-C evaluation binaries for benchmarking any survey template and dataset:

- `se-benchmark`: runs any `--template <YAML>` over `<inputs...>` through the general
  pipeline, reporting latency and review-queue rates in `REPORT.md` and exporting
  CSV, JSON, Excel (`.xlsx`), and `review.{json,html,md}` + crops.
- `se-eval-answers`: compares any `--predictions <CSV>` against `--answers <GT.csv>`
  across all shared question columns using Hungarian bipartite assignment (or `--by-id`),
  writes `ACCURACY.md`, and enforces `--min-accuracy` regression gates.
- `se-ablations`: compares `--no-deskew --no-register`, `--no-deskew`, and full
  general-pipeline settings on any survey batch.

## Usage Example

```sh
./build/tools/se-benchmark \
  --template templates/my_survey.yml \
  --out benchmark/REPORT.md \
  --pred-csv out/pred.csv \
  --out-json out/pred.json \
  --out-xlsx out/pred.xlsx \
  --review-dir out/review \
  --jobs 4 incoming/*.pdf

./build/tools/se-eval-answers \
  --answers ground_truth.csv \
  --predictions out/pred.csv \
  --out benchmark/ACCURACY.md \
  --min-accuracy 0.90
```
