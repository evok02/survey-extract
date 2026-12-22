#include "cJSON.h"
#include "survey_extract/pipeline.h"
#include "survey_extract/platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const se_form_result_t *form;
} form_ref_t;

static int cmp_form_ref(const void *lhs, const void *rhs) {
    const se_form_result_t *form_a = ((const form_ref_t *)lhs)->form;
    const se_form_result_t *form_b = ((const form_ref_t *)rhs)->form;
    int cmp = strcmp(form_a->respondent_id, form_b->respondent_id);
    return cmp != 0 ? cmp : strcmp(form_a->source_file, form_b->source_file);
}

static void write_csv_cell(FILE *file, const char *text) {
    if (!text) return;
    bool quote = false;
    for (const char *cursor = text; *cursor; ++cursor) {
        if (*cursor == ',' || *cursor == '"' || *cursor == '\n' || *cursor == '\r') { quote = true; break; }
    }
    if (!quote) { fputs(text, file); return; }
    fputc('"', file);
    for (const char *cursor = text; *cursor; ++cursor) {
        if (*cursor == '"') fputc('"', file);
        fputc(*cursor, file);
    }
    fputc('"', file);
}

static const char *find_answer_val(const se_form_result_t *form, const char *qid) {
    for (size_t i = 0; i < form->answer_count; ++i) {
        if (strcmp(form->answers[i].question_id, qid) == 0) return form->answers[i].value;
    }
    return "";
}

se_status_t se_export_csv(const char *path, const se_form_result_t *forms, size_t form_count) {
    if (!path || (!forms && form_count > 0)) return SE_ERR_INVALID_ARG;
    FILE *file = se_fopen_utf8(path, "wb");
    if (!file) return SE_ERR_IO;

    form_ref_t *order = form_count > 0 ? malloc(form_count * sizeof(form_ref_t)) : NULL;
    if (form_count > 0 && !order) { fclose(file); return SE_ERR_NOMEM; }
    for (size_t i = 0; i < form_count; ++i) order[i].form = &forms[i];
    if (form_count > 1) qsort(order, form_count, sizeof(form_ref_t), cmp_form_ref);

    const char *qids[256];
    size_t qid_count = 0;
    for (size_t i = 0; i < form_count; ++i) {
        const se_form_result_t *form = order[i].form;
        for (size_t j = 0; j < form->answer_count && qid_count < 256; ++j) {
            bool seen = false;
            for (size_t k = 0; k < qid_count; ++k) {
                if (strcmp(qids[k], form->answers[j].question_id) == 0) { seen = true; break; }
            }
            if (!seen) qids[qid_count++] = form->answers[j].question_id;
        }
    }

    fputs("respondent_id", file);
    for (size_t k = 0; k < qid_count; ++k) {
        fputc(',', file);
        write_csv_cell(file, qids[k]);
    }
    fputc('\n', file);

    for (size_t i = 0; i < form_count; ++i) {
        const se_form_result_t *form = order[i].form;
        write_csv_cell(file, form->respondent_id);
        for (size_t k = 0; k < qid_count; ++k) {
            fputc(',', file);
            write_csv_cell(file, find_answer_val(form, qids[k]));
        }
        fputc('\n', file);
    }

    free(order);
    fclose(file);
    return SE_OK;
}

static const char *qtype_str(se_question_type_t qtype) {
    if (qtype == SE_QTYPE_MULTI_CHOICE) return "multi_choice";
    if (qtype == SE_QTYPE_OPEN_TEXT) return "open_text";
    return "single_choice";
}

se_status_t se_export_json(const char *path, const se_form_result_t *forms, size_t form_count) {
    if (!path || (!forms && form_count > 0)) return SE_ERR_INVALID_ARG;
    form_ref_t *order = form_count > 0 ? malloc(form_count * sizeof(form_ref_t)) : NULL;
    if (form_count > 0 && !order) return SE_ERR_NOMEM;
    for (size_t i = 0; i < form_count; ++i) order[i].form = &forms[i];
    if (form_count > 1) qsort(order, form_count, sizeof(form_ref_t), cmp_form_ref);

    cJSON *root = cJSON_CreateArray();
    for (size_t i = 0; i < form_count; ++i) {
        const se_form_result_t *form = order[i].form;
        cJSON *obj = cJSON_CreateObject();
        cJSON_AddStringToObject(obj, "respondent_id", form->respondent_id);
        cJSON_AddStringToObject(obj, "source_file", form->source_file);
        cJSON_AddStringToObject(obj, "doc_kind", se_doc_kind_str(form->doc_kind));
        cJSON *arr = cJSON_AddArrayToObject(obj, "answers");
        for (size_t j = 0; j < form->answer_count; ++j) {
            const se_answer_record_t *answer = &form->answers[j];
            cJSON *answer_obj = cJSON_CreateObject();
            cJSON_AddNumberToObject(answer_obj, "page", answer->page);
            cJSON_AddStringToObject(answer_obj, "question_id", answer->question_id);
            cJSON_AddStringToObject(answer_obj, "type", qtype_str(answer->type));
            cJSON_AddStringToObject(answer_obj, "value", answer->value);
            cJSON_AddStringToObject(answer_obj, "raw", answer->raw);
            cJSON_AddNumberToObject(answer_obj, "confidence", answer->confidence);
            cJSON_AddBoolToObject(answer_obj, "needs_review", answer->needs_review);
            cJSON *prov = cJSON_AddObjectToObject(answer_obj, "provenance");
            int bbox_arr[4] = {answer->provenance.bbox.x, answer->provenance.bbox.y,
                               answer->provenance.bbox.w, answer->provenance.bbox.h};
            cJSON_AddItemToObject(prov, "bbox", cJSON_CreateIntArray(bbox_arr, 4));
            cJSON_AddStringToObject(prov, "method", answer->provenance.method);
            cJSON_AddItemToArray(arr, answer_obj);
        }
        cJSON_AddItemToArray(root, obj);
    }
    free(order);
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
