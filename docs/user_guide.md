# SurveyExtract v1.0.0 — Windows User Guide

SurveyExtract is an offline, CPU-only command-line tool written in pure ISO C11
that converts digital PDFs, scanned paper surveys, and phone photos into CSV,
JSON, and Excel (`.xlsx`) spreadsheets with a built-in human review queue.

## Current Project State

- **Document routing:** Automatically detects fillable/digital PDFs (direct native
  extraction, no OCR), scanned PDFs, and phone photos (perspective unwarp, shadow
  normalization, blur/contrast quality check).
- **Automatic template detection:** `survey-extract template detect` locates printed
  checkboxes and multi-page consensus grids automatically with zero manual pixel entry.
- **Error correction & safety net:** Adapts to faint pen ink, detects cross-outs
  and double-marks, and routes uncertain or handwritten fields to `review.json`,
  `review.html`, and `review.md` with cropped PNG thumbnails.
- **Verified real-scan accuracy (188 scanned pages, 90 filled forms, 4,371 answers):**
  - Front page (`B1–B7`): **98.19%** (1,735 / 1,767)
  - Back page (`B8–B10`): **98.12%** (2,555 / 2,604)
  - Combined (`B1–B10`): **98.15%** (4,290 / 4,371) at ~220–265 ms/page
- **Current scope limits:** CLI-only (no GUI yet); handwritten free text and rankings
  (e.g., `B11_8T`) are cropped upright for human review rather than auto-transcribed.

---

## Compiling on Windows

### Option A: MSYS2 UCRT64 (Recommended)

1. Install MSYS2 from `https://www.msys2.org/` and open **MSYS2 UCRT64**.
2. Install the compiler and native C dependencies:
   ```sh
   pacman -S --needed \
     mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake \
     mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-pkgconf \
     mingw-w64-ucrt-x86_64-libyaml mingw-w64-ucrt-x86_64-mupdf \
     mingw-w64-ucrt-x86_64-tesseract-ocr mingw-w64-ucrt-x86_64-leptonica
   ```
3. Configure, compile, and verify tests:
   ```sh
   cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
   cmake --build build
   ctest --test-dir build -L fast --output-on-failure
   cpack --config build/CPackConfig.cmake -B dist
   ```
   *(To run on a PC without MSYS2, copy the required `.dll` files from `C:\msys64\ucrt64\bin`
   next to `survey-extract.exe`.)*

### Option B: Visual Studio 2022 (MSVC) + vcpkg

```powershell
cmake -B build -G "Visual Studio 17 2022" -A x64 `
  -DCMAKE_TOOLCHAIN_FILE="$env:VCPKG_ROOT\scripts\buildsystems\vcpkg.cmake"
cmake --build build --config Release
ctest --test-dir build -C Release -L fast --output-on-failure
```
*(Add `-DVCPKG_TARGET_TRIPLET=x64-windows-static` for a single self-contained `.exe`.)*

### Offline OCR Language Files (`tessdata\`)

Place `deu.traineddata` and `eng.traineddata` inside a `tessdata\` folder right next
to `survey-extract.exe`. SurveyExtract checks `.\tessdata` automatically before system paths.

---

## Running SurveyExtract (Windows PowerShell)

### 1. Inspect files before processing
```powershell
.\build\survey-extract.exe inspect .\incoming\*.pdf
```

### 2. Auto-generate a survey template (once per survey version)
```powershell
.\build\survey-extract.exe template detect .\incoming\sample.pdf --out .\templates\my_survey.yml
```
Open `templates\my_survey.yml` to rename question IDs or option labels if desired.

### 3. Extract answers to CSV, JSON, and Excel
```powershell
.\build\survey-extract.exe run .\incoming\*.pdf `
  --template .\templates\my_survey.yml `
  --out .\results `
  --format csv --format json --format xlsx `
  --lang deu+eng --review-threshold 0.85 --report html --jobs 4
```
Outputs written to `.\results\`:
- `results.csv`, `results.json`, `results.xlsx` (opens natively in Microsoft Excel)
- `review.json` (machine-readable queue), `review.html` (browser view), `review.md` (Markdown table), and cropped `*.png` thumbnails

Open the review queue in your browser:
```powershell
Start-Process .\results\review.html
```

### 4. Validate JSON output against your template
```powershell
.\build\survey-extract.exe validate .\results\results.json --template .\templates\my_survey.yml
```

### 5. Use a defaults config file (`--config`)
Save defaults in `settings.toml` (`template`, `out`, `lang`, `dpi`, `review_threshold`, `jobs`, `deskew`, `report`) and run:
```powershell
.\build\survey-extract.exe run .\incoming\*.pdf --config .\settings.toml --format xlsx
```
Command-line flags always override config file values.

---

## Multi-Page Duplex Survey Benchmark & Review Tool

For duplex front+back surveys (`B1–B7` front, flipped `B8–B10` + `B11_8T` back):
```powershell
.\build\tools\se-benchmark.exe `
  --examples-dir .\examples `
  --out .\results\REPORT.md `
  --pred-csv .\results\pred_all.csv `
  --out-json .\results\pred_all.json `
  --out-xlsx .\results\pred_all.xlsx `
  --review-dir .\results\review

.\build\tools\se-eval-answers.exe `
  --answers ".\examples\Answers(Tabelle1).csv" `
  --predictions .\results\pred_all.csv `
  --out .\results\ACCURACY.md
```

---

## Exit Codes & Quick Tips

- `0` = all succeeded · `1` = partial failure · `2` = invalid args/template/validation · `3` = all failed.
- German umlauts (`ä, ö, ü, ß`) in file paths and console output are handled natively via Win32 UTF-16 APIs.
- Adjust `--review-threshold` (default `0.85`) lower for fewer review flags or higher for stricter review.
