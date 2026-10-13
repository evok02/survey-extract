# SurveyExtract

Offline, CPU-only, CLI-first survey extraction pipeline written in portable ISO C11.
Converts born-digital PDFs, scanned PDFs, and photos of paper forms into structured
CSV and JSON records with per-field confidence scoring and human-review artifacts.

## Features (v1)

- **Multilingual:** German (`deu`) and English (`eng`) via Tesseract C API.
- **Template-driven:** YAML survey definitions supporting single-choice,
  multi-choice, and open-text questions.
- **Born-digital fast path:** PDFs with a native text layer bypass OCR and extract
  text coordinates and AcroForm fields directly via MuPDF.
- **Review loop:** Every extracted field records `raw`, `confidence`, `needs_review`,
  and `provenance`; uncertain fields are exported to `review.json` with image crops.
- **Cross-platform:** Builds natively on Linux (GCC/Clang) and Windows (MSVC / MinGW-w64)
  as a standalone portable executable.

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
