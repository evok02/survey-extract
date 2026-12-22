#include "survey_extract/pipeline.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static double clamp01(double v) {
    return v < 0.0 ? 0.0 : (v > 1.0 ? 1.0 : v);
}

static se_rect_t question_union_bbox(const se_image_t *img, const se_question_def_t *q) {
    int x0 = img->width, y0 = img->height, x1 = 0, y1 = 0;
    bool has = false;
    for (size_t i = 0; i < q->option_count; ++i) {
        se_rect_t r = q->options[i].region;
        if (r.w <= 0 || r.h <= 0) continue;
        if (!has || r.x < x0) x0 = r.x;
        if (!has || r.y < y0) y0 = r.y;
        if (!has || r.x + r.w > x1) x1 = r.x + r.w;
        if (!has || r.y + r.h > y1) y1 = r.y + r.h;
        has = true;
    }
    if (q->text_region.w > 0 && q->text_region.h > 0) {
        se_rect_t r = q->text_region;
        if (!has || r.x < x0) x0 = r.x;
        if (!has || r.y < y0) y0 = r.y;
        if (!has || r.x + r.w > x1) x1 = r.x + r.w;
        if (!has || r.y + r.h > y1) y1 = r.y + r.h;
        has = true;
    }
    if (!has) return (se_rect_t){0, 0, 0, 0};
    int pad = 10;
    x0 = x0 - pad < 0 ? 0 : x0 - pad;
    y0 = y0 - pad < 0 ? 0 : y0 - pad;
    x1 = x1 + pad > img->width ? img->width : x1 + pad;
    y1 = y1 + pad > img->height ? img->height : y1 + pad;
    return (se_rect_t){x0, y0, x1 - x0, y1 - y0};
}

/* Scores all options in a single-choice question, applies margin/strike penalties, and sets union bbox. */
se_status_t se_interpret_single_choice(const se_image_t *img, const se_question_def_t *q,
                                       double threshold, se_answer_record_t *out) {
    if (!img || !q || !out || q->option_count == 0) return SE_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));
    snprintf(out->question_id, sizeof(out->question_id), "%s", q->id);
    out->type = SE_QTYPE_SINGLE_CHOICE;
    snprintf(out->provenance.method, sizeof(out->provenance.method), "omr");

    se_omr_score_t *scores = calloc(q->option_count, sizeof(se_omr_score_t));
    if (!scores) return SE_ERR_NOMEM;

    size_t best_idx = 0;
    double best_fill = -1.0, second_fill = 0.0;
    int marked_cnt = 0;
    bool any_struck = false;
    uint8_t bg = se_omr_estimate_page_bg(img);
    for (size_t i = 0; i < q->option_count; ++i) {
        se_status_t st = se_omr_score_box_adaptive(img, q->options[i].region, bg, &scores[i]);
        if (st != SE_OK) { free(scores); return st; }
        if (scores[i].marked) marked_cnt++;
        if (scores[i].struck_through) any_struck = true;
    }
    for (size_t i = 0; i < q->option_count; ++i) {
        bool downweight = scores[i].struck_through && marked_cnt > 1;
        double eff = downweight ? scores[i].fill_ratio * 0.4 : scores[i].fill_ratio;
        if (eff > best_fill) {
            if (best_fill >= 0.0) second_fill = best_fill;
            best_fill = eff;
            best_idx = i;
        } else if (eff > second_fill) {
            second_fill = eff;
        }
    }

    se_omr_score_t best = scores[best_idx];
    double margin = best_fill - second_fill;
    if (margin < 0.0) margin = 0.0;

    bool faint_hit = (marked_cnt == 0 && best_fill >= 0.08 && best_fill > second_fill * 2.5);
    out->provenance.bbox = question_union_bbox(img, q);
    if (marked_cnt == 0 && !faint_hit) {
        out->value[0] = '\0';
        out->confidence = 0.20;
        out->needs_review = true;
    } else {
        snprintf(out->value, sizeof(out->value), "%s", q->options[best_idx].value);
        double m_conf = clamp01(margin / 0.14);
        double conf = m_conf * best.confidence;
        if (marked_cnt == 0) conf *= 0.65;
        if (marked_cnt > 1) conf = conf < 0.55 ? conf : 0.55;
        if (best.struck_through || any_struck) conf *= 0.45;
        out->confidence = clamp01(conf);
        out->needs_review = (out->confidence < threshold) || (marked_cnt != 1) || any_struck;
    }
    snprintf(out->raw, sizeof(out->raw), "fill=%.3f;margin=%.3f;marks=%d%s",
             best.fill_ratio, margin, marked_cnt, any_struck ? ";strike" : "");
    free(scores);
    return SE_OK;
}

