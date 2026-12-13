#include "cJSON.h"
#include "survey_extract/layout.h"
#include "survey_extract/pipeline.h"
#include "survey_extract/platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *name;
    const char *filename;
    int cohort;
    int semester;
} batch_spec_t;

typedef struct {
    int pages, layout_a, blanks, rows, one_mark, multi_mark, zero_mark;
    double elapsed_ms;
} batch_stats_t;

static const batch_spec_t k_batches[3] = {
    {"Coh1Sem1", "Coh1Sem1.pdf", 1, 1},
    {"Coh1Sem2", "Coh1Sem2.pdf", 1, 3},
    {"Coh2Sem1", "Coh2Sem1.pdf", 2, 1}
};

static int score_likert_row(const se_image_t *img, uint8_t bg, const se_likert_grid_t *g,
                            int r, int *marks_out) {
    int nc = g->cols_per_row[r], best_c = -1, marks = 0;
    double best_eff = -1.0, second_eff = 0.0;
    for (int c = 0; c < nc; ++c) {
        se_omr_score_t sc;
        if (se_omr_score_box_adaptive(img, g->cells[r][c], bg, &sc) != SE_OK) continue;
        if (sc.marked && !sc.struck_through) marks++;
        double eff = sc.struck_through ? sc.fill_ratio * 0.35 : sc.fill_ratio;
        if (eff > best_eff) {
            if (best_eff >= 0.0) second_eff = best_eff;
            best_eff = eff;
            best_c = c;
        } else if (eff > second_eff) {
            second_eff = eff;
        }
    }
    if (marks_out) *marks_out = marks;
    bool clear_faint = (marks == 0 && best_eff >= 0.08 && best_eff > second_eff * 2.5);
    return ((marks > 0 || clear_faint) && best_c >= 0) ? (nc - best_c) : -1;
}

