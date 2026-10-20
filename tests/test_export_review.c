#include "survey_extract/pipeline.h"
#include "survey_extract/platform.h"
#include "test_harness.h"
#include <string.h>

static se_form_result_t make_sample_form(se_answer_record_t *ans, bool flagged) {
    se_form_result_t f;
    memset(&f, 0, sizeof(f));
    memset(ans, 0, sizeof(*ans));
    strcpy(f.respondent_id, "form_0001");
    strcpy(f.source_file, "batch1/0001.pdf");
    f.doc_kind = SE_DOC_SCANNED_PDF;
    f.ok = true;
    strcpy(ans->respondent_id, "form_0001");
    strcpy(ans->question_id, "Q1");
    strcpy(ans->value, "Ja");
    strcpy(ans->raw, "filled_ratio=0.62");
    strcpy(ans->provenance.method, "omr");
    ans->page = 1;
    ans->confidence = flagged ? 0.42 : 0.94;
    ans->needs_review = flagged;
    f.answers = ans;
    f.answer_count = 1;
    return f;
}

static int test_csv_and_json_export(void) {
    se_answer_record_t ans;
    se_form_result_t form = make_sample_form(&ans, false);
    se_status_t st = se_export_csv("tmp_out.csv", &form, 1);
    SE_XFAIL_IF_NOT_IMPL(st, "se_export_csv");
    SE_ASSERT_EQ_INT(st, SE_OK);
    SE_ASSERT(se_path_exists("tmp_out.csv"));
    st = se_export_json("tmp_out.json", &form, 1);
    SE_XFAIL_IF_NOT_IMPL(st, "se_export_json");
    SE_ASSERT_EQ_INT(st, SE_OK);
    SE_ASSERT(se_path_exists("tmp_out.json"));
    return SE_TEST_PASS;
}

static int test_review_sidecar_and_html(void) {
    se_answer_record_t ans;
    se_form_result_t form = make_sample_form(&ans, true);
    se_status_t st = se_review_write_sidecar("tmp_review.json", &form, 1);
    SE_XFAIL_IF_NOT_IMPL(st, "se_review_write_sidecar");
    SE_ASSERT_EQ_INT(st, SE_OK);
    SE_ASSERT(se_path_exists("tmp_review.json"));
    st = se_review_write_html("tmp_review.html", &form, 1);
    SE_XFAIL_IF_NOT_IMPL(st, "se_review_write_html");
    SE_ASSERT_EQ_INT(st, SE_OK);
    return SE_TEST_PASS;
}

int main(void) {
    const se_test_case_t cases[] = {
        {"csv_and_json_export", test_csv_and_json_export},
        {"review_sidecar_and_html", test_review_sidecar_and_html}
    };
    return se_run_suite("export_review", cases, sizeof(cases) / sizeof(cases[0]));
}
