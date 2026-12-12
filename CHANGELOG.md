# Changelog

## v1.0.0 — 2026-12-12

- **Core C11 Pipeline:** Portable ISO C11 implementation for Linux and Windows (POSIX + Win32 UTF-8 OS abstraction, portable thread pool, zero Python runtime).
- **Document Routing:** Born-digital PDFs bypass OCR via native MuPDF structured text and AcroForm widget extraction; scanned PDFs and photos run through CV preprocessing, registration, OMR, and Tesseract C API OCR.
- **Auto Grid & Layout Detection:** Connected-component checkbox detection, column-template interpolation, multi-page consensus grid generation (`template detect`), per-page border snapping, blank-page filtering, and Layout-B demographic/open-text support.
- **Photo & Correction Handling:** Projective perspective unwarp, uneven lighting normalization, blur/contrast quality gate, and strikethrough/multi-mark OMR heuristics.
- **Exporters & Review Loop:** Deterministic RFC-4180 CSV, JSON with mandatory provenance/confidence, zero-dependency OOXML `.xlsx`, `review.json` sidecar, and HTML review report with crop thumbnails.
- **Thesis Benchmarks:** Reproducible pure-C `se-benchmark`, `se-eval-answers` (Hungarian bipartite matching), and `se-ablations`, achieving **98.04% (2553/2604)** exact-match accuracy on 188 real scanned pages.
