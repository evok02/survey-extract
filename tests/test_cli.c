#include "fixtures.h"
#include "survey_extract/cli.h"
#include "survey_extract/pipeline.h"
#include "survey_extract/platform.h"
#include "test_harness.h"

static int test_cli_parse_run_options(void) {
    char *argv[] = {
        "survey-extract", "run", "a.pdf", "b.pdf",
        "--template", "t.yml", "--out", "out_dir",
        "--format", "csv", "--format", "json",
        "--review-threshold", "0.80", "--no-deskew", "--jobs", "4", "--dry-run"
    };
    se_cli_args_t args;
    SE_ASSERT_EQ_INT(se_cli_parse(18, argv, &args), SE_OK);
    SE_ASSERT_EQ_INT(args.cmd, SE_CMD_RUN);
    SE_ASSERT_EQ_INT(args.input_count, 2);
    SE_ASSERT_EQ_INT(args.cfg.formats, SE_FMT_CSV | SE_FMT_JSON);
    SE_ASSERT_EQ_DBL(args.cfg.review_threshold, 0.80, 1e-9);
    SE_ASSERT(!args.cfg.deskew && args.cfg.dry_run);
    SE_ASSERT_EQ_INT(args.cfg.jobs, 4);
    return SE_TEST_PASS;
}

static int test_cli_rejects_bad_args(void) {
    char *no_tpl[] = {"survey-extract", "run", "a.pdf", "--out", "o"};
    char *bad_fmt[] = {"survey-extract", "run", "a.pdf", "--template", "t.yml",
                       "--out", "o", "--format", "xml"};
    se_cli_args_t args;
    SE_ASSERT_EQ_INT(se_cli_parse(5, no_tpl, &args), SE_ERR_INVALID_ARG);
    SE_ASSERT_EQ_INT(se_cli_parse(9, bad_fmt, &args), SE_ERR_INVALID_ARG);
    return SE_TEST_PASS;
}

static int test_cli_exit_codes_and_platform(void) {
    char *help_argv[] = {"survey-extract", "--help"};
    char *missing_tpl[] = {"survey-extract", "run", "a.pdf",
                           "--template", "nonexistent_tpl_xyz.yml", "--out", "o"};
    se_cli_args_t args;
    SE_ASSERT_EQ_INT(se_cli_parse(2, help_argv, &args), SE_OK);
    SE_ASSERT_EQ_INT(se_cli_execute(&args), SE_EXIT_OK);
    SE_ASSERT_EQ_INT(se_cli_parse(7, missing_tpl, &args), SE_OK);
    SE_ASSERT_EQ_INT(se_cli_execute(&args), SE_EXIT_FATAL);
    SE_ASSERT(se_monotonic_ms() >= 0.0);
    return SE_TEST_PASS;
}

static int test_cli_e2e_born_digital_run_and_validate(void) {
    char tpl_path[512];
    const char *pdf = "tmp_cli_e2e.pdf";
    SE_ASSERT_EQ_INT(se_path_join(tpl_path, sizeof(tpl_path), SE_SOURCE_DIR,
                                  "templates/health_survey_v1.yml"), SE_OK);
    SE_ASSERT_EQ_INT(se_fixture_write_acroform_pdf(pdf, true, false, true, "OK"), SE_OK);

    char *run_argv[] = {
        "survey-extract", "run", "tmp_cli_e2e.pdf",
        "--template", tpl_path, "--out", "tmp_cli_out",
        "--format", "csv", "--format", "json", "--report", "html"
    };
    se_cli_args_t args;
    SE_ASSERT_EQ_INT(se_cli_parse(13, run_argv, &args), SE_OK);
    SE_ASSERT_EQ_INT(se_cli_execute(&args), SE_EXIT_OK);
    SE_ASSERT(se_path_exists("tmp_cli_out/results.csv"));
    SE_ASSERT(se_path_exists("tmp_cli_out/results.json"));
    SE_ASSERT(se_path_exists("tmp_cli_out/review.json"));
    SE_ASSERT(se_path_exists("tmp_cli_out/review.html"));

    char *val_argv[] = {
        "survey-extract", "validate", "tmp_cli_out/results.json", "--template", tpl_path
    };
    SE_ASSERT_EQ_INT(se_cli_parse(5, val_argv, &args), SE_OK);
    SE_ASSERT_EQ_INT(se_cli_execute(&args), SE_EXIT_OK);
    return SE_TEST_PASS;
}

