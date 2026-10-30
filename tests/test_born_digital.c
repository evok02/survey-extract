#include "fixtures.h"
#include "survey_extract/pipeline.h"
#include "survey_extract/platform.h"
#include "test_harness.h"

static int test_born_digital_acroform_and_text(void) {
    const char *pdf = "tmp_form_0007.pdf";
    char tpl_path[512];
    se_template_t tpl;
    se_doc_info_t info;
    se_form_result_t form;

    SE_ASSERT_EQ_INT(se_path_join(tpl_path, sizeof(tpl_path), SE_SOURCE_DIR,
                                  "templates/health_survey_v1.yml"), SE_OK);
    SE_ASSERT_EQ_INT(se_template_load_yaml(tpl_path, &tpl), SE_OK);
    SE_ASSERT_EQ_INT(se_fixture_write_acroform_pdf(pdf, true, true, true, "Alles bestens"), SE_OK);

    SE_ASSERT_EQ_INT(se_ingest_probe(pdf, &info), SE_OK);
    SE_ASSERT(info.has_text_layer && info.has_acroform);
    SE_ASSERT_EQ_INT(se_classify_document(pdf, &info), SE_DOC_BORN_DIGITAL);

    SE_ASSERT_EQ_INT(se_extract_born_digital(pdf, &tpl, 0.85, &form), SE_OK);
    SE_ASSERT(form.ok && form.answer_count == 3);
    SE_ASSERT_EQ_STR(form.respondent_id, "tmp_form_0007");
    SE_ASSERT_EQ_STR(form.answers[0].question_id, "Q1");
    SE_ASSERT_EQ_STR(form.answers[0].value, "Ja");
    SE_ASSERT_EQ_STR(form.answers[1].value, "Laufen;Radfahren");
    SE_ASSERT_EQ_STR(form.answers[2].value, "Alles bestens");
    for (size_t i = 0; i < form.answer_count; ++i) {
        SE_ASSERT_EQ_DBL(form.answers[i].confidence, 1.0, 1e-9);
        SE_ASSERT(!form.answers[i].needs_review);
        SE_ASSERT_EQ_INT(se_answer_validate(&form.answers[i]), SE_OK);
    }

    se_form_result_free(&form);
    se_template_free(&tpl);
    return SE_TEST_PASS;
}

int main(void) {
    const se_test_case_t cases[] = {
        {"born_digital_acroform_and_text", test_born_digital_acroform_and_text}
    };
    return se_run_suite("born_digital", cases, sizeof(cases) / sizeof(cases[0]));
}
