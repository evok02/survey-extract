#include "cJSON.h"
#include "survey_extract/pipeline.h"
#include "survey_extract/platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const se_form_result_t *form;
} form_ref_t;

static int cmp_form_ref(const void *a, const void *b) {
    const se_form_result_t *fa = ((const form_ref_t *)a)->form;
    const se_form_result_t *fb = ((const form_ref_t *)b)->form;
    int r = strcmp(fa->respondent_id, fb->respondent_id);
    return r != 0 ? r : strcmp(fa->source_file, fb->source_file);
}

static void write_csv_cell(FILE *fp, const char *s) {
    if (!s) return;
    bool quote = false;
    for (const char *p = s; *p; ++p) {
        if (*p == ',' || *p == '"' || *p == '\n' || *p == '\r') { quote = true; break; }
    }
    if (!quote) { fputs(s, fp); return; }
    fputc('"', fp);
    for (const char *p = s; *p; ++p) {
        if (*p == '"') fputc('"', fp);
        fputc(*p, fp);
    }
    fputc('"', fp);
}

static const char *find_answer_val(const se_form_result_t *f, const char *qid) {
    for (size_t i = 0; i < f->answer_count; ++i) {
        if (strcmp(f->answers[i].question_id, qid) == 0) return f->answers[i].value;
    }
    return "";
}

se_status_t se_export_csv(const char *path, const se_form_result_t *forms, size_t n) {
    if (!path || (!forms && n > 0)) return SE_ERR_INVALID_ARG;
    FILE *fp = se_fopen_utf8(path, "wb");
    if (!fp) return SE_ERR_IO;

    form_ref_t *order = n > 0 ? malloc(n * sizeof(form_ref_t)) : NULL;
    if (n > 0 && !order) { fclose(fp); return SE_ERR_NOMEM; }
    for (size_t i = 0; i < n; ++i) order[i].form = &forms[i];
    if (n > 1) qsort(order, n, sizeof(form_ref_t), cmp_form_ref);

    const char *qids[256];
    size_t nq = 0;
    for (size_t i = 0; i < n; ++i) {
        const se_form_result_t *f = order[i].form;
        for (size_t j = 0; j < f->answer_count && nq < 256; ++j) {
            bool seen = false;
            for (size_t k = 0; k < nq; ++k) {
                if (strcmp(qids[k], f->answers[j].question_id) == 0) { seen = true; break; }
            }
            if (!seen) qids[nq++] = f->answers[j].question_id;
        }
    }

    fputs("respondent_id", fp);
    for (size_t k = 0; k < nq; ++k) {
        fputc(',', fp);
        write_csv_cell(fp, qids[k]);
    }
    fputc('\n', fp);

    for (size_t i = 0; i < n; ++i) {
        const se_form_result_t *f = order[i].form;
        write_csv_cell(fp, f->respondent_id);
        for (size_t k = 0; k < nq; ++k) {
            fputc(',', fp);
            write_csv_cell(fp, find_answer_val(f, qids[k]));
        }
        fputc('\n', fp);
    }

    free(order);
    fclose(fp);
    return SE_OK;
}

static const char *qtype_str(se_question_type_t t) {
    if (t == SE_QTYPE_MULTI_CHOICE) return "multi_choice";
    if (t == SE_QTYPE_OPEN_TEXT) return "open_text";
    return "single_choice";
}

se_status_t se_export_json(const char *path, const se_form_result_t *forms, size_t n) {
    if (!path || (!forms && n > 0)) return SE_ERR_INVALID_ARG;
    form_ref_t *order = n > 0 ? malloc(n * sizeof(form_ref_t)) : NULL;
    if (n > 0 && !order) return SE_ERR_NOMEM;
    for (size_t i = 0; i < n; ++i) order[i].form = &forms[i];
    if (n > 1) qsort(order, n, sizeof(form_ref_t), cmp_form_ref);

    cJSON *root = cJSON_CreateArray();
    for (size_t i = 0; i < n; ++i) {
        const se_form_result_t *f = order[i].form;
        cJSON *obj = cJSON_CreateObject();
        cJSON_AddStringToObject(obj, "respondent_id", f->respondent_id);
        cJSON_AddStringToObject(obj, "source_file", f->source_file);
        cJSON_AddStringToObject(obj, "doc_kind", se_doc_kind_str(f->doc_kind));
        cJSON *arr = cJSON_AddArrayToObject(obj, "answers");
        for (size_t j = 0; j < f->answer_count; ++j) {
            const se_answer_record_t *a = &f->answers[j];
            cJSON *ao = cJSON_CreateObject();
            cJSON_AddNumberToObject(ao, "page", a->page);
            cJSON_AddStringToObject(ao, "question_id", a->question_id);
            cJSON_AddStringToObject(ao, "type", qtype_str(a->type));
            cJSON_AddStringToObject(ao, "value", a->value);
            cJSON_AddStringToObject(ao, "raw", a->raw);
            cJSON_AddNumberToObject(ao, "confidence", a->confidence);
            cJSON_AddBoolToObject(ao, "needs_review", a->needs_review);
            cJSON *prov = cJSON_AddObjectToObject(ao, "provenance");
            int bb[4] = {a->provenance.bbox.x, a->provenance.bbox.y,
                         a->provenance.bbox.w, a->provenance.bbox.h};
            cJSON_AddItemToObject(prov, "bbox", cJSON_CreateIntArray(bb, 4));
            cJSON_AddStringToObject(prov, "method", a->provenance.method);
            cJSON_AddItemToArray(arr, ao);
        }
        cJSON_AddItemToArray(root, obj);
    }
    free(order);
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
