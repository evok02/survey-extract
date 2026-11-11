#include "fixtures.h"
#include "survey_extract/pipeline.h"
#include "survey_extract/platform.h"
#include "test_harness.h"

static int test_tessdata_resolution_prefers_override(void) {
    char resolved[512];
    SE_ASSERT_EQ_INT(se_mkdir_p("tmp_tessdata"), SE_OK);
    SE_ASSERT(se_ocr_resolve_tessdata("tmp_tessdata", resolved, sizeof(resolved)));
    SE_ASSERT_EQ_STR(resolved, "tmp_tessdata");
    return SE_TEST_PASS;
}

static int test_ocr_validation_and_missing_lang(void) {
    se_image_t img;
    char text[128];
    double conf = -1.0;
    SE_ASSERT_EQ_INT(se_ocr_region(NULL, (se_rect_t){0, 0, 10, 10}, "eng", text, sizeof(text), &conf),
                     SE_ERR_INVALID_ARG);
    SE_ASSERT_EQ_INT(se_fixture_make_checkbox_row(&img, 2, 44, 0, false, false, 0, 0), SE_OK);
    se_status_t st = se_ocr_region(&img, (se_rect_t){0, 0, 0, 0}, "zzz_nonexistent",
                                   text, sizeof(text), &conf);
    se_image_free(&img);
    SE_ASSERT(st == SE_ERR_UNSUPPORTED || st == SE_ERR_NOT_IMPLEMENTED);
    return SE_TEST_PASS;
}

int main(void) {
    const se_test_case_t cases[] = {
        {"tessdata_resolution_prefers_override", test_tessdata_resolution_prefers_override},
        {"ocr_validation_and_missing_lang", test_ocr_validation_and_missing_lang}
    };
    return se_run_suite("ocr", cases, sizeof(cases) / sizeof(cases[0]));
}
