#include "cJSON.h"
#include "survey_extract/pipeline.h"
#include "survey_extract/platform.h"
#include <stdio.h>

static void html_escape(FILE *fp, const char *s) {
    for (const char *p = s ? s : ""; *p; ++p) {
        if (*p == '&') fputs("&amp;", fp);
        else if (*p == '<') fputs("&lt;", fp);
        else if (*p == '>') fputs("&gt;", fp);
        else if (*p == '"') fputs("&quot;", fp);
        else fputc(*p, fp);
    }
}

se_status_t se_review_save_crop(const se_image_t *img, se_rect_t roi, const char *review_dir,
                                const char *respondent_id, const char *qid,
                                char *rel_path_out, size_t cap) {
    if (!img || !img->data || !review_dir || !respondent_id || !qid) return SE_ERR_INVALID_ARG;
    if (se_mkdir_p(review_dir) != SE_OK) return SE_ERR_IO;
    se_image_t crop = {0};
    se_status_t st = se_image_crop(img, roi, &crop);
    if (st != SE_OK) return st;
    char fname[128], full[512];
    snprintf(fname, sizeof(fname), "%s_%s.png", respondent_id, qid);
    st = se_path_join(full, sizeof(full), review_dir, fname);
    if (st == SE_OK) st = se_image_save_png(full, &crop);
    se_image_free(&crop);
    if (st == SE_OK && rel_path_out && cap > 0) snprintf(rel_path_out, cap, "%s", fname);
    return st;
}

se_status_t se_review_write_sidecar(const char *path, const se_form_result_t *forms, size_t n) {
    if (!path || (!forms && n > 0)) return SE_ERR_INVALID_ARG;
    cJSON *root = cJSON_CreateObject();
    cJSON *items = cJSON_AddArrayToObject(root, "items");
    size_t flagged = 0;
    for (size_t i = 0; i < n; ++i) {
        for (size_t j = 0; j < forms[i].answer_count; ++j) {
            const se_answer_record_t *a = &forms[i].answers[j];
            if (!a->needs_review) continue;
            cJSON *it = cJSON_CreateObject();
            cJSON_AddStringToObject(it, "respondent_id", a->respondent_id);
            cJSON_AddStringToObject(it, "source_file", a->source_file);
            cJSON_AddNumberToObject(it, "page", a->page);
            cJSON_AddStringToObject(it, "question_id", a->question_id);
            cJSON_AddStringToObject(it, "value", a->value);
            cJSON_AddStringToObject(it, "raw", a->raw);
            cJSON_AddNumberToObject(it, "confidence", a->confidence);
            cJSON_AddStringToObject(it, "method", a->provenance.method);
            if (a->provenance.crop_path[0]) {
                cJSON_AddStringToObject(it, "crop_path", a->provenance.crop_path);
            }
            cJSON_AddItemToArray(items, it);
            flagged++;
        }
    }
    cJSON_AddNumberToObject(root, "flagged_count", (double)flagged);
    char *txt = cJSON_Print(root);
    cJSON_Delete(root);
    if (!txt) return SE_ERR_NOMEM;
    FILE *fp = se_fopen_utf8(path, "wb");
    if (!fp) { cJSON_free(txt); return SE_ERR_IO; }
    fputs(txt, fp);
    fputc('\n', fp);
    fclose(fp);
    cJSON_free(txt);
    return SE_OK;
}

se_status_t se_review_write_html(const char *path, const se_form_result_t *forms, size_t n) {
    if (!path || (!forms && n > 0)) return SE_ERR_INVALID_ARG;
    FILE *fp = se_fopen_utf8(path, "wb");
    if (!fp) return SE_ERR_IO;
    fputs("<!doctype html><meta charset=\"utf-8\"><title>SurveyExtract Review</title>"
          "<style>body{font-family:sans-serif;margin:2rem}table{border-collapse:collapse}"
          "th,td{border:1px solid #ccc;padding:6px 10px}</style>"
          "<h1>Human Review Queue</h1><table><thead><tr>"
          "<th>Respondent</th><th>Page</th><th>Question</th><th>Value</th>"
          "<th>Confidence</th><th>Raw</th><th>Crop</th></tr></thead><tbody>\n", fp);
    for (size_t i = 0; i < n; ++i) {
        for (size_t j = 0; j < forms[i].answer_count; ++j) {
            const se_answer_record_t *a = &forms[i].answers[j];
            if (!a->needs_review) continue;
            fputs("<tr><td>", fp); html_escape(fp, a->respondent_id);
            fprintf(fp, "</td><td>%d</td><td>", a->page); html_escape(fp, a->question_id);
            fputs("</td><td>", fp); html_escape(fp, a->value);
            fprintf(fp, "</td><td>%.2f</td><td>", a->confidence); html_escape(fp, a->raw);
            fputs("</td><td>", fp);
            if (a->provenance.crop_path[0]) {
                fputs("<img src=\"", fp); html_escape(fp, a->provenance.crop_path);
                fputs("\" style=\"max-height:64px\">", fp);
            }
            fputs("</td></tr>\n", fp);
        }
    }
    fputs("</tbody></table>\n", fp);
    fclose(fp);
    return SE_OK;
}

se_status_t se_review_write_md(const char *path, const se_form_result_t *forms, size_t n) {
    if (!path || (!forms && n > 0)) return SE_ERR_INVALID_ARG;
    FILE *fp = se_fopen_utf8(path, "wb");
    if (!fp) return SE_ERR_IO;
    size_t flagged = 0;
    for (size_t i = 0; i < n; ++i)
        for (size_t j = 0; j < forms[i].answer_count; ++j)
            if (forms[i].answers[j].needs_review) flagged++;

    fprintf(fp, "# Human Review Queue\n\nFlagged items: **%zu**\n\n"
                "| Respondent | Page | Question | Value | Confidence | Raw | Crop |\n"
                "|---|---|---|---|---|---|---|\n", flagged);
    for (size_t i = 0; i < n; ++i) {
        for (size_t j = 0; j < forms[i].answer_count; ++j) {
            const se_answer_record_t *a = &forms[i].answers[j];
            if (!a->needs_review) continue;
            fprintf(fp, "| `%s` | %d | `%s` | %s | %.2f | `%s` | ",
                    a->respondent_id, a->page, a->question_id,
                    a->value[0] ? a->value : "*(blank)*", a->confidence, a->raw);
            if (a->provenance.crop_path[0]) {
                fprintf(fp, "![%s](%s)", a->question_id, a->provenance.crop_path);
            } else {
                fputs("—", fp);
            }
            fputs(" |\n", fp);
        }
    }
    fclose(fp);
    return SE_OK;
}