static int test_cli_e2e_scanned_png(void) {
    se_image_t img;
    SE_ASSERT_EQ_INT(se_fixture_make_checkbox_row(&img, 4, 44, 1, false, false, 0, 0), SE_OK);
    SE_ASSERT_EQ_INT(se_fixture_save_png("tmp_scan_form.png", &img), SE_OK);
    FILE *fp = se_fopen_utf8("tmp_scan_tpl.yml", "wb");
    SE_ASSERT(fp != NULL);
    fprintf(fp, "survey_id: scan_mini\nlanguages: [eng]\npages:\n  - index: 0\n"
                "    size: [%d, %d]\n    questions:\n      - id: Q1\n"
                "        type: single_choice\n        options:\n"
                "          - {value: \"4\", region: [24, 24, 44, 44], kind: checkbox}\n"
                "          - {value: \"3\", region: [92, 24, 44, 44], kind: checkbox}\n"
                "          - {value: \"2\", region: [160, 24, 44, 44], kind: checkbox}\n"
                "          - {value: \"1\", region: [228, 24, 44, 44], kind: checkbox}\n",
            img.width, img.height);
    fclose(fp);
    se_image_free(&img);

    char *argv[] = {
        "survey-extract", "run", "tmp_scan_form.png",
        "--template", "tmp_scan_tpl.yml", "--out", "tmp_scan_out",
        "--format", "csv", "--format", "json", "--no-deskew"
    };
    se_cli_args_t args;
    SE_ASSERT_EQ_INT(se_cli_parse(12, argv, &args), SE_OK);
    SE_ASSERT_EQ_INT(se_cli_execute(&args), SE_EXIT_OK);
    char *vargv[] = {"survey-extract", "validate", "tmp_scan_out/results.json",
                     "--template", "tmp_scan_tpl.yml"};
    SE_ASSERT_EQ_INT(se_cli_parse(5, vargv, &args), SE_OK);
    SE_ASSERT_EQ_INT(se_cli_execute(&args), SE_EXIT_OK);
    return SE_TEST_PASS;
}

static void square_worker(size_t idx, void *ctx) {
    int *arr = (int *)ctx;
    arr[idx] = (int)(idx * idx);
}

static int test_parallel_worker_pool(void) {
    int out[16] = {0};
    SE_ASSERT_EQ_INT(se_parallel_for(16, 4, square_worker, out), SE_OK);
    for (int i = 0; i < 16; ++i) SE_ASSERT_EQ_INT(out[i], i * i);
    char *td_argv[] = {"survey-extract", "template", "detect", "in.pdf",
                       "--out", "out.yml", "--no-register", "--auto-grid"};
    se_cli_args_t args;
    SE_ASSERT_EQ_INT(se_cli_parse(8, td_argv, &args), SE_OK);
    SE_ASSERT_EQ_INT(args.cmd, SE_CMD_TEMPLATE_DETECT);
    SE_ASSERT(!args.cfg.use_register && args.cfg.auto_grid);
    return SE_TEST_PASS;
}

static int test_batch_and_skip_blank(void) {
    char *b_argv[] = {"survey-extract", "run", "a.pdf", "--template", "t.yml",
                      "--out", "o", "--batch", "--skip-blank"};
    se_cli_args_t args;
    SE_ASSERT_EQ_INT(se_cli_parse(9, b_argv, &args), SE_OK);
    SE_ASSERT(args.cfg.batch && args.cfg.skip_blank);

    se_image_t blank;
    SE_ASSERT_EQ_INT(se_fixture_make_checkbox_row(&blank, 4, 44, -1, false, false, 0, 0), SE_OK);
    SE_ASSERT_EQ_INT(se_fixture_save_png("tmp_blank_form.png", &blank), SE_OK);
    FILE *fp = se_fopen_utf8("tmp_blank_tpl.yml", "wb");
    SE_ASSERT(fp != NULL);
    fprintf(fp, "survey_id: blank_mini\nlanguages: [eng]\npages:\n  - index: 0\n"
                "    size: [%d, %d]\n    questions:\n      - id: Q1\n"
                "        type: single_choice\n        options:\n"
                "          - {value: \"4\", region: [24, 24, 44, 44], kind: checkbox}\n"
                "          - {value: \"3\", region: [92, 24, 44, 44], kind: checkbox}\n"
                "          - {value: \"2\", region: [160, 24, 44, 44], kind: checkbox}\n"
                "          - {value: \"1\", region: [228, 24, 44, 44], kind: checkbox}\n",
            blank.width, blank.height);
    fclose(fp);
    se_image_free(&blank);

    se_template_t tpl;
    SE_ASSERT_EQ_INT(se_template_load_yaml("tmp_blank_tpl.yml", &tpl), SE_OK);
    se_config_t cfg;
    se_config_init_defaults(&cfg);
    cfg.deskew = false;
    cfg.skip_blank = true;
    se_form_result_t res;
    int pidx = 0;
    SE_ASSERT_EQ_INT(se_extract_scanned_form_pages("tmp_blank_form.png", SE_DOC_PHOTO_IMAGE,
                                                   &tpl, &cfg, &pidx, "custom_r01", &res), SE_OK);
    SE_ASSERT(!res.ok);
    se_form_result_free(&res);
    se_template_free(&tpl);
    return SE_TEST_PASS;
}

int main(void) {
    const se_test_case_t cases[] = {
        {"cli_parse_run_options", test_cli_parse_run_options},
        {"cli_rejects_bad_args", test_cli_rejects_bad_args},
        {"cli_exit_codes_and_platform", test_cli_exit_codes_and_platform},
        {"cli_e2e_born_digital_run_and_validate", test_cli_e2e_born_digital_run_and_validate},
        {"cli_e2e_scanned_png", test_cli_e2e_scanned_png},
        {"parallel_worker_pool", test_parallel_worker_pool},
        {"batch_and_skip_blank", test_batch_and_skip_blank}
    };
    return se_run_suite("cli", cases, sizeof(cases) / sizeof(cases[0]));
}
