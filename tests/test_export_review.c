#include "fixtures.h"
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
    SE_ASSERT_EQ_INT(se_export_xlsx("tmp_out.xlsx", &form, 1), SE_OK);
    SE_ASSERT(se_path_exists("tmp_out.xlsx"));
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

static int test_open_text_crop_and_html_thumb(void) {
    se_image_t img;
    se_question_def_t q;
    se_answer_record_t ans;
    se_form_result_t form;
    memset(&q, 0, sizeof(q));
    memset(&form, 0, sizeof(form));
    strcpy(q.id, "Q3");
    q.type = SE_QTYPE_OPEN_TEXT;
    q.open_region = (se_rect_t){20, 20, 120, 48};

    SE_ASSERT_EQ_INT(se_fixture_make_checkbox_row(&img, 4, 44, 0, false, false, 0, 0), SE_OK);
    SE_ASSERT_EQ_INT(se_interpret_open_text(&img, &q, "tmp_rev_dir", "form_0001", &ans), SE_OK);
    se_image_free(&img);
    SE_ASSERT(ans.needs_review);
    SE_ASSERT_EQ_STR(ans.provenance.crop_path, "form_0001_Q3.png");
    SE_ASSERT(se_path_exists("tmp_rev_dir/form_0001_Q3.png"));

    strcpy(form.respondent_id, "form_0001");
    form.answers = &ans;
    form.answer_count = 1;
    SE_ASSERT_EQ_INT(se_review_write_sidecar("tmp_rev_dir/review.json", &form, 1), SE_OK);
    SE_ASSERT_EQ_INT(se_review_write_html("tmp_rev_dir/review.html", &form, 1), SE_OK);
    SE_ASSERT_EQ_INT(se_review_write_md("tmp_rev_dir/review.md", &form, 1), SE_OK);
    SE_ASSERT(se_path_exists("tmp_rev_dir/review.md"));
    return SE_TEST_PASS;
}

int main(void) {
    const se_test_case_t cases[] = {
        {"csv_and_json_export", test_csv_and_json_export},
        {"review_sidecar_and_html", test_review_sidecar_and_html},
        {"open_text_crop_and_html_thumb", test_open_text_crop_and_html_thumb}
    };
    return se_run_suite("export_review", cases, sizeof(cases) / sizeof(cases[0]));
}