static se_status_t run_batch(const char *pdf_path, const batch_spec_t *spec, int dpi,
                             bool do_snap, bool do_adaptive,
                             batch_stats_t *st_out, FILE *pred_fp, int *next_id) {
    se_doc_info_t info;
    double t0 = se_monotonic_ms();
    se_status_t st = se_ingest_probe(pdf_path, &info);
    if (st != SE_OK) return st;
    memset(st_out, 0, sizeof(*st_out));
    st_out->pages = info.page_count;

    int sample_lim = info.page_count < 32 ? info.page_count : 32;
    se_likert_grid_t *grids = calloc((size_t)(sample_lim > 0 ? sample_lim : 1),
                                     sizeof(se_likert_grid_t));
    se_box_list_t *fboxes = calloc((size_t)(sample_lim > 0 ? sample_lim : 1),
                                   sizeof(se_box_list_t));
    size_t nf = 0;
    int fw = 0, fh = 0;
    se_likert_grid_t cons;
    se_layout_b_t cons_b;
    memset(&cons_b, 0, sizeof(cons_b));
    if (!grids || !fboxes) { free(grids); free(fboxes); return SE_ERR_NOMEM; }

    for (int p = 0; p < sample_lim; ++p) {
        se_image_t img = {0};
        se_box_list_t boxes = {0};
        if (se_ingest_render_page(pdf_path, p, dpi, &img) != SE_OK) continue;
        if (se_layout_detect_checkboxes(&img, &boxes) == SE_OK) {
            se_page_layout_t lay = se_layout_classify_page(&boxes, img.width, img.height);
            if (lay == SE_LAYOUT_A_GRID) {
                se_layout_extract_likert_grid(&boxes, img.width, img.height, &grids[p]);
                se_box_list_free(&boxes);
            } else if (lay == SE_LAYOUT_B_FRONT && nf < (size_t)sample_lim) {
                fw = img.width; fh = img.height;
                fboxes[nf++] = boxes;
            } else {
                se_box_list_free(&boxes);
            }
        } else {
            se_box_list_free(&boxes);
        }
        se_image_free(&img);
    }
    st = se_layout_consensus_grid(grids, (size_t)sample_lim, &cons);
    if (nf > 0) se_layout_detect_front_consensus(fboxes, nf, fw, fh, &cons_b);
    for (size_t i = 0; i < nf; ++i) se_box_list_free(&fboxes[i]);
    free(fboxes);
    free(grids);
    if (st != SE_OK) return st;

    for (int p = 0; p < info.page_count; ++p) {
        se_image_t img = {0};
        se_box_list_t boxes = {0};
        if (se_ingest_render_page(pdf_path, p, dpi, &img) != SE_OK) continue;
        if (se_layout_detect_checkboxes(&img, &boxes) == SE_OK &&
            se_layout_classify_page(&boxes, img.width, img.height) == SE_LAYOUT_A_GRID) {
            se_likert_grid_t snapped = cons;
            if (do_snap) se_layout_snap_grid(&cons, &boxes, &snapped);
            if (se_layout_is_blank_likert_page(&img, &snapped)) {
                st_out->blanks++;
            } else {
                st_out->layout_a++;
                uint8_t bg = do_adaptive ? se_omr_estimate_page_bg(&img) : 245;
                int vals[29];
                for (int r = 0; r < 29; ++r) {
                    int m = 0;
                    vals[r] = score_likert_row(&img, bg, &snapped, r, &m);
                    st_out->rows++;
                    if (m == 1) st_out->one_mark++;
                    else if (m > 1) st_out->multi_mark++;
                    else st_out->zero_mark++;
                }
                if (pred_fp) {
                    se_front_answers_t fa;
                    memset(&fa, 0, sizeof(fa));
                    for (int k = 0; k < 6; ++k) fa.b6[k] = -1;
                    for (int k = 0; k < 5; ++k) fa.b7[k] = -1;
                    if (p > 0 && (cons_b.valid_demo || cons_b.valid_tables)) {
                        se_image_t fimg = {0};
                        se_box_list_t fbx = {0};
                        if (se_ingest_render_page(pdf_path, p - 1, dpi, &fimg) == SE_OK) {
                            se_layout_b_t flb = cons_b;
                            if (do_snap && se_layout_detect_checkboxes(&fimg, &fbx) == SE_OK) {
                                se_layout_snap_front_page(&cons_b, &fbx, fimg.width, &flb);
                            }
                            se_layout_extract_front_answers(&fimg, &flb, &fa);
                            se_box_list_free(&fbx);
                            se_image_free(&fimg);
                        }
                    }
                    fprintf(pred_fp, "%d,%d,%d,%s,%s,%s,%s", (*next_id)++,
                            spec->cohort, spec->semester, fa.b1, fa.b2, fa.b3, fa.b4);
                    for (int k = 0; k < 7; ++k) fprintf(pred_fp, ",%d", fa.b5[k]);
                    for (int k = 0; k < 6; ++k)
                        if (fa.b6[k] > 0) fprintf(pred_fp, ",%d", fa.b6[k]); else fputc(',', pred_fp);
                    for (int k = 0; k < 5; ++k)
                        if (fa.b7[k] > 0) fprintf(pred_fp, ",%d", fa.b7[k]); else fputc(',', pred_fp);
                    for (int i = 0; i < 3; ++i)
                        if (vals[28 - i] > 0) fprintf(pred_fp, ",%d", vals[28 - i]); else fputc(',', pred_fp);
                    for (int i = 0; i < 8; ++i)
                        if (vals[25 - i] > 0) fprintf(pred_fp, ",%d", vals[25 - i]); else fputc(',', pred_fp);
                    for (int i = 0; i < 18; ++i)
                        if (vals[17 - i] > 0) fprintf(pred_fp, ",%d", vals[17 - i]); else fputc(',', pred_fp);
                    fputc('\n', pred_fp);
                }
            }
        }
        se_box_list_free(&boxes);
        se_image_free(&img);
    }
    st_out->elapsed_ms = se_monotonic_ms() - t0;
    return SE_OK;
}

