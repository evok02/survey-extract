#include "survey_extract/layout.h"
#include "survey_extract/pipeline.h"
#include "survey_extract/platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int cmp_int_scan(const void *lhs, const void *rhs) {
    return *(const int *)lhs - *(const int *)rhs;
}

static void estimate_template_shift(const se_page_template_t *page_tpl, int img_width, int img_height,
                                    const se_box_list_t *page_boxes, int *dx_out, int *dy_out) {
    *dx_out = 0;
    *dy_out = 0;
    if (!page_tpl || !page_boxes || page_boxes->count == 0) return;
    int search = img_width / 32;
    if (search < 24) search = 24;
    int shift_xs[256], shift_ys[256];
    size_t shift_count = 0;
    for (size_t q_idx = 0; q_idx < page_tpl->question_count && shift_count < 256; ++q_idx) {
        const se_question_def_t *question = &page_tpl->questions[q_idx];
        for (size_t opt_idx = 0; opt_idx < question->option_count && shift_count < 256; ++opt_idx) {
            se_rect_t box = question->options[opt_idx].region;
            if (page_tpl->width > 0 && page_tpl->height > 0 &&
                (page_tpl->width != img_width || page_tpl->height != img_height)) {
                box = (se_rect_t){
                    (int)((long long)box.x * img_width / page_tpl->width),
                    (int)((long long)box.y * img_height / page_tpl->height),
                    (int)((long long)box.w * img_width / page_tpl->width),
                    (int)((long long)box.h * img_height / page_tpl->height)
                };
            }
            int best_dist_sq = search * search + 1, best_dx = 0, best_dy = 0;
            for (size_t i = 0; i < page_boxes->count; ++i) {
                int offset_x = page_boxes->boxes[i].x - box.x;
                int offset_y = page_boxes->boxes[i].y - box.y;
                if (offset_x < -search || offset_x > search || offset_y < -search || offset_y > search)
                    continue;
                if (page_boxes->boxes[i].w < box.w * 70 / 100 ||
                    page_boxes->boxes[i].w > box.w * 130 / 100)
                    continue;
                int dist_sq = offset_x * offset_x + offset_y * offset_y;
                if (dist_sq < best_dist_sq) {
                    best_dist_sq = dist_sq;
                    best_dx = offset_x;
                    best_dy = offset_y;
                }
            }
            if (best_dist_sq <= search * search) {
                shift_xs[shift_count] = best_dx;
                shift_ys[shift_count] = best_dy;
                shift_count++;
            }
        }
    }
    if (shift_count >= 2) {
        qsort(shift_xs, shift_count, sizeof(int), cmp_int_scan);
        qsort(shift_ys, shift_count, sizeof(int), cmp_int_scan);
        *dx_out = shift_xs[shift_count / 2];
        *dy_out = shift_ys[shift_count / 2];
    }
}

static se_rect_t snap_template_box(se_rect_t box, const se_box_list_t *page_boxes,
                                   int dx, int dy, int snap_tol) {
    box.x += dx;
    box.y += dy;
    if (!page_boxes || page_boxes->count == 0) return box;
    se_rect_t chosen = box;
    int best_dist_sq = snap_tol * snap_tol + 1;
    for (size_t i = 0; i < page_boxes->count; ++i) {
        int offset_x = page_boxes->boxes[i].x - box.x;
        int offset_y = page_boxes->boxes[i].y - box.y;
        int dist_sq = offset_x * offset_x + offset_y * offset_y;
        if (dist_sq < best_dist_sq && page_boxes->boxes[i].w >= box.w * 75 / 100 &&
            page_boxes->boxes[i].w <= box.w * 130 / 100) {
            best_dist_sq = dist_sq;
            chosen = page_boxes->boxes[i];
        }
    }
    return chosen;
}

static void base_id(const char *path, char *out, size_t cap) {
    const char *base = path ? path : "form";
    for (const char *cursor = base; *cursor; ++cursor) {
        if (*cursor == '/' || *cursor == '\\') base = cursor + 1;
    }
    const char *dot = strrchr(base, '.');
    size_t len = (dot && dot > base) ? (size_t)(dot - base) : strlen(base);
    if (len >= cap) len = cap - 1;
    memcpy(out, base, len);
    out[len] = '\0';
}

static se_rect_t scale_box(se_rect_t rect, int tpl_width, int tpl_height, int img_width, int img_height) {
    if (tpl_width <= 0 || tpl_height <= 0 || (tpl_width == img_width && tpl_height == img_height))
        return rect;
    return (se_rect_t){
        (int)((long long)rect.x * img_width / tpl_width),
        (int)((long long)rect.y * img_height / tpl_height),
        (int)((long long)rect.w * img_width / tpl_width),
        (int)((long long)rect.h * img_height / tpl_height)
    };
}

