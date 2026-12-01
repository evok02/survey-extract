#include "survey_extract/pipeline.h"
#include "survey_extract/platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

se_status_t se_extract_scanned_form(const char *path, se_doc_kind_t kind,
                                    const se_template_t *tpl, const se_config_t *cfg,
                                    se_form_result_t *out) {
    if (!path || !tpl || !cfg || !out) return SE_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));
    base_id(path, out->respondent_id, sizeof(out->respondent_id));
    snprintf(out->source_file, sizeof(out->source_file), "%s", path);
    out->doc_kind = kind;

    size_t total_q = 0;
    for (size_t p = 0; p < tpl->page_count; ++p) total_q += tpl->pages[p].question_count;
    out->answers = calloc(total_q ? total_q : 1, sizeof(se_answer_record_t));
    if (!out->answers) return SE_ERR_NOMEM;

    const char *rdir = cfg->review_dir[0] ? cfg->review_dir : cfg->out_path;
    size_t ai = 0;
    for (size_t p = 0; p < tpl->page_count; ++p) {
        const se_page_template_t *pg = &tpl->pages[p];
        se_image_t raw = {0}, rot = {0}, lit = {0}, proc = {0};
        se_status_t st = se_ingest_render_page(path, pg->index, cfg->dpi, &raw);
        if (st != SE_OK) { se_form_result_free(out); return st; }

        const se_image_t *cur = &raw;
        if (cfg->rotate == SE_ROTATE_90 || cfg->rotate == SE_ROTATE_180 || cfg->rotate == SE_ROTATE_270) {
            if (se_preprocess_rotate_90(cur, (int)cfg->rotate, &rot) == SE_OK) cur = &rot;
        }
        se_quality_t qual = {100.0, 1.0, true};
        se_ingest_quality_check(cur, &qual);
        if (kind == SE_DOC_PHOTO_IMAGE && se_preprocess_normalize_lighting(cur, &lit) == SE_OK) {
            cur = &lit;
        }
        if (cfg->deskew) {
            double ang = 0.0;
            if (se_preprocess_deskew(cur, &proc, &ang) == SE_OK) cur = &proc;
        }

        for (size_t qi = 0; qi < pg->question_count; ++qi) {
            se_question_def_t q = pg->questions[qi];
            se_option_def_t *sopts = NULL;
            if (q.option_count > 0) {
                sopts = malloc(q.option_count * sizeof(se_option_def_t));
                if (!sopts) {
                    se_image_free(&raw); se_image_free(&rot); se_image_free(&lit);
                    se_image_free(&proc); se_form_result_free(out); return SE_ERR_NOMEM;
                }
                for (size_t oi = 0; oi < q.option_count; ++oi) {
                    sopts[oi] = q.options[oi];
                    sopts[oi].region = scale_box(q.options[oi].region, pg->width, pg->height,
                                                 cur->width, cur->height);
                }
                q.options = sopts;
            }
            q.open_region = scale_box(q.open_region, pg->width, pg->height, cur->width, cur->height);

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
                se_image_free(&raw); se_image_free(&rot); se_image_free(&lit);
                se_image_free(&proc); se_form_result_free(out); return st;
            }
            if (!qual.acceptable) {
                rec->confidence *= 0.65;
                rec->needs_review = true;
            }
            snprintf(rec->respondent_id, sizeof(rec->respondent_id), "%s", out->respondent_id);
            snprintf(rec->source_file, sizeof(rec->source_file), "%s", path);
            rec->page = pg->index + 1;
            if (rec->needs_review && !rec->provenance.crop_path[0] && rdir && rdir[0] &&
                rec->provenance.bbox.w > 0 && rec->provenance.bbox.h > 0) {
                se_review_save_crop(cur, rec->provenance.bbox, rdir, out->respondent_id,
                                    rec->question_id, rec->provenance.crop_path,
                                    sizeof(rec->provenance.crop_path));
            }
        }
        se_image_free(&raw);
        se_image_free(&rot);
        se_image_free(&lit);
        se_image_free(&proc);
    }
    out->answer_count = ai;
    out->ok = true;
    return SE_OK;
}
