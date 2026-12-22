#include "survey_extract/layout.h"
#include "survey_extract/pipeline.h"
#include "survey_extract/platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int cmp_int_scan(const void *a, const void *b) {
    return *(const int *)a - *(const int *)b;
}

static void estimate_template_shift(const se_page_template_t *pg, int iw, int ih,
                                    const se_box_list_t *pb, int *dx_out, int *dy_out) {
    *dx_out = 0;
    *dy_out = 0;
    if (!pg || !pb || pb->count == 0) return;
    int search = iw / 32;
    if (search < 24) search = 24;
    int dxs[256], dys[256];
    size_t nd = 0;
    for (size_t qi = 0; qi < pg->question_count && nd < 256; ++qi) {
        const se_question_def_t *q = &pg->questions[qi];
        for (size_t oi = 0; oi < q->option_count && nd < 256; ++oi) {
            se_rect_t b = q->options[oi].region;
            if (pg->width > 0 && pg->height > 0 && (pg->width != iw || pg->height != ih)) {
                b = (se_rect_t){
                    (int)((long long)b.x * iw / pg->width), (int)((long long)b.y * ih / pg->height),
                    (int)((long long)b.w * iw / pg->width), (int)((long long)b.h * ih / pg->height)
                };
            }
            int best_d2 = search * search + 1, bdx = 0, bdy = 0;
            for (size_t i = 0; i < pb->count; ++i) {
                int ox = pb->boxes[i].x - b.x, oy = pb->boxes[i].y - b.y;
                if (ox < -search || ox > search || oy < -search || oy > search)
                    continue;
                if (pb->boxes[i].w < b.w * 70 / 100 || pb->boxes[i].w > b.w * 130 / 100)
                    continue;
                int d2 = ox * ox + oy * oy;
                if (d2 < best_d2) {
                    best_d2 = d2;
                    bdx = ox;
                    bdy = oy;
                }
            }
            if (best_d2 <= search * search) {
                dxs[nd] = bdx;
                dys[nd] = bdy;
                nd++; 
            }
        }
    }
    if (nd >= 2) {
        qsort(dxs, nd, sizeof(int), cmp_int_scan);
        qsort(dys, nd, sizeof(int), cmp_int_scan);
        *dx_out = dxs[nd / 2];
        *dy_out = dys[nd / 2];
    }
}

static se_rect_t snap_template_box(se_rect_t b, const se_box_list_t *pb,
                                   int dx, int dy, int snap_tol) {
    b.x += dx;
    b.y += dy;
    if (!pb || pb->count == 0) return b;
    se_rect_t chosen = b;
    int best_d2 = snap_tol * snap_tol + 1;
    for (size_t i = 0; i < pb->count; ++i) {
        int ox = pb->boxes[i].x - b.x, oy = pb->boxes[i].y - b.y;
        int d2 = ox * ox + oy * oy;
        if (d2 < best_d2 && pb->boxes[i].w >= b.w * 75 / 100 &&
            pb->boxes[i].w <= b.w * 130 / 100) {
            best_d2 = d2;
            chosen = pb->boxes[i];
        }
    }
    return chosen;
}

static void base_id(const char *path, char *out, size_t cap) {
    const char *b = path ? path : "form";
    for (const char *p = b; *p; ++p) {
        if (*p == '/' || *p == '\\') b = p + 1;
    }
    const char *dot = strrchr(b, '.');
    size_t n = (dot && dot > b) ? (size_t)(dot - b) : strlen(b);
    if (n >= cap) n = cap - 1;
    memcpy(out, b, n);
    out[n] = '\0';
}

static se_rect_t scale_box(se_rect_t r, int tw, int th, int iw, int ih) {
    if (tw <= 0 || th <= 0 || (tw == iw && th == ih)) return r;
    return (se_rect_t){
        (int)((long long)r.x * iw / tw), (int)((long long)r.y * ih / th),
        (int)((long long)r.w * iw / tw), (int)((long long)r.h * ih / th)
    };
}

