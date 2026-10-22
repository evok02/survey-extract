#include "eval.h"
#include "test_harness.h"

static int test_accuracy_and_review_pr(void) {
    se_eval_counts_t c = {0};
    se_eval_record_field(&c, true, false);
    se_eval_record_field(&c, true, false);
    se_eval_record_field(&c, true, true);
    se_eval_record_field(&c, false, true);
    se_eval_record_field(&c, false, false);
    SE_ASSERT_EQ_DBL(se_eval_accuracy(&c), 0.6, 1e-9);
    SE_ASSERT_EQ_DBL(se_eval_review_precision(&c), 0.5, 1e-9);
    SE_ASSERT_EQ_DBL(se_eval_review_recall(&c), 0.5, 1e-9);
    return SE_TEST_PASS;
}

static int test_cer_and_wer(void) {
    SE_ASSERT_EQ_DBL(se_eval_cer("Rauchen", "Rauchen"), 0.0, 1e-9);
    SE_ASSERT_EQ_DBL(se_eval_cer("abcd", "abxd"), 0.25, 1e-9);
    SE_ASSERT_EQ_DBL(se_eval_wer("make an impact", "make an impact"), 0.0, 1e-9);
    SE_ASSERT_EQ_DBL(se_eval_wer("make an impact now", "make the impact now"), 0.25, 1e-9);
    return SE_TEST_PASS;
}

static int test_hungarian_reverse_scan_assignment(void) {
    /* Simulates 4 pages scanned in reverse order matched against 5 respondents. */
    const double scores[4 * 5] = {
        0.2, 0.1, 0.3, 0.98, 0.4,
        0.1, 0.2, 0.95, 0.2, 0.3,
        0.2, 0.97, 0.1, 0.2, 0.1,
        0.96, 0.3, 0.2, 0.1, 0.2
    };
    int assign[4] = {-1, -1, -1, -1};
    double total = 0.0;
    SE_ASSERT_EQ_INT(se_eval_hungarian_max(scores, 4, 5, assign, &total), SE_OK);
    SE_ASSERT_EQ_INT(assign[0], 3);
    SE_ASSERT_EQ_INT(assign[1], 2);
    SE_ASSERT_EQ_INT(assign[2], 1);
    SE_ASSERT_EQ_INT(assign[3], 0);
    SE_ASSERT_EQ_DBL(total, 0.98 + 0.95 + 0.97 + 0.96, 1e-9);
    return SE_TEST_PASS;
}

int main(void) {
    const se_test_case_t cases[] = {
        {"accuracy_and_review_pr", test_accuracy_and_review_pr},
        {"cer_and_wer", test_cer_and_wer},
        {"hungarian_reverse_scan_assignment", test_hungarian_reverse_scan_assignment}
    };
    return se_run_suite("eval", cases, sizeof(cases) / sizeof(cases[0]));
}
