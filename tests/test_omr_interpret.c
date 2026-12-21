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

static void draw_mark(se_image_t *img, int col, uint8_t ink) {
    int x0 = 24 + col * 68, y0 = 24;
    for (int d = 6; d < 38; ++d) {
        for (int t = -1; t <= 1; ++t) {
            img->data[(y0 + d + t) * img->stride + (x0 + d)] = ink;
            img->data[(y0 + d + t) * img->stride + (x0 + 43 - d)] = ink;
        }
    }
}

static int test_blank_faint_double_and_multi(void) {
    se_option_def_t opts[4];
    se_question_def_t q = make_q1(opts);
    se_image_t blank, faint, dbl;
    se_answer_record_t rb, rf, rd, rm;

    SE_ASSERT_EQ_INT(se_fixture_make_checkbox_row(&blank, 4, 44, -1, false, false, 0, 0), SE_OK);
    SE_ASSERT_EQ_INT(se_interpret_single_choice(&blank, &q, 0.85, &rb), SE_OK);
    SE_ASSERT_EQ_STR(rb.value, "");
    SE_ASSERT(rb.needs_review);
    se_image_free(&blank);

    SE_ASSERT_EQ_INT(se_fixture_make_checkbox_row(&faint, 4, 44, 2, true, false, 0, 0), SE_OK);
    SE_ASSERT_EQ_INT(se_interpret_single_choice(&faint, &q, 0.85, &rf), SE_OK);
    SE_ASSERT_EQ_STR(rf.value, "2");
    SE_ASSERT(rf.needs_review);
    se_image_free(&faint);

    SE_ASSERT_EQ_INT(se_fixture_make_checkbox_row(&dbl, 4, 44, 0, false, false, 0, 0), SE_OK);
    draw_mark(&dbl, 2, 25);
    SE_ASSERT_EQ_INT(se_interpret_single_choice(&dbl, &q, 0.85, &rd), SE_OK);
    SE_ASSERT(rd.needs_review && rd.confidence <= 0.56);

    q.type = SE_QTYPE_MULTI_CHOICE;
    SE_ASSERT_EQ_INT(se_interpret_multi_choice(&dbl, &q, 0.85, &rm), SE_OK);
    SE_ASSERT_EQ_STR(rm.value, "4;2");
    SE_ASSERT(!rm.needs_review);
    se_image_free(&dbl);

    /* Very light mark (~0.11 fill, below 0.14 marked threshold) with 0.00 in others */
    se_image_t vlight;
    SE_ASSERT_EQ_INT(se_fixture_make_checkbox_row(&vlight, 4, 44, -1, false, false, 0, 0), SE_OK);
    for (int d = 10; d < 34; ++d) {
        vlight.data[(24 + d) * vlight.stride + (24 + 68 + d)] = 150;
        vlight.data[(24 + d) * vlight.stride + (24 + 68 + d + 1)] = 150;
        vlight.data[(24 + d) * vlight.stride + (24 + 68 + 43 - d)] = 150;
        vlight.data[(24 + d) * vlight.stride + (24 + 68 + 42 - d)] = 150;
    }
    q.type = SE_QTYPE_SINGLE_CHOICE;
    se_answer_record_t rvl;
    SE_ASSERT_EQ_INT(se_interpret_single_choice(&vlight, &q, 0.85, &rvl), SE_OK);
    SE_ASSERT_EQ_STR(rvl.value, "3");
    SE_ASSERT(rvl.needs_review);
    se_image_free(&vlight);
    return SE_TEST_PASS;
}

int main(void) {
    const se_test_case_t cases[] = {
        {"omr_fill_separation", test_omr_fill_separation},
        {"single_choice_clean_vs_strike", test_single_choice_clean_vs_strike},
        {"blank_faint_double_and_multi", test_blank_faint_double_and_multi}
    };
    return se_run_suite("omr_interpret", cases, sizeof(cases) / sizeof(cases[0]));
}
