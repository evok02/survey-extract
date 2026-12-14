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
                            int r, int *marks_out, double *conf_out, bool *strike_out) {
    int nc = g->cols_per_row[r], best_c = -1, raw_marks = 0, clean_marks = 0;
    double best_eff = -1.0, second_eff = 0.0;
    bool any_strike = false;
    se_omr_score_t scs[5];
    for (int c = 0; c < nc; ++c) {
        memset(&scs[c], 0, sizeof(scs[c]));
        if (se_omr_score_box_adaptive(img, g->cells[r][c], bg, &scs[c]) != SE_OK) continue;
        if (scs[c].marked) raw_marks++;
        if (scs[c].struck_through) any_strike = true;
        if (scs[c].marked && !scs[c].struck_through) clean_marks++;
    }
    for (int c = 0; c < nc; ++c) {
        bool downweight = scs[c].struck_through && raw_marks > 1;
        double eff = downweight ? scs[c].fill_ratio * 0.35 : scs[c].fill_ratio;
        if (eff > best_eff) {
            if (best_eff >= 0.0) second_eff = best_eff;
            best_eff = eff;
            best_c = c;
        } else if (eff > second_eff) {
            second_eff = eff;
        }
    }
    int eff_marks = (raw_marks == 1) ? 1 : clean_marks;
    if (marks_out) *marks_out = eff_marks;
    if (strike_out) *strike_out = any_strike;
    if (conf_out) {
        double margin = best_eff > second_eff ? best_eff - second_eff : 0.0;
        double c = margin / 0.14;
        if (c > 1.0) c = 1.0;
        if (raw_marks != 1) c = c < 0.50 ? c : 0.50;
        if (any_strike) c *= 0.45;
        *conf_out = c;
    }
    bool clear_faint = (eff_marks == 0 && best_eff >= 0.08 && best_eff > second_eff * 2.5);
    return ((eff_marks > 0 || clear_faint) && best_c >= 0) ? (nc - best_c) : -1;
}

typedef struct {
    se_answer_record_t *items;
    size_t count, cap;
} review_buf_t;

static void review_push(review_buf_t *rb, const se_answer_record_t *rec) {
    if (!rb) return;
    if (rb->count >= rb->cap) {
        size_t ncap = rb->cap ? rb->cap * 2 : 128;
        se_answer_record_t *tmp = realloc(rb->items, ncap * sizeof(se_answer_record_t));
        if (!tmp) return;
        rb->items = tmp;
        rb->cap = ncap;
    }
    rb->items[rb->count++] = *rec;
}

static void likert_qid(int r, char *out, size_t cap) {
    if (r < 18) snprintf(out, cap, "B10_%d", 18 - r);
    else if (r < 26) snprintf(out, cap, "B9_%d", 8 - (r - 18));
    else snprintf(out, cap, "B8_%d", 3 - (r - 26));
}

static void add_ans(se_form_result_t *f, size_t *idx, const char *qid, const char *val,
                    int page, double conf, bool rev, const char *raw) {
    se_answer_record_t *a = &f->answers[(*idx)++];
    snprintf(a->respondent_id, sizeof(a->respondent_id), "%s", f->respondent_id);
    snprintf(a->source_file, sizeof(a->source_file), "%.259s", f->source_file);
    snprintf(a->question_id, sizeof(a->question_id), "%s", qid);
    snprintf(a->value, sizeof(a->value), "%s", val ? val : "");
    snprintf(a->raw, sizeof(a->raw), "%s", raw ? raw : "omr");
    snprintf(a->provenance.method, sizeof(a->provenance.method), "omr");
    a->page = page;
    a->confidence = conf;
    a->needs_review = rev;
}

