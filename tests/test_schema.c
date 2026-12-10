#include "survey_extract/config.h"
#include "survey_extract/layout.h"
#include "survey_extract/pipeline.h"
#include "survey_extract/platform.h"
#include "test_harness.h"
#include <string.h>

static int test_config_defaults_and_bounds(void) {
    se_config_t cfg;
    se_config_init_defaults(&cfg);
    SE_ASSERT_EQ_STR(cfg.lang, "deu+eng");
    SE_ASSERT_EQ_INT(cfg.dpi, 300);
    SE_ASSERT_EQ_DBL(cfg.review_threshold, 0.85, 1e-9);
    SE_ASSERT_EQ_INT(se_config_validate(&cfg), SE_OK);
    cfg.review_threshold = 1.5;
    SE_ASSERT_EQ_INT(se_config_validate(&cfg), SE_ERR_INVALID_ARG);

    FILE *fp = se_fopen_utf8("tmp_defaults.toml", "wb");
    SE_ASSERT(fp != NULL);
    fputs("# defaults\ndpi = 200\njobs = 4\nreview_threshold = 0.75\nlang = \"eng\"\n", fp);
    fclose(fp);
    se_config_init_defaults(&cfg);
    SE_ASSERT_EQ_INT(se_config_load_file("tmp_defaults.toml", &cfg), SE_OK);
    SE_ASSERT_EQ_INT(cfg.dpi, 200);
    SE_ASSERT_EQ_INT(cfg.jobs, 4);
    SE_ASSERT_EQ_DBL(cfg.review_threshold, 0.75, 1e-9);
    SE_ASSERT_EQ_STR(cfg.lang, "eng");
    return SE_TEST_PASS;
}

static int test_answer_record_invariants(void) {
    se_answer_record_t rec;
    memset(&rec, 0, sizeof(rec));
    strcpy(rec.question_id, "Q1");
    strcpy(rec.raw, "filled_ratio=0.62");
    strcpy(rec.provenance.method, "omr");
    rec.confidence = 0.91;
    SE_ASSERT_EQ_INT(se_answer_validate(&rec), SE_OK);

    rec.raw[0] = '\0';
    SE_ASSERT_EQ_INT(se_answer_validate(&rec), SE_ERR_INVALID_ARG);
    strcpy(rec.raw, "filled_ratio=0.62");
    rec.confidence = -0.1;
    SE_ASSERT_EQ_INT(se_answer_validate(&rec), SE_ERR_INVALID_ARG);
    return SE_TEST_PASS;
}

static int test_template_yaml_load(void) {
    char path[512];
    se_template_t tpl;
    memset(&tpl, 0, sizeof(tpl));
    SE_ASSERT_EQ_INT(se_path_join(path, sizeof(path), SE_SOURCE_DIR,
                                  "templates/health_survey_v1.yml"), SE_OK);
    se_status_t st = se_template_load_yaml(path, &tpl);
    SE_XFAIL_IF_NOT_IMPL(st, "se_template_load_yaml");
    SE_ASSERT_EQ_INT(st, SE_OK);
    SE_ASSERT_EQ_STR(tpl.survey_id, "health_survey_v1");
    SE_ASSERT_EQ_STR(tpl.languages, "deu+eng");
    SE_ASSERT(tpl.page_count == 1 && tpl.pages[0].question_count == 3);
    SE_ASSERT_EQ_STR(tpl.pages[0].questions[0].id, "Q1");
    SE_ASSERT_EQ_INT(tpl.pages[0].questions[0].option_count, 2);
    SE_ASSERT_EQ_STR(tpl.pages[0].questions[0].options[0].value, "Ja");
    SE_ASSERT_EQ_INT(tpl.pages[0].questions[1].type, SE_QTYPE_MULTI_CHOICE);
    SE_ASSERT_EQ_INT(tpl.pages[0].questions[2].type, SE_QTYPE_OPEN_TEXT);
    se_template_free(&tpl);

    SE_ASSERT_EQ_INT(se_path_join(path, sizeof(path), SE_SOURCE_DIR,
                                  "templates/likert_grid_v1.yml"), SE_OK);
    SE_ASSERT_EQ_INT(se_template_load_yaml(path, &tpl), SE_OK);
    SE_ASSERT_EQ_INT(tpl.pages[0].question_count, 29);
    SE_ASSERT_EQ_STR(tpl.pages[0].questions[0].id, "B10_18");
    SE_ASSERT_EQ_STR(tpl.pages[0].questions[0].options[0].value, "4");
    SE_ASSERT_EQ_STR(tpl.pages[0].questions[28].id, "B8_1");
    SE_ASSERT_EQ_STR(tpl.pages[0].questions[28].options[4].value, "1");
    se_template_free(&tpl);
    return SE_TEST_PASS;
}

static int test_boundary_and_corrupt_inputs(void) {
    se_image_t img = {0};
    se_template_t tpl = {0};
    se_doc_info_t info;
    se_box_list_t boxes = {0};
    se_quad_t quad;

    SE_ASSERT_EQ_INT(se_image_alloc(&img, 0, 10, 1), SE_ERR_INVALID_ARG);
    SE_ASSERT_EQ_INT(se_image_alloc(&img, 10, 10, 2), SE_ERR_INVALID_ARG);
    SE_ASSERT_EQ_INT(se_image_load_file("no_such_file_xyz.png", &img), SE_ERR_IO);
    SE_ASSERT_EQ_INT(se_template_load_yaml("no_such_tpl_xyz.yml", &tpl), SE_ERR_IO);
    SE_ASSERT_EQ_INT(se_ingest_probe("no_such_pdf_xyz.pdf", &info), SE_ERR_IO);
    SE_ASSERT_EQ_INT(se_layout_detect_checkboxes(NULL, &boxes), SE_ERR_INVALID_ARG);
    SE_ASSERT_EQ_INT(se_preprocess_find_page_quad(NULL, &quad), SE_ERR_INVALID_ARG);
    SE_ASSERT_EQ_INT(se_export_csv(NULL, NULL, 0), SE_ERR_INVALID_ARG);
    SE_ASSERT_EQ_INT(se_export_json(NULL, NULL, 0), SE_ERR_INVALID_ARG);
    SE_ASSERT_EQ_INT(se_export_xlsx(NULL, NULL, 0), SE_ERR_INVALID_ARG);

    FILE *fp = se_fopen_utf8("tmp_corrupt.yml", "wb");
    SE_ASSERT(fp != NULL);
    fputs(":::invalid::: [yaml\n", fp);
    fclose(fp);
    SE_ASSERT_EQ_INT(se_template_load_yaml("tmp_corrupt.yml", &tpl), SE_ERR_PARSE);
    return SE_TEST_PASS;
}

int main(void) {
    const se_test_case_t cases[] = {
        {"config_defaults_and_bounds", test_config_defaults_and_bounds},
        {"answer_record_invariants", test_answer_record_invariants},
        {"template_yaml_load", test_template_yaml_load},
        {"boundary_and_corrupt_inputs", test_boundary_and_corrupt_inputs}
    };
    return se_run_suite("schema", cases, sizeof(cases) / sizeof(cases[0]));
}
