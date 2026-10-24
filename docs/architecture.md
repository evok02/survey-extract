# SurveyExtract Architecture (C11)

## Pipeline Flow

```text
ingest -> classify -> preprocess -> register -> extract (OCR/OMR) -> interpret -> review -> export
```

### Routing Rule

- **Born-digital PDFs** (`has_text_layer == true`): bypass OCR and image binarization;
  extract native text coordinates and AcroForm widget states directly via MuPDF.
- **Scanned PDFs & Photos**: rasterize at configured DPI (default 300), deskew/binarize,
  register page translation against template geometry, score checkboxes via OMR fill-ratio,
  and crop open-text regions for review.

## Module Ownership & Memory Rules

- Core types live in `include/survey_extract/types.h` and stage APIs in `pipeline.h`.
- Every heap-allocated struct exposes a matching destructor (`se_image_free`,
  `se_template_free`, `se_file_list_free`).
- All OS-specific code (UTF-8 path I/O, globbing, directory creation, monotonic clock)
  is isolated in `src/platform/platform_{posix,win32}.c`.
- Strict ISO C11 (`-std=c11`, no VLAs) guarantees identical compilation across GCC,
  Clang, MinGW-w64, and MSVC.

## Mandatory Provenance & Review Model

Every `se_answer_record_t` must carry:
- `raw`: underlying measurement (`filled_ratio=...`, native widget value, etc.)
- `confidence`: normalized score in `[0.0, 1.0]`
- `needs_review`: `true` whenever `confidence < review_threshold` or correction heuristics trigger
- `provenance`: bounding box (`se_rect_t`) and extraction method (`omr`, `acroform`, `ocr`, `crop`)

Every `run` invocation emits a deterministic `review.json` sidecar even when zero fields
are flagged.
