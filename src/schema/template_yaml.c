#include "survey_extract/pipeline.h"
#include <stdlib.h>

se_status_t se_template_load_yaml(const char *path, se_template_t *out) {
    (void)path; (void)out;
    return SE_ERR_NOT_IMPLEMENTED;
}

se_status_t se_template_validate(const se_template_t *tpl) {
    if (!tpl || !tpl->survey_id[0] || tpl->page_count == 0) return SE_ERR_INVALID_ARG;
    return SE_OK;
}

void se_template_free(se_template_t *tpl) {
    if (!tpl) return;
    for (size_t i = 0; i < tpl->page_count; ++i) {
        for (size_t j = 0; j < tpl->pages[i].question_count; ++j) {
            free(tpl->pages[i].questions[j].options);
        }
        free(tpl->pages[i].questions);
        free(tpl->pages[i].anchors);
    }
    free(tpl->pages);
    tpl->pages = NULL;
    tpl->page_count = 0;
}

se_status_t se_answer_validate(const se_answer_record_t *rec) {
    if (!rec || !rec->question_id[0] || !rec->raw[0] || !rec->provenance.method[0]) {
        return SE_ERR_INVALID_ARG;
    }
    if (rec->confidence < 0.0 || rec->confidence > 1.0) return SE_ERR_INVALID_ARG;
    return SE_OK;
}