static void write_report(const char *path, const batch_stats_t stats[3]) {
    FILE *fp = se_fopen_utf8(path, "wb");
    if (!fp) return;
    fprintf(fp, "# SurveyExtract Internal Consistency Benchmark\n\n"
                "| Batch | Pages | Layout-A | Blanks | Rows | 1 mark | >1 mark | 0 marks | ms/page |\n"
                "|---|---|---|---|---|---|---|---|---|\n");
    for (int i = 0; i < 3; ++i) {
        double r = stats[i].rows > 0 ? (double)stats[i].rows : 1.0;
        double msp = stats[i].pages > 0 ? stats[i].elapsed_ms / (double)stats[i].pages : 0.0;
        fprintf(fp, "| %s | %d | %d | %d | %d | %.1f%% | %.1f%% | %.1f%% | %.1f |\n",
                k_batches[i].name, stats[i].pages, stats[i].layout_a, stats[i].blanks,
                stats[i].rows, 100.0 * stats[i].one_mark / r, 100.0 * stats[i].multi_mark / r,
                100.0 * stats[i].zero_mark / r, msp);
    }
    fclose(fp);
}

int main(int argc, char **argv) {
    const char *examples_dir = "examples";
    const char *out_md = "benchmark/REPORT.md";
    const char *pred_csv = NULL;
    int dpi = 150;
    bool do_snap = true, do_adaptive = true;
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--examples-dir") == 0 && i + 1 < argc) examples_dir = argv[++i];
        else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) out_md = argv[++i];
        else if (strcmp(argv[i], "--pred-csv") == 0 && i + 1 < argc) pred_csv = argv[++i];
        else if (strcmp(argv[i], "--dpi") == 0 && i + 1 < argc) dpi = atoi(argv[++i]);
        else if (strcmp(argv[i], "--no-snap") == 0) do_snap = false;
        else if (strcmp(argv[i], "--fixed-bg") == 0) do_adaptive = false;
    }
    FILE *pred_fp = NULL;
    if (pred_csv) {
        pred_fp = se_fopen_utf8(pred_csv, "wb");
        if (!pred_fp) return 2;
        fputs("ID,Cohort,Semester,B1_1,B2_1,B3_1,B4_1", pred_fp);
        for (int i = 1; i <= 7; ++i) fprintf(pred_fp, ",B5_%d", i);
        for (int i = 1; i <= 6; ++i) fprintf(pred_fp, ",B6_%d", i);
        for (int i = 1; i <= 5; ++i) fprintf(pred_fp, ",B7_%d", i);
        for (int i = 1; i <= 3; ++i) fprintf(pred_fp, ",B8_%d", i);
        for (int i = 1; i <= 8; ++i) fprintf(pred_fp, ",B9_%d", i);
        for (int i = 1; i <= 18; ++i) fprintf(pred_fp, ",B10_%d", i);
        fputc('\n', pred_fp);
    }
    batch_stats_t stats[3];
    int next_id = 1;
    for (int i = 0; i < 3; ++i) {
        char pdf[512];
        if (se_path_join(pdf, sizeof(pdf), examples_dir, k_batches[i].filename) != SE_OK) return 2;
        if (!se_path_exists(pdf)) { if (pred_fp) fclose(pred_fp); return 77; }
        se_status_t st = run_batch(pdf, &k_batches[i], dpi, do_snap, do_adaptive,
                                   &stats[i], pred_fp, &next_id);
        if (st != SE_OK) {
            fprintf(stderr, "error: batch %s failed: %s\n", k_batches[i].name, se_status_str(st));
            if (pred_fp) fclose(pred_fp);
            return 1;
        }
    }
    if (pred_fp) fclose(pred_fp);
    write_report(out_md, stats);
    return 0;
}