static int score_page_match(const se_page_template_t *pg, int iw, int ih,
                            const se_box_list_t *pb, int *matched_out) {
    int dx = 0, dy = 0, hits = 0, total = 0;
    int snap_tol = iw / 80;
    if (snap_tol < 14) snap_tol = 14;
    estimate_template_shift(pg, iw, ih, pb, &dx, &dy);
    for (size_t qi = 0; qi < pg->question_count; ++qi) {
        const se_question_def_t *q = &pg->questions[qi];
        for (size_t oi = 0; oi < q->option_count; ++oi) {
            se_rect_t b = q->options[oi].region;
            if (pg->width > 0 && pg->height > 0 && (pg->width != iw || pg->height != ih)) {
                b = (se_rect_t){
                    (int)((long long)b.x * iw / pg->width), (int)((long long)b.y * ih / pg->height),
                    (int)((long long)b.w * iw / pg->width), (int)((long long)b.h * ih / pg->height)
                };
            }
            total++;
            b.x += dx;
            b.y += dy;
            for (size_t i = 0; i < pb->count; ++i) {
                int ox = pb->boxes[i].x - b.x, oy = pb->boxes[i].y - b.y;
                if (ox * ox + oy * oy <= snap_tol * snap_tol &&
                    pb->boxes[i].w >= b.w * 70 / 100 && pb->boxes[i].w <= b.w * 135 / 100) {
                    hits++;
                    break;
                }
            }
        }
    }
    if (matched_out) *matched_out = hits;
    return total > 0 ? (hits * 1000) / total : 0;
}

static int match_template_page(const se_image_t *img, const se_template_t *tpl) {
    se_box_list_t bx = {0};
    if (se_layout_detect_checkboxes(img, &bx) != SE_OK || bx.count == 0) {
        se_box_list_free(&bx);
        return -1;
    }
    int best_k = -1, best_score = 0;
    for (size_t k = 0; k < tpl->page_count; ++k) {
        int hits = 0;
        int sc = score_page_match(&tpl->pages[k], img->width, img->height, &bx, &hits);
        if (hits >= 2 && sc > best_score) {
            best_score = sc;
            best_k = (int)k;
        }
    }
    se_box_list_free(&bx);
    return best_k;
}

static se_status_t push_job(se_form_job_list_t *list, size_t *cap, const se_form_job_t *job) {
    if (list->count >= *cap) {
        size_t ncap = *cap ? *cap * 2 : 16;
        se_form_job_t *tmp = realloc(list->items, ncap * sizeof(se_form_job_t));
        if (!tmp) return SE_ERR_NOMEM;
        list->items = tmp;
        *cap = ncap;
    }
    list->items[list->count++] = *job;
    return SE_OK;
}

void se_form_job_list_free(se_form_job_list_t *list) {
    if (!list) return;
    for (size_t i = 0; i < list->count; ++i) {
        free(list->items[i].page_indices);
    }
    free(list->items);
    list->items = NULL;
    list->count = 0;
}

typedef struct {
    const char *path;
    const se_template_t *tpl;
    int *matched;
} batch_match_ctx_t;

static void batch_match_worker(size_t p, void *vctx) {
    batch_match_ctx_t *c = (batch_match_ctx_t *)vctx;
    se_image_t img = {0};
    c->matched[p] = -1;
    if (se_ingest_render_page(c->path, (int)p, 150, &img) == SE_OK) {
        c->matched[p] = match_template_page(&img, c->tpl);
    }
    se_image_free(&img);
}

/* Builds per-respondent jobs, auto-splitting multi-page scanned PDFs using parallel page matching. */
se_status_t se_collect_form_jobs(const char *const *files, size_t file_count,
                                 const se_template_t *tpl, const se_config_t *cfg,
                                 se_form_job_list_t *out) {
    if (!files || !tpl || !cfg || !out) return SE_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));
    size_t cap = 0;

    for (size_t fi = 0; fi < file_count; ++fi) {
        const char *path = files[fi];
        se_doc_info_t info = {0};
        se_doc_kind_t kind = SE_DOC_UNKNOWN;
        if (se_ingest_probe(path, &info) == SE_OK) {
            kind = se_classify_document(path, &info);
        }
        char stem[64];
        base_id(path, stem, sizeof(stem));

        if (kind == SE_DOC_SCANNED_PDF &&
            tpl->page_count > 0 && (size_t)info.page_count > tpl->page_count) {
            size_t P = tpl->page_count;
            size_t N = (size_t)info.page_count;
            int *matched = NULL;
            if (P > 1) {
                matched = malloc(N * sizeof(int));
                if (!matched) { se_form_job_list_free(out); return SE_ERR_NOMEM; }
                batch_match_ctx_t mctx = {path, tpl, matched};
                se_parallel_for(N, cfg->jobs, batch_match_worker, &mctx);
            }
            size_t form_idx = 0;
            for (size_t p = 0; p + P <= N; p += P) {
                se_form_job_t job;
                memset(&job, 0, sizeof(job));
                snprintf(job.path, sizeof(job.path), "%s", path);
                snprintf(job.respondent_id, sizeof(job.respondent_id), "%.54s_r%03zu",
                         stem, ++form_idx);
                job.kind = kind;
                job.page_count = P;
                job.page_indices = calloc(P, sizeof(int));
                if (!job.page_indices) {
                    free(matched);
                    se_form_job_list_free(out);
                    return SE_ERR_NOMEM;
                }
                bool perm_ok = (P > 1 && P <= 32);
                if (perm_ok) {
                    bool seen[32] = {false};
                    for (size_t j = 0; j < P; ++j) {
                        int k = matched[p + j];
                        if (k < 0 || (size_t)k >= P || seen[k]) {
                            perm_ok = false;
                            break;
                        }
                        seen[k] = true;
                        job.page_indices[k] = (int)(p + j);
                    }
                }
                if (!perm_ok) {
                    for (size_t j = 0; j < P; ++j)
                        job.page_indices[j] = (int)(p + j);
                }
                if (push_job(out, &cap, &job) != SE_OK) {
                    free(job.page_indices);
                    free(matched);
                    se_form_job_list_free(out);
                    return SE_ERR_NOMEM;
                }
            }
            free(matched);
        } else {
            se_form_job_t job;
            memset(&job, 0, sizeof(job));
            snprintf(job.path, sizeof(job.path), "%s", path);
            snprintf(job.respondent_id, sizeof(job.respondent_id), "%s", stem);
            job.kind = kind;
            if (push_job(out, &cap, &job) != SE_OK) {
                se_form_job_list_free(out);
                return SE_ERR_NOMEM;
            }
        }
    }
    return SE_OK;
}

