# SurveyExtract CLI Reference (v1.0.0)

## Commands

```sh
survey-extract run <INPUT...> --template <YAML> --out <DIR> [options]
survey-extract inspect <INPUT...> [--json-logs]
survey-extract validate <RESULTS.JSON> --template <YAML>
survey-extract template detect <INPUT> --out <TEMPLATE.YML>
```

## Key `run` Options

| Option | Default | Description |
|---|---|---|
| `--template PATH` | required | Survey YAML template |
| `--out PATH` | required | Output directory |
| `--format {csv,json,xlsx}` | `csv` | Repeatable output format |
| `--lang LANGS` | `deu+eng` | Tesseract languages (`+`-joined) |
| `--dpi N` | `300` | PDF rasterization DPI (`72..1200`) |
| `--review-threshold F` | `0.85` | Confidence threshold for `needs_review` |
| `--review-dir PATH` | `<out>` | Directory for review crops and `review.html` |
| `--report {none,html}` | `html` | Annotated HTML review report |
| `--deskew` / `--no-deskew` | `--deskew` | Toggle projection-profile deskew |
| `--no-register` | off | Disable page translation registration |
| `--auto-grid` | off | Enable automatic geometric checkbox grid detection |
| `--batch` | off | Process multi-respondent PDFs by matching template pages across all pages |
| `--skip-blank` | off | Omit forms where all OMR options are unmarked (useful with `--batch`) |
| `--jobs N` | `1` | Parallel form worker threads (`1..128`) |
| `--config PATH` | — | TOML/YAML defaults file (CLI overrides file) |
| `--log-level LEVEL` | `info` | `debug`, `info`, `warn`, `error` |
| `--json-logs` | off | Emit structured JSON logs |
| `--dry-run` | off | Probe & classify inputs without exporting |

## Exit Codes

- `0`: All inputs succeeded
- `1`: Partial failure (at least one form succeeded)
- `2`: Fatal error (invalid arguments, missing/invalid template, validation failure)
- `3`: All inputs failed
