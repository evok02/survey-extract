#include "survey_extract/pipeline.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static double clamp01(double val) {
    return val < 0.0 ? 0.0 : (val > 1.0 ? 1.0 : val);
}

static se_rect_t question_union_bbox(const se_image_t *img, const se_question_def_t *question) {
    int min_x = img->width, min_y = img->height, max_x = 0, max_y = 0;
    bool has = false;
    for (size_t i = 0; i < question->option_count; ++i) {
        se_rect_t rect = question->options[i].region;
        if (rect.w <= 0 || rect.h <= 0) continue;
        if (!has || rect.x < min_x) min_x = rect.x;
        if (!has || rect.y < min_y) min_y = rect.y;
        if (!has || rect.x + rect.w > max_x) max_x = rect.x + rect.w;
        if (!has || rect.y + rect.h > max_y) max_y = rect.y + rect.h;
        has = true;
    }
    if (question->text_region.w > 0 && question->text_region.h > 0) {
        se_rect_t rect = question->text_region;
        if (!has || rect.x < min_x) min_x = rect.x;
        if (!has || rect.y < min_y) min_y = rect.y;
        if (!has || rect.x + rect.w > max_x) max_x = rect.x + rect.w;
        if (!has || rect.y + rect.h > max_y) max_y = rect.y + rect.h;
        has = true;
    }
    if (!has) return (se_rect_t){0, 0, 0, 0};
    int pad = 10;
    min_x = min_x - pad < 0 ? 0 : min_x - pad;
    min_y = min_y - pad < 0 ? 0 : min_y - pad;
    max_x = max_x + pad > img->width ? img->width : max_x + pad;
    max_y = max_y + pad > img->height ? img->height : max_y + pad;
    return (se_rect_t){min_x, min_y, max_x - min_x, max_y - min_y};
}

/* Scores all options in a single-choice question, applies margin/strike penalties, and sets union bbox. */
se_status_t se_interpret_single_choice(const se_image_t *img, const se_question_def_t *question,
                                       double threshold, se_answer_record_t *out) {
    if (!img || !question || !out || question->option_count == 0) return SE_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));
    snprintf(out->question_id, sizeof(out->question_id), "%s", question->id);
    out->type = SE_QTYPE_SINGLE_CHOICE;
    snprintf(out->provenance.method, sizeof(out->provenance.method), "omr");

    se_omr_score_t *scores = calloc(question->option_count, sizeof(se_omr_score_t));
    if (!scores) return SE_ERR_NOMEM;

    size_t best_idx = 0;
    double best_fill = -1.0, second_fill = 0.0;
    int marked_cnt = 0;
    bool any_struck = false;
    uint8_t bg_luma = se_omr_estimate_page_bg(img);
    for (size_t i = 0; i < question->option_count; ++i) {
        se_status_t status = se_omr_score_box_adaptive(img, question->options[i].region, bg_luma, &scores[i]);
        if (status != SE_OK) { free(scores); return status; }
        if (scores[i].marked) marked_cnt++;
        if (scores[i].struck_through) any_struck = true;
    }
    for (size_t i = 0; i < question->option_count; ++i) {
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
    out->provenance.bbox = question_union_bbox(img, question);
    if (marked_cnt == 0 && !faint_hit) {
        out->value[0] = '\0';
        out->confidence = 0.20;
        out->needs_review = true;
    } else {
        snprintf(out->value, sizeof(out->value), "%s", question->options[best_idx].value);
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
se_status_t se_interpret_multi_choice(const se_image_t *img, const se_question_def_t *question,
                                      double threshold, se_answer_record_t *out) {
    if (!img || !question || !out || question->option_count == 0) return SE_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));
    snprintf(out->question_id, sizeof(out->question_id), "%s", question->id);
    out->type = SE_QTYPE_MULTI_CHOICE;
    snprintf(out->provenance.method, sizeof(out->provenance.method), "omr");

    int hits = 0;
    bool any_struck = false;
    double min_conf = 1.0;
    uint8_t bg_luma = se_omr_estimate_page_bg(img);
    for (size_t i = 0; i < question->option_count; ++i) {
        se_omr_score_t score;
        se_status_t status = se_omr_score_box_adaptive(img, question->options[i].region, bg_luma, &score);
        if (status != SE_OK) return status;
        if (score.struck_through) { any_struck = true; min_conf *= 0.4; continue; }
        double dist = fabs(score.fill_ratio - 0.14);
        double conf = clamp01(0.55 + dist / 0.12);
        if (conf < min_conf) min_conf = conf;
        if (score.marked) {
            if (hits > 0 && strlen(out->value) + 2 < sizeof(out->value)) strcat(out->value, ";");
            strncat(out->value, question->options[i].value, sizeof(out->value) - strlen(out->value) - 1);
            hits++;
        }
    }
    if (hits == 0) {
        snprintf(out->value, sizeof(out->value), "0");
    }
    out->provenance.bbox = question_union_bbox(img, question);
    out->confidence = clamp01(min_conf);
    out->needs_review = (out->confidence < threshold) || any_struck;
    snprintf(out->raw, sizeof(out->raw), "marks=%d%s", hits, any_struck ? ";strike" : "");
    return SE_OK;
}

/* Crops an open-text region into review_dir and flags the record for human transcription. */
se_status_t se_interpret_open_text(const se_image_t *img, const se_question_def_t *question,
                                   const char *review_dir, const char *respondent_id,
                                   se_answer_record_t *out) {
    if (!img || !question || !out) return SE_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));
    snprintf(out->question_id, sizeof(out->question_id), "%s", question->id);
    if (respondent_id) snprintf(out->respondent_id, sizeof(out->respondent_id), "%s", respondent_id);
    out->type = SE_QTYPE_OPEN_TEXT;
    out->confidence = 0.0;
    out->needs_review = true;
    out->provenance.bbox = question->open_region;
    snprintf(out->provenance.method, sizeof(out->provenance.method), "crop");
    if (review_dir && review_dir[0] && respondent_id && respondent_id[0]) {
        se_status_t status = se_review_save_crop(img, question->open_region, review_dir, respondent_id,
                                                 question->id, out->provenance.crop_path,
                                                 sizeof(out->provenance.crop_path));
        if (status == SE_OK) {
            snprintf(out->raw, sizeof(out->raw), "crop=%.118s", out->provenance.crop_path);
            return SE_OK;
        }
    }
    snprintf(out->raw, sizeof(out->raw), "open_text_flagged");
    return SE_OK;
}
