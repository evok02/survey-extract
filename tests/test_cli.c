#include "survey_extract/cli.h"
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

int main(void) {
    const se_test_case_t cases[] = {
        {"cli_parse_run_options", test_cli_parse_run_options},
        {"cli_rejects_bad_args", test_cli_rejects_bad_args},
        {"cli_exit_codes_and_platform", test_cli_exit_codes_and_platform}
    };
    return se_run_suite("cli", cases, sizeof(cases) / sizeof(cases[0]));
}