static se_status_t run_batch(const char *pdf_path, const batch_spec_t *spec, int dpi,
                             bool do_snap, bool do_adaptive, const char *review_dir,
                             review_buf_t *rev_buf, se_form_result_t *forms_out,
                             size_t *forms_cnt, batch_stats_t *st_out,
                             FILE *pred_fp, int *next_id) {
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
                int rid = (*next_id)++;
                char resp_id[64];
                snprintf(resp_id, sizeof(resp_id), "%s_%03d", spec->name, rid);
                uint8_t bg = do_adaptive ? se_omr_estimate_page_bg(&img) : 245;
                int vals[29];
                for (int r = 0; r < 29; ++r) {
                    int m = 0;
                    double conf = 1.0;
                    bool strike = false;
                    vals[r] = score_likert_row(&img, bg, &snapped, r, &m, &conf, &strike);
                    st_out->rows++;
                    if (m == 1) st_out->one_mark++;
                    else if (m > 1) st_out->multi_mark++;
                    else st_out->zero_mark++;
                    if (review_dir && (m != 1 || strike || conf < 0.85)) {
                        se_answer_record_t rec;
                        memset(&rec, 0, sizeof(rec));
                        snprintf(rec.respondent_id, sizeof(rec.respondent_id), "%s", resp_id);
                        snprintf(rec.source_file, sizeof(rec.source_file), "%.259s", pdf_path);
                        rec.page = p + 1;
                        likert_qid(r, rec.question_id, sizeof(rec.question_id));
                        if (vals[r] > 0) snprintf(rec.value, sizeof(rec.value), "%d", vals[r]);
                        snprintf(rec.raw, sizeof(rec.raw), "marks=%d%s", m, strike ? ";strike" : "");
                        rec.confidence = conf;
                        rec.needs_review = true;
                        snprintf(rec.provenance.method, sizeof(rec.provenance.method), "omr");
                        int nc = snapped.cols_per_row[r];
                        se_rect_t b0 = snapped.cells[r][0], b1 = snapped.cells[r][nc - 1];
                        se_rect_t strip = {b0.x - 8, b0.y - 6, (b1.x + b1.w) - b0.x + 16, b0.h + 12};
                        rec.provenance.bbox = strip;
                        se_review_save_crop(&img, strip, review_dir, resp_id, rec.question_id,
                                            rec.provenance.crop_path, sizeof(rec.provenance.crop_path));
                        review_push(rev_buf, &rec);
                    }
                }
                if (review_dir) {
                    se_answer_record_t orec;
                    memset(&orec, 0, sizeof(orec));
                    snprintf(orec.respondent_id, sizeof(orec.respondent_id), "%s", resp_id);
                    snprintf(orec.source_file, sizeof(orec.source_file), "%.259s", pdf_path);
                    orec.page = p + 1;
                    snprintf(orec.question_id, sizeof(orec.question_id), "B11_8T");
                    orec.type = SE_QTYPE_OPEN_TEXT;
                    orec.confidence = 0.0;
                    orec.needs_review = true;
                    snprintf(orec.provenance.method, sizeof(orec.provenance.method), "crop");
                    se_layout_crop_b11_open_text(&img, review_dir, resp_id,
                                                 orec.provenance.crop_path,
                                                 sizeof(orec.provenance.crop_path));
                    snprintf(orec.raw, sizeof(orec.raw), "open_text_crop");
                    review_push(rev_buf, &orec);
                }
                if (pred_fp || forms_out) {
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
                            if (review_dir && flb.valid_demo) {
                                const char *dv[4] = {fa.b1, fa.b2, fa.b3, fa.b4};
                                const char *dq[4] = {"B1_1", "B2_1", "B3_1", "B4_1"};
                                se_rect_t dr[4] = {
                                    {flb.b1[0].x - 6, flb.b1[0].y - 6, flb.b1[3].x - flb.b1[0].x + 32, 28},
                                    {flb.b2[0].x - 6, flb.b2[0].y - 6, flb.b2[3].x - flb.b2[0].x + 32, 28},
                                    {flb.b3[0].x - 6, flb.b3[0].y - 6, flb.b3[1].x - flb.b3[0].x + 32, 28},
                                    {flb.b4[0].x - 6, flb.b4[0].y - 6, flb.b4[1].x - flb.b4[0].x + 32, 28}
                                };
                                for (int d = 0; d < 4; ++d) {
                                    if (dv[d][0]) continue;
                                    se_answer_record_t frec;
                                    memset(&frec, 0, sizeof(frec));
                                    snprintf(frec.respondent_id, sizeof(frec.respondent_id), "%s", resp_id);
                                    snprintf(frec.source_file, sizeof(frec.source_file), "%.259s", pdf_path);
                                    frec.page = p;
                                    snprintf(frec.question_id, sizeof(frec.question_id), "%s", dq[d]);
                                    snprintf(frec.raw, sizeof(frec.raw), "front_blank");
                                    snprintf(frec.provenance.method, sizeof(frec.provenance.method), "omr");
                                    frec.confidence = 0.25; frec.needs_review = true;
                                    se_review_save_crop(&fimg, dr[d], review_dir, resp_id, dq[d],
                                                        frec.provenance.crop_path, sizeof(frec.provenance.crop_path));
                                    review_push(rev_buf, &frec);
                                }
                            }
                            se_box_list_free(&fbx);
                            se_image_free(&fimg);
                        }
                    }
                    if (forms_out && forms_cnt && *forms_cnt < 128) {
                        se_form_result_t *fr = &forms_out[(*forms_cnt)++];
                        memset(fr, 0, sizeof(*fr));
                        snprintf(fr->respondent_id, sizeof(fr->respondent_id), "%s", resp_id);
                        snprintf(fr->source_file, sizeof(fr->source_file), "%.259s", pdf_path);
                        fr->doc_kind = SE_DOC_SCANNED_PDF;
                        fr->answers = calloc(51, sizeof(se_answer_record_t));
                        fr->ok = (fr->answers != NULL);
                        if (fr->answers) {
                            size_t ai = 0; char qn[16], vb[16];
                            add_ans(fr, &ai, "B1_1", fa.b1, p, fa.b1[0] ? 0.95 : 0.25, !fa.b1[0], "demo");
                            add_ans(fr, &ai, "B2_1", fa.b2, p, fa.b2[0] ? 0.95 : 0.25, !fa.b2[0], "demo");
                            add_ans(fr, &ai, "B3_1", fa.b3, p, fa.b3[0] ? 0.95 : 0.25, !fa.b3[0], "demo");
                            add_ans(fr, &ai, "B4_1", fa.b4, p, fa.b4[0] ? 0.95 : 0.25, !fa.b4[0], "demo");
                            for (int k = 0; k < 7; ++k) {
                                snprintf(qn, sizeof(qn), "B5_%d", k + 1);
                                snprintf(vb, sizeof(vb), "%d", fa.b5[k]);
                                add_ans(fr, &ai, qn, vb, p, 0.98, false, "omr");
                            }
                            for (int k = 0; k < 6; ++k) {
                                snprintf(qn, sizeof(qn), "B6_%d", k + 1);
                                if (fa.b6[k] > 0) snprintf(vb, sizeof(vb), "%d", fa.b6[k]); else vb[0] = '\0';
                                add_ans(fr, &ai, qn, vb, p, fa.b6[k] > 0 ? 0.95 : 0.25, fa.b6[k] <= 0, "omr");
                            }
                            for (int k = 0; k < 5; ++k) {
                                snprintf(qn, sizeof(qn), "B7_%d", k + 1);
                                if (fa.b7[k] > 0) snprintf(vb, sizeof(vb), "%d", fa.b7[k]); else vb[0] = '\0';
                                add_ans(fr, &ai, qn, vb, p, 0.95, false, "omr");
                            }
                            for (int i = 0; i < 3; ++i) {
                                snprintf(qn, sizeof(qn), "B8_%d", i + 1);
                                if (vals[28 - i] > 0) snprintf(vb, sizeof(vb), "%d", vals[28 - i]); else vb[0] = '\0';
                                add_ans(fr, &ai, qn, vb, p + 1, vals[28 - i] > 0 ? 0.96 : 0.25, vals[28 - i] <= 0, "omr");
                            }
                            for (int i = 0; i < 8; ++i) {
                                snprintf(qn, sizeof(qn), "B9_%d", i + 1);
                                if (vals[25 - i] > 0) snprintf(vb, sizeof(vb), "%d", vals[25 - i]); else vb[0] = '\0';
                                add_ans(fr, &ai, qn, vb, p + 1, vals[25 - i] > 0 ? 0.96 : 0.25, vals[25 - i] <= 0, "omr");
                            }
                            for (int i = 0; i < 18; ++i) {
                                snprintf(qn, sizeof(qn), "B10_%d", i + 1);
                                if (vals[17 - i] > 0) snprintf(vb, sizeof(vb), "%d", vals[17 - i]); else vb[0] = '\0';
                                add_ans(fr, &ai, qn, vb, p + 1, vals[17 - i] > 0 ? 0.96 : 0.25, vals[17 - i] <= 0, "omr");
                            }
                            fr->answer_count = ai;
                        }
                    }
                    if (pred_fp) {
                        fprintf(pred_fp, "%d,%d,%d,%s,%s,%s,%s", rid,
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
    const char *pred_csv = NULL, *out_json = NULL, *out_xlsx = NULL, *review_dir = NULL;
    int dpi = 150;
    bool do_snap = true, do_adaptive = true;
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--examples-dir") == 0 && i + 1 < argc) examples_dir = argv[++i];
        else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) out_md = argv[++i];
        else if (strcmp(argv[i], "--pred-csv") == 0 && i + 1 < argc) pred_csv = argv[++i];
        else if (strcmp(argv[i], "--out-json") == 0 && i + 1 < argc) out_json = argv[++i];
        else if (strcmp(argv[i], "--out-xlsx") == 0 && i + 1 < argc) out_xlsx = argv[++i];
        else if (strcmp(argv[i], "--review-dir") == 0 && i + 1 < argc) review_dir = argv[++i];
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
    review_buf_t rev = {0};
    se_form_result_t *forms = (out_json || out_xlsx) ? calloc(128, sizeof(se_form_result_t)) : NULL;
    size_t forms_cnt = 0;
    int next_id = 1;
    for (int i = 0; i < 3; ++i) {
        char pdf[512];
        if (se_path_join(pdf, sizeof(pdf), examples_dir, k_batches[i].filename) != SE_OK) return 2;
        if (!se_path_exists(pdf)) { if (pred_fp) fclose(pred_fp); free(rev.items); free(forms); return 77; }
        se_status_t st = run_batch(pdf, &k_batches[i], dpi, do_snap, do_adaptive,
                                   review_dir, &rev, forms, &forms_cnt, &stats[i], pred_fp, &next_id);
        if (st != SE_OK) {
            fprintf(stderr, "error: batch %s failed: %s\n", k_batches[i].name, se_status_str(st));
            if (pred_fp) fclose(pred_fp);
            for (size_t j = 0; j < forms_cnt; ++j) se_form_result_free(&forms[j]);
            free(forms);
            free(rev.items);
            return 1;
        }
    }
    if (pred_fp) fclose(pred_fp);
    if (out_json && forms) se_export_json(out_json, forms, forms_cnt);
    if (out_xlsx && forms) se_export_xlsx(out_xlsx, forms, forms_cnt);
    for (size_t j = 0; j < forms_cnt; ++j) se_form_result_free(&forms[j]);
    free(forms);
    if (review_dir) {
        se_form_result_t wrap;
        memset(&wrap, 0, sizeof(wrap));
        wrap.answers = rev.items;
        wrap.answer_count = rev.count;
        char rp[512];
        se_mkdir_p(review_dir);
        if (se_path_join(rp, sizeof(rp), review_dir, "review.json") == SE_OK)
            se_review_write_sidecar(rp, &wrap, 1);
        if (se_path_join(rp, sizeof(rp), review_dir, "review.html") == SE_OK)
            se_review_write_html(rp, &wrap, 1);
        if (se_path_join(rp, sizeof(rp), review_dir, "review.md") == SE_OK)
            se_review_write_md(rp, &wrap, 1);
        printf("Wrote %zu review items to %s\n", rev.count, review_dir);
    }
    free(rev.items);
    write_report(out_md, stats);
    return 0;
}