/* Scores each multi-choice checkbox independently, emitting ';'-joined values or "0" if unmarked. */
se_status_t se_interpret_multi_choice(const se_image_t *img, const se_question_def_t *q,
                                      double threshold, se_answer_record_t *out) {
    if (!img || !q || !out || q->option_count == 0) return SE_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));
    snprintf(out->question_id, sizeof(out->question_id), "%s", q->id);
    out->type = SE_QTYPE_MULTI_CHOICE;
    snprintf(out->provenance.method, sizeof(out->provenance.method), "omr");

    int hits = 0;
    bool any_struck = false;
    double min_conf = 1.0;
    uint8_t bg = se_omr_estimate_page_bg(img);
    for (size_t i = 0; i < q->option_count; ++i) {
        se_omr_score_t sc;
        se_status_t st = se_omr_score_box_adaptive(img, q->options[i].region, bg, &sc);
        if (st != SE_OK) return st;
        if (sc.struck_through) { any_struck = true; min_conf *= 0.4; continue; }
        double dist = fabs(sc.fill_ratio - 0.14);
        double c = clamp01(0.55 + dist / 0.12);
        if (c < min_conf) min_conf = c;
        if (sc.marked) {
            if (hits > 0 && strlen(out->value) + 2 < sizeof(out->value)) strcat(out->value, ";");
            strncat(out->value, q->options[i].value, sizeof(out->value) - strlen(out->value) - 1);
            hits++;
        }
    }
    if (hits == 0) {
        snprintf(out->value, sizeof(out->value), "0");
    }
    out->provenance.bbox = question_union_bbox(img, q);
    out->confidence = clamp01(min_conf);
    out->needs_review = (out->confidence < threshold) || any_struck;
    snprintf(out->raw, sizeof(out->raw), "marks=%d%s", hits, any_struck ? ";strike" : "");
    return SE_OK;
}

/* Crops an open-text region into review_dir and flags the record for human transcription. */
se_status_t se_interpret_open_text(const se_image_t *img, const se_question_def_t *q,
                                   const char *review_dir, const char *respondent_id,
                                   se_answer_record_t *out) {
    if (!img || !q || !out) return SE_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));
    snprintf(out->question_id, sizeof(out->question_id), "%s", q->id);
    if (respondent_id) snprintf(out->respondent_id, sizeof(out->respondent_id), "%s", respondent_id);
    out->type = SE_QTYPE_OPEN_TEXT;
    out->confidence = 0.0;
    out->needs_review = true;
    out->provenance.bbox = q->open_region;
    snprintf(out->provenance.method, sizeof(out->provenance.method), "crop");
    if (review_dir && review_dir[0] && respondent_id && respondent_id[0]) {
        se_status_t st = se_review_save_crop(img, q->open_region, review_dir, respondent_id,
                                             q->id, out->provenance.crop_path,
                                             sizeof(out->provenance.crop_path));
        if (st == SE_OK) {
            snprintf(out->raw, sizeof(out->raw), "crop=%.118s", out->provenance.crop_path);
            return SE_OK;
        }
    }
    snprintf(out->raw, sizeof(out->raw), "open_text_flagged");
    return SE_OK;
}