/* Runs the full CV/OMR/review pipeline for one respondent across its assigned PDF/image pages. */
se_status_t se_extract_scanned_form_pages(const char *path, se_doc_kind_t kind,
                                          const se_template_t *tpl, const se_config_t *cfg,
                                          const int *page_indices, const char *respondent_id,
                                          se_form_result_t *out) {
    if (!path || !tpl || !cfg || !out) return SE_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));
    if (respondent_id && respondent_id[0]) {
        snprintf(out->respondent_id, sizeof(out->respondent_id), "%s", respondent_id);
    } else {
        base_id(path, out->respondent_id, sizeof(out->respondent_id));
    }
    snprintf(out->source_file, sizeof(out->source_file), "%s", path);
    out->doc_kind = kind;

    size_t total_q = 0;
    for (size_t p = 0; p < tpl->page_count; ++p)
        total_q += tpl->pages[p].question_count;
    out->answers = calloc(total_q ? total_q : 1, sizeof(se_answer_record_t));
    if (!out->answers) return SE_ERR_NOMEM;

    const char *rdir = cfg->review_dir[0] ? cfg->review_dir : cfg->out_path;
    size_t ai = 0;
    for (size_t p = 0; p < tpl->page_count; ++p) {
        const se_page_template_t *pg = &tpl->pages[p];
        int pdf_page = page_indices ? page_indices[p] : pg->index;
        se_image_t raw = {0}, rot = {0}, unwarp = {0}, lit = {0}, proc = {0};
        se_status_t st = se_ingest_render_page(path, pdf_page, cfg->dpi, &raw);
        if (st != SE_OK) {
            se_form_result_free(out);
            out->doc_kind = SE_DOC_UNKNOWN;
            return st;
        }

        const se_image_t *cur = &raw;
        if (cfg->rotate == SE_ROTATE_90 || cfg->rotate == SE_ROTATE_180 || cfg->rotate == SE_ROTATE_270) {
            if (se_preprocess_rotate_90(cur, (int)cfg->rotate, &rot) == SE_OK) cur = &rot;
        }
        se_quality_t qual = {100.0, 1.0, true};
        se_ingest_quality_check(cur, &qual);
        if (kind == SE_DOC_PHOTO_IMAGE) {
            se_quad_t quad;
            if (se_preprocess_find_page_quad(cur, &quad) == SE_OK) {
                double min_x = quad.x[0] < quad.x[3] ? quad.x[0] : quad.x[3];
                double max_x = quad.x[1] > quad.x[2] ? quad.x[1] : quad.x[2];
                double min_y = quad.y[0] < quad.y[1] ? quad.y[0] : quad.y[1];
                double max_y = quad.y[2] > quad.y[3] ? quad.y[2] : quad.y[3];
                double qw = max_x - min_x, qh = max_y - min_y;
                bool inset = (min_x > cur->width * 0.04 || min_y > cur->height * 0.04 ||
                              max_x < cur->width * 0.96 || max_y < cur->height * 0.96);
                if (inset && qw > cur->width * 0.4 && qh > cur->height * 0.4) {
                    int uw = pg->width > 0 ? pg->width : cur->width;
                    int uh = pg->height > 0 ? pg->height : cur->height;
                    if (se_preprocess_unwarp_quad(cur, &quad, uw, uh, &unwarp) == SE_OK) {
                        cur = &unwarp;
                    }
                }
            }
            if (se_preprocess_normalize_lighting(cur, &lit) == SE_OK) cur = &lit;
        }
        if (cfg->deskew) {
            double ang = 0.0;
            if (se_preprocess_deskew(cur, &proc, &ang) == SE_OK) cur = &proc;
        }
        se_box_list_t page_boxes = {0};
        int reg_dx = 0, reg_dy = 0;
        int snap_tol = cur->width / 100;
        if (snap_tol < 12) snap_tol = 12;
        if (cfg->use_register && se_layout_detect_checkboxes(cur, &page_boxes) == SE_OK) {
            estimate_template_shift(pg, cur->width, cur->height, &page_boxes, &reg_dx, &reg_dy);
        }

        for (size_t qi = 0; qi < pg->question_count; ++qi) {
            se_question_def_t q = pg->questions[qi];
            se_option_def_t *sopts = NULL;
            if (q.option_count > 0) {
                sopts = malloc(q.option_count * sizeof(se_option_def_t));
                if (!sopts) {
                    se_box_list_free(&page_boxes);
                    se_image_free(&raw); se_image_free(&rot); se_image_free(&unwarp);
                    se_image_free(&lit); se_image_free(&proc); se_form_result_free(out);
                    out->doc_kind = SE_DOC_UNKNOWN;
                    return SE_ERR_NOMEM;
                }
                for (size_t oi = 0; oi < q.option_count; ++oi) {
                    sopts[oi] = q.options[oi];
                    se_rect_t sb = scale_box(q.options[oi].region, pg->width, pg->height,
                                             cur->width, cur->height);
                    sopts[oi].region = cfg->use_register
                        ? snap_template_box(sb, &page_boxes, reg_dx, reg_dy, snap_tol) : sb;
                }
                q.options = sopts;
            }
            q.open_region = scale_box(q.open_region, pg->width, pg->height, cur->width, cur->height);
            if (cfg->use_register) {
                q.open_region.x += reg_dx;
                q.open_region.y += reg_dy;
            }

            se_answer_record_t *rec = &out->answers[ai++];
            if (q.type == SE_QTYPE_SINGLE_CHOICE) {
                st = se_interpret_single_choice(cur, &q, cfg->review_threshold, rec);
            } else if (q.type == SE_QTYPE_MULTI_CHOICE) {
                st = se_interpret_multi_choice(cur, &q, cfg->review_threshold, rec);
            } else {
                st = se_interpret_open_text(cur, &q, rdir, out->respondent_id, rec);
            }
            free(sopts);
            if (st != SE_OK) {
                se_box_list_free(&page_boxes);
                se_image_free(&raw); se_image_free(&rot); se_image_free(&unwarp);
                se_image_free(&lit); se_image_free(&proc); se_form_result_free(out);
                out->doc_kind = SE_DOC_UNKNOWN;
                return st;
            }
            if (!qual.acceptable) {
                rec->confidence *= 0.65;
                rec->needs_review = true;
            }
            snprintf(rec->respondent_id, sizeof(rec->respondent_id), "%s", out->respondent_id);
            snprintf(rec->source_file, sizeof(rec->source_file), "%s", path);
            rec->page = pdf_page + 1;
            if (rec->needs_review && !rec->provenance.crop_path[0] && rdir && rdir[0] &&
                rec->provenance.bbox.w > 0 && rec->provenance.bbox.h > 0) {
                se_review_save_crop(cur, rec->provenance.bbox, rdir, out->respondent_id,
                                    rec->question_id, rec->provenance.crop_path,
                                    sizeof(rec->provenance.crop_path));
            }
        }
        se_box_list_free(&page_boxes);
        se_image_free(&raw);
        se_image_free(&rot);
        se_image_free(&unwarp);
        se_image_free(&lit);
        se_image_free(&proc);
    }

    {
        size_t omr_cnt = 0, marked_cnt = 0;
        for (size_t i = 0; i < ai; ++i) {
            if (out->answers[i].type == SE_QTYPE_SINGLE_CHOICE ||
                out->answers[i].type == SE_QTYPE_MULTI_CHOICE) {
                omr_cnt++;
                if (out->answers[i].value[0] && !strstr(out->answers[i].raw, "marks=0")) {
                    marked_cnt++;
                }
            }
        }
        size_t min_marks = omr_cnt >= 8 ? 4 : 1;
        if (omr_cnt > 0 && marked_cnt < min_marks) {
            se_form_result_free(out);
            out->ok = false;
            return SE_OK;
        }
    }

    out->answer_count = ai;
    out->ok = true;
    return SE_OK;
}

se_status_t se_extract_scanned_form(const char *path, se_doc_kind_t kind,
                                    const se_template_t *tpl, const se_config_t *cfg,
                                    se_form_result_t *out) {
    return se_extract_scanned_form_pages(path, kind, tpl, cfg, NULL, NULL, out);
}
