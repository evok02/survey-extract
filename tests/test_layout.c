#include "fixtures.h"
#include "survey_extract/config.h"
#include "survey_extract/layout.h"
#include "survey_extract/pipeline.h"
#include "test_harness.h"
#include <string.h>

static int test_detect_checkboxes_and_generic_yaml(void) {
    se_image_t img;
    se_box_list_t boxes;
    se_template_t tpl;
    SE_ASSERT_EQ_INT(se_fixture_make_checkbox_row(&img, 4, 44, 1, false, false, 0, 0), SE_OK);
    SE_ASSERT_EQ_INT(se_layout_detect_checkboxes(&img, &boxes), SE_OK);
    SE_ASSERT_EQ_INT(boxes.count, 4);
    SE_ASSERT_EQ_INT(se_layout_write_generic_yaml("tmp_generic.yml", &boxes,
                                                  img.width, img.height), SE_OK);
    SE_ASSERT_EQ_INT(se_template_load_yaml("tmp_generic.yml", &tpl), SE_OK);
    SE_ASSERT_EQ_INT(tpl.pages[0].question_count, 1);
    SE_ASSERT_EQ_INT(tpl.pages[0].questions[0].option_count, 4);
    se_template_free(&tpl);
    se_box_list_free(&boxes);
    se_image_free(&img);
    return SE_TEST_PASS;
}

static int test_two_column_gutter_split(void) {
    /* Two side-by-side 4-option questions on y=200 separated by a wide gutter */
    se_rect_t boxes_arr[8] = {
        {80, 200, 24, 24}, {195, 200, 24, 24}, {310, 200, 24, 24}, {425, 200, 24, 24},
        {650, 200, 24, 24}, {765, 200, 24, 24}, {880, 200, 24, 24}, {995, 200, 24, 24}
    };
    se_box_list_t bl = {boxes_arr, 8};
    se_template_t tpl;
    SE_ASSERT_EQ_INT(se_layout_write_generic_yaml("tmp_twocol.yml", &bl, 1240, 1754), SE_OK);
    SE_ASSERT_EQ_INT(se_template_load_yaml("tmp_twocol.yml", &tpl), SE_OK);
    SE_ASSERT_EQ_INT(tpl.pages[0].question_count, 2);
    SE_ASSERT_EQ_INT(tpl.pages[0].questions[0].option_count, 4);
    SE_ASSERT_EQ_INT(tpl.pages[0].questions[1].option_count, 4);
    se_template_free(&tpl);
    return SE_TEST_PASS;
}

static int test_general_pipeline_shifted_scan_snapping(void) {
    se_image_t clean, shifted;
    se_box_list_t boxes;
    se_template_t tpl;
    se_config_t cfg;
    se_form_result_t res;

    SE_ASSERT_EQ_INT(se_fixture_make_checkbox_row(&clean, 4, 44, -1, false, false, 0, 0), SE_OK);
    SE_ASSERT_EQ_INT(se_layout_detect_checkboxes(&clean, &boxes), SE_OK);
    SE_ASSERT_EQ_INT(se_layout_write_generic_yaml("tmp_shift_tpl.yml", &boxes,
                                                  clean.width, clean.height), SE_OK);
    se_box_list_free(&boxes);
    se_image_free(&clean);

    SE_ASSERT_EQ_INT(se_fixture_make_checkbox_row(&shifted, 4, 44, 2, false, false, 12, -6), SE_OK);
    SE_ASSERT_EQ_INT(se_fixture_save_png("tmp_shifted_scan.png", &shifted), SE_OK);
    se_image_free(&shifted);

    SE_ASSERT_EQ_INT(se_template_load_yaml("tmp_shift_tpl.yml", &tpl), SE_OK);
    se_config_init_defaults(&cfg);
    cfg.deskew = false;
    cfg.use_register = true;
    SE_ASSERT_EQ_INT(se_extract_scanned_form("tmp_shifted_scan.png", SE_DOC_SCANNED_PDF,
                                             &tpl, &cfg, &res), SE_OK);
    SE_ASSERT(res.ok && res.answer_count == 1);
    SE_ASSERT_EQ_STR(res.answers[0].value, "opt_3");
    se_form_result_free(&res);
    se_template_free(&tpl);
    return SE_TEST_PASS;
}

int main(void) {
    const se_test_case_t cases[] = {
        {"detect_checkboxes_and_generic_yaml", test_detect_checkboxes_and_generic_yaml},
        {"two_column_gutter_split", test_two_column_gutter_split},
        {"general_pipeline_shifted_scan_snapping", test_general_pipeline_shifted_scan_snapping}
    };
    return se_run_suite("layout", cases, sizeof(cases) / sizeof(cases[0]));
}