static int score_page_match(const se_page_template_t *page_tpl, int img_width, int img_height,
                            const se_box_list_t *page_boxes, int *matched_out) {
    int dx = 0, dy = 0, hits = 0, total = 0;
    int snap_tol = img_width / 80;
    if (snap_tol < 14) snap_tol = 14;
    estimate_template_shift(page_tpl, img_width, img_height, page_boxes, &dx, &dy);
    for (size_t q_idx = 0; q_idx < page_tpl->question_count; ++q_idx) {
        const se_question_def_t *question = &page_tpl->questions[q_idx];
        for (size_t opt_idx = 0; opt_idx < question->option_count; ++opt_idx) {
            se_rect_t box = question->options[opt_idx].region;
            if (page_tpl->width > 0 && page_tpl->height > 0 &&
                (page_tpl->width != img_width || page_tpl->height != img_height)) {
                box = (se_rect_t){
                    (int)((long long)box.x * img_width / page_tpl->width),
                    (int)((long long)box.y * img_height / page_tpl->height),
                    (int)((long long)box.w * img_width / page_tpl->width),
                    (int)((long long)box.h * img_height / page_tpl->height)
                };
            }
            total++;
            box.x += dx;
            box.y += dy;
            for (size_t i = 0; i < page_boxes->count; ++i) {
                int offset_x = page_boxes->boxes[i].x - box.x;
                int offset_y = page_boxes->boxes[i].y - box.y;
                if (offset_x * offset_x + offset_y * offset_y <= snap_tol * snap_tol &&
                    page_boxes->boxes[i].w >= box.w * 70 / 100 &&
                    page_boxes->boxes[i].w <= box.w * 135 / 100) {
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
    se_box_list_t boxes = {0};
    if (se_layout_detect_checkboxes(img, &boxes) != SE_OK || boxes.count == 0) {
        se_box_list_free(&boxes);
        return -1;
    }
    int best_page = -1, best_score = 0;
    for (size_t page_idx = 0; page_idx < tpl->page_count; ++page_idx) {
        int hits = 0;
        int score = score_page_match(&tpl->pages[page_idx], img->width, img->height, &boxes, &hits);
        if (hits >= 2 && score > best_score) {
            best_score = score;
            best_page = (int)page_idx;
        }
    }
    se_box_list_free(&boxes);
    return best_page;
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

static void batch_match_worker(size_t page_idx, void *vctx) {
    batch_match_ctx_t *ctx = (batch_match_ctx_t *)vctx;
    se_image_t img = {0};
    ctx->matched[page_idx] = -1;
    if (se_ingest_render_page(ctx->path, (int)page_idx, 150, &img) == SE_OK) {
        ctx->matched[page_idx] = match_template_page(&img, ctx->tpl);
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

    for (size_t file_idx = 0; file_idx < file_count; ++file_idx) {
        const char *path = files[file_idx];
        se_doc_info_t info = {0};
        se_doc_kind_t kind = SE_DOC_UNKNOWN;
        if (se_ingest_probe(path, &info) == SE_OK) {
            kind = se_classify_document(path, &info);
        }
        char stem[64];
        base_id(path, stem, sizeof(stem));

        if (kind == SE_DOC_SCANNED_PDF &&
            tpl->page_count > 0 && (size_t)info.page_count > tpl->page_count) {
            size_t tpl_pages = tpl->page_count;
            size_t doc_pages = (size_t)info.page_count;
            int *matched = NULL;
            if (tpl_pages > 1) {
                matched = malloc(doc_pages * sizeof(int));
                if (!matched) { se_form_job_list_free(out); return SE_ERR_NOMEM; }
                batch_match_ctx_t mctx = {path, tpl, matched};
                se_parallel_for(doc_pages, cfg->jobs, batch_match_worker, &mctx);
            }
            size_t form_idx = 0;
            for (size_t start_page = 0; start_page + tpl_pages <= doc_pages; start_page += tpl_pages) {
                se_form_job_t job;
                memset(&job, 0, sizeof(job));
                snprintf(job.path, sizeof(job.path), "%s", path);
                snprintf(job.respondent_id, sizeof(job.respondent_id), "%.54s_r%03zu",
                         stem, ++form_idx);
                job.kind = kind;
                job.page_count = tpl_pages;
                job.page_indices = calloc(tpl_pages, sizeof(int));
                if (!job.page_indices) {
                    free(matched);
                    se_form_job_list_free(out);
                    return SE_ERR_NOMEM;
                }
                bool perm_ok = (tpl_pages > 1 && tpl_pages <= 32);
                if (perm_ok) {
                    bool seen[32] = {false};
                    for (size_t offset = 0; offset < tpl_pages; ++offset) {
                        int matched_page = matched[start_page + offset];
                        if (matched_page < 0 || (size_t)matched_page >= tpl_pages || seen[matched_page]) {
                            perm_ok = false;
                            break;
                        }
                        seen[matched_page] = true;
                        job.page_indices[matched_page] = (int)(start_page + offset);
                    }
                }
                if (!perm_ok) {
                    for (size_t offset = 0; offset < tpl_pages; ++offset)
                        job.page_indices[offset] = (int)(start_page + offset);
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

    size_t total_questions = 0;
    for (size_t page_idx = 0; page_idx < tpl->page_count; ++page_idx)
        total_questions += tpl->pages[page_idx].question_count;
    out->answers = calloc(total_questions ? total_questions : 1, sizeof(se_answer_record_t));
    if (!out->answers) return SE_ERR_NOMEM;

    const char *review_dir = cfg->review_dir[0] ? cfg->review_dir : cfg->out_path;
    size_t answer_idx = 0;
    for (size_t page_idx = 0; page_idx < tpl->page_count; ++page_idx) {
        const se_page_template_t *page_tpl = &tpl->pages[page_idx];
        int pdf_page = page_indices ? page_indices[page_idx] : page_tpl->index;
        se_image_t raw = {0}, rot = {0}, unwarp = {0}, lit = {0}, proc = {0};
        se_status_t status = se_ingest_render_page(path, pdf_page, cfg->dpi, &raw);
        if (status != SE_OK) {
            se_form_result_free(out);
            out->doc_kind = SE_DOC_UNKNOWN;
            return status;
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
                double quad_w = max_x - min_x, quad_h = max_y - min_y;
                bool inset = (min_x > cur->width * 0.04 || min_y > cur->height * 0.04 ||
                              max_x < cur->width * 0.96 || max_y < cur->height * 0.96);
                if (inset && quad_w > cur->width * 0.4 && quad_h > cur->height * 0.4) {
                    int target_w = page_tpl->width > 0 ? page_tpl->width : cur->width;
                    int target_h = page_tpl->height > 0 ? page_tpl->height : cur->height;
                    if (se_preprocess_unwarp_quad(cur, &quad, target_w, target_h, &unwarp) == SE_OK) {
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
            estimate_template_shift(page_tpl, cur->width, cur->height, &page_boxes, &reg_dx, &reg_dy);
        }

        for (size_t q_idx = 0; q_idx < page_tpl->question_count; ++q_idx) {
            se_question_def_t question = page_tpl->questions[q_idx];
            se_option_def_t *scaled_opts = NULL;
            if (question.option_count > 0) {
                scaled_opts = malloc(question.option_count * sizeof(se_option_def_t));
                if (!scaled_opts) {
                    se_box_list_free(&page_boxes);
                    se_image_free(&raw); se_image_free(&rot); se_image_free(&unwarp);
                    se_image_free(&lit); se_image_free(&proc); se_form_result_free(out);
                    out->doc_kind = SE_DOC_UNKNOWN;
                    return SE_ERR_NOMEM;
                }
                for (size_t opt_idx = 0; opt_idx < question.option_count; ++opt_idx) {
                    scaled_opts[opt_idx] = question.options[opt_idx];
                    se_rect_t scaled_box = scale_box(question.options[opt_idx].region,
                                                     page_tpl->width, page_tpl->height,
                                                     cur->width, cur->height);
                    scaled_opts[opt_idx].region = cfg->use_register
                        ? snap_template_box(scaled_box, &page_boxes, reg_dx, reg_dy, snap_tol)
                        : scaled_box;
                }
                question.options = scaled_opts;
            }
            question.open_region = scale_box(question.open_region, page_tpl->width, page_tpl->height,
                                             cur->width, cur->height);
            if (cfg->use_register) {
                question.open_region.x += reg_dx;
                question.open_region.y += reg_dy;
            }

            se_answer_record_t *rec = &out->answers[answer_idx++];
            if (question.type == SE_QTYPE_SINGLE_CHOICE) {
                status = se_interpret_single_choice(cur, &question, cfg->review_threshold, rec);
            } else if (question.type == SE_QTYPE_MULTI_CHOICE) {
                status = se_interpret_multi_choice(cur, &question, cfg->review_threshold, rec);
            } else {
                status = se_interpret_open_text(cur, &question, review_dir, out->respondent_id, rec);
            }
            free(scaled_opts);
            if (status != SE_OK) {
                se_box_list_free(&page_boxes);
                se_image_free(&raw); se_image_free(&rot); se_image_free(&unwarp);
                se_image_free(&lit); se_image_free(&proc); se_form_result_free(out);
                out->doc_kind = SE_DOC_UNKNOWN;
                return status;
            }
            if (!qual.acceptable) {
                rec->confidence *= 0.65;
                rec->needs_review = true;
            }
            snprintf(rec->respondent_id, sizeof(rec->respondent_id), "%s", out->respondent_id);
            snprintf(rec->source_file, sizeof(rec->source_file), "%s", path);
            rec->page = pdf_page + 1;
            if (rec->needs_review && !rec->provenance.crop_path[0] && review_dir && review_dir[0] &&
                rec->provenance.bbox.w > 0 && rec->provenance.bbox.h > 0) {
                se_review_save_crop(cur, rec->provenance.bbox, review_dir, out->respondent_id,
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
        for (size_t i = 0; i < answer_idx; ++i) {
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

    out->answer_count = answer_idx;
    out->ok = true;
    return SE_OK;
}

se_status_t se_extract_scanned_form(const char *path, se_doc_kind_t kind,
                                    const se_template_t *tpl, const se_config_t *cfg,
                                    se_form_result_t *out) {
    return se_extract_scanned_form_pages(path, kind, tpl, cfg, NULL, NULL, out);
}
