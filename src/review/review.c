#include "cJSON.h"
#include "survey_extract/pipeline.h"
#include "survey_extract/platform.h"
#include <stdio.h>

static void html_escape(FILE *file, const char *text) {
    for (const char *cursor = text ? text : ""; *cursor; ++cursor) {
        if (*cursor == '&') fputs("&amp;", file);
        else if (*cursor == '<') fputs("&lt;", file);
        else if (*cursor == '>') fputs("&gt;", file);
        else if (*cursor == '"') fputs("&quot;", file);
        else fputc(*cursor, file);
    }
}

se_status_t se_review_save_crop(const se_image_t *img, se_rect_t roi, const char *review_dir,
                                const char *respondent_id, const char *qid,
                                char *rel_path_out, size_t cap) {
    if (!img || !img->data || !review_dir || !respondent_id || !qid) return SE_ERR_INVALID_ARG;
    if (se_mkdir_p(review_dir) != SE_OK) return SE_ERR_IO;
    se_image_t crop = {0};
    se_status_t status = se_image_crop(img, roi, &crop);
    if (status != SE_OK) return status;
    char fname[128], full[512];
    snprintf(fname, sizeof(fname), "%s_%s.png", respondent_id, qid);
    status = se_path_join(full, sizeof(full), review_dir, fname);
    if (status == SE_OK) status = se_image_save_png(full, &crop);
    se_image_free(&crop);
    if (status == SE_OK && rel_path_out && cap > 0) snprintf(rel_path_out, cap, "%s", fname);
    return status;
}

se_status_t se_review_write_sidecar(const char *path, const se_form_result_t *forms, size_t form_count) {
    if (!path || (!forms && form_count > 0)) return SE_ERR_INVALID_ARG;
    cJSON *root = cJSON_CreateObject();
    cJSON *items = cJSON_AddArrayToObject(root, "items");
    size_t flagged = 0;
    for (size_t i = 0; i < form_count; ++i) {
        for (size_t j = 0; j < forms[i].answer_count; ++j) {
            const se_answer_record_t *answer = &forms[i].answers[j];
            if (!answer->needs_review) continue;
            cJSON *item = cJSON_CreateObject();
            cJSON_AddStringToObject(item, "respondent_id", answer->respondent_id);
            cJSON_AddStringToObject(item, "source_file", answer->source_file);
            cJSON_AddNumberToObject(item, "page", answer->page);
            cJSON_AddStringToObject(item, "question_id", answer->question_id);
            cJSON_AddStringToObject(item, "value", answer->value);
            cJSON_AddStringToObject(item, "raw", answer->raw);
            cJSON_AddNumberToObject(item, "confidence", answer->confidence);
            cJSON_AddStringToObject(item, "method", answer->provenance.method);
            if (answer->provenance.crop_path[0]) {
                cJSON_AddStringToObject(item, "crop_path", answer->provenance.crop_path);
            }
            cJSON_AddItemToArray(items, item);
            flagged++;
        }
    }
    cJSON_AddNumberToObject(root, "flagged_count", (double)flagged);
    char *txt = cJSON_Print(root);
    cJSON_Delete(root);
    if (!txt) return SE_ERR_NOMEM;
    FILE *file = se_fopen_utf8(path, "wb");
    if (!file) { cJSON_free(txt); return SE_ERR_IO; }
    fputs(txt, file);
    fputc('\n', file);
    fclose(file);
    cJSON_free(txt);
    return SE_OK;
}

se_status_t se_review_write_html(const char *path, const se_form_result_t *forms, size_t form_count) {
    if (!path || (!forms && form_count > 0)) return SE_ERR_INVALID_ARG;
    FILE *file = se_fopen_utf8(path, "wb");
    if (!file) return SE_ERR_IO;
    fputs("<!doctype html><meta charset=\"utf-8\"><title>SurveyExtract Review</title>"
          "<style>body{font-family:sans-serif;margin:2rem}table{border-collapse:collapse}"
          "th,td{border:1px solid #ccc;padding:6px 10px}</style>"
          "<h1>Human Review Queue</h1><table><thead><tr>"
          "<th>Respondent</th><th>Page</th><th>Question</th><th>Value</th>"
          "<th>Confidence</th><th>Raw</th><th>Crop</th></tr></thead><tbody>\n", file);
    for (size_t i = 0; i < form_count; ++i) {
        for (size_t j = 0; j < forms[i].answer_count; ++j) {
            const se_answer_record_t *answer = &forms[i].answers[j];
            if (!answer->needs_review) continue;
            fputs("<tr><td>", file); html_escape(file, answer->respondent_id);
            fprintf(file, "</td><td>%d</td><td>", answer->page); html_escape(file, answer->question_id);
            fputs("</td><td>", file); html_escape(file, answer->value);
            fprintf(file, "</td><td>%.2f</td><td>", answer->confidence); html_escape(file, answer->raw);
            fputs("</td><td>", file);
            if (answer->provenance.crop_path[0]) {
                fputs("<img src=\"", file); html_escape(file, answer->provenance.crop_path);
                fputs("\" style=\"max-height:64px\">", file);
            }
            fputs("</td></tr>\n", file);
        }
    }
    fputs("</tbody></table>\n", file);
    fclose(file);
    return SE_OK;
}

se_status_t se_review_write_md(const char *path, const se_form_result_t *forms, size_t form_count) {
    if (!path || (!forms && form_count > 0)) return SE_ERR_INVALID_ARG;
    FILE *file = se_fopen_utf8(path, "wb");
    if (!file) return SE_ERR_IO;
    size_t flagged = 0;
    for (size_t i = 0; i < form_count; ++i)
        for (size_t j = 0; j < forms[i].answer_count; ++j)
            if (forms[i].answers[j].needs_review) flagged++;

    fprintf(file, "# Human Review Queue\n\nFlagged items: **%zu**\n\n"
                  "| Respondent | Page | Question | Value | Confidence | Raw | Crop |\n"
                  "|---|---|---|---|---|---|---|\n", flagged);
    for (size_t i = 0; i < form_count; ++i) {
        for (size_t j = 0; j < forms[i].answer_count; ++j) {
            const se_answer_record_t *answer = &forms[i].answers[j];
            if (!answer->needs_review) continue;
            fprintf(file, "| `%s` | %d | `%s` | %s | %.2f | `%s` | ",
                    answer->respondent_id, answer->page, answer->question_id,
                    answer->value[0] ? answer->value : "*(blank)*", answer->confidence, answer->raw);
            if (answer->provenance.crop_path[0]) {
                fprintf(file, "![%s](%s)", answer->question_id, answer->provenance.crop_path);
            } else {
                fputs("—", file);
            }
            fputs(" |\n", file);
        }
    }
    fclose(file);
    return SE_OK;
}
