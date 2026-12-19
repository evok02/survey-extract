# SurveyExtract

Offline, CPU-only, CLI-first survey extraction pipeline written in portable ISO C11.
Converts born-digital PDFs, scanned PDFs, and photos of paper forms into structured
CSV and JSON records with per-field confidence scoring and human-review artifacts.

## Features (v1.0.0)

- **Multilingual:** German (`deu`) and English (`eng`) via Tesseract C API with offline `tessdata/` lookup.
- **Template-driven + Auto Grid:** YAML survey definitions supporting single-choice, multi-choice, and open-text questions, plus general automatic checkbox detection (`template detect`) with two-column splitting and per-page border snapping.
- **Born-digital fast path:** PDFs with a native text layer bypass OCR and extract text coordinates and AcroForm fields directly via MuPDF.
- **Review loop & Exporters:** Deterministic CSV, JSON, zero-dependency Excel (`.xlsx`), mandatory `review.json` sidecar, and HTML/Markdown review reports with crop thumbnails.
- **Generic Evaluation Tools:** Column-agnostic `se-benchmark`, `se-eval-answers` (Hungarian matching or `--by-id`), and `se-ablations` for reproducible thesis benchmarks on any survey.
- **Cross-platform:** Builds natively on Linux (GCC/Clang) and Windows (MSVC / MinGW-w64) as a standalone portable executable (`docs/building_windows.md`).

See [`docs/user_guide.md`](docs/user_guide.md), [`docs/cli_reference.md`](docs/cli_reference.md), and [`docs/architecture.md`](docs/architecture.md) for full details.

## Quick Start

```sh
cmake -B build -DSE_ENABLE_SANITIZERS=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

## CLI Overview

```sh
survey-extract run <INPUT...> --template <YAML> --out <DIR> [--format csv|json]
survey-extract inspect <INPUT...>
survey-extract validate <OUTPUT> --template <YAML>
```

Exit codes: `0` success, `1` partial failure, `2` invalid arguments/template, `3` all inputs failed.
