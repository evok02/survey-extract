#include "fixtures.h"
#include "survey_extract/pipeline.h"
#include "test_harness.h"
#include <string.h>

static se_question_def_t make_q1(se_option_def_t opts[4]) {
    se_question_def_t q;
    memset(&q, 0, sizeof(q));
    strcpy(q.id, "Q1");
    q.type = SE_QTYPE_SINGLE_CHOICE;
    for (int i = 0; i < 4; ++i) {
        memset(&opts[i], 0, sizeof(opts[i]));
        snprintf(opts[i].value, sizeof(opts[i].value), "%d", 4 - i);
        strcpy(opts[i].kind, "checkbox");
        opts[i].region = (se_rect_t){24 + i * (44 + 24), 24, 44, 44};
    }
    q.options = opts;
    q.option_count = 4;
    return q;
}

static int test_omr_fill_separation(void) {
    se_image_t img;
    se_omr_score_t marked, empty;
    SE_ASSERT_EQ_INT(se_fixture_make_checkbox_row(&img, 4, 44, 1, false, false, 0, 0), SE_OK);
    se_status_t st = se_omr_score_box(&img, (se_rect_t){24 + 68, 24, 44, 44}, &marked);
    if (st == SE_OK) st = se_omr_score_box(&img, (se_rect_t){24, 24, 44, 44}, &empty);
    se_image_free(&img);
    SE_XFAIL_IF_NOT_IMPL(st, "se_omr_score_box");
    SE_ASSERT_EQ_INT(st, SE_OK);
    SE_ASSERT(marked.fill_ratio > 0.18 && empty.fill_ratio < 0.05);
    return SE_TEST_PASS;
}

static int test_single_choice_clean_vs_strike(void) {
    se_option_def_t opts[4];
    se_question_def_t q = make_q1(opts);
    se_image_t clean, struck;
    se_answer_record_t r_clean, r_struck;
    SE_ASSERT_EQ_INT(se_fixture_make_checkbox_row(&clean, 4, 44, 1, false, false, 0, 0), SE_OK);
    SE_ASSERT_EQ_INT(se_fixture_make_checkbox_row(&struck, 4, 44, 1, false, true, 0, 0), SE_OK);
    se_status_t st = se_interpret_single_choice(&clean, &q, 0.85, &r_clean);
    if (st == SE_OK) st = se_interpret_single_choice(&struck, &q, 0.85, &r_struck);
    se_image_free(&clean);
    se_image_free(&struck);
    SE_XFAIL_IF_NOT_IMPL(st, "se_interpret_single_choice");
    SE_ASSERT_EQ_INT(st, SE_OK);
    SE_ASSERT_EQ_STR(r_clean.value, "3");
    SE_ASSERT(!r_clean.needs_review);
    SE_ASSERT(r_struck.needs_review && r_struck.confidence < r_clean.confidence);
    return SE_TEST_PASS;
}

int main(void) {
    const se_test_case_t cases[] = {
        {"omr_fill_separation", test_omr_fill_separation},
        {"single_choice_clean_vs_strike", test_single_choice_clean_vs_strike}
    };
    return se_run_suite("omr_interpret", cases, sizeof(cases) / sizeof(cases[0]));
}
